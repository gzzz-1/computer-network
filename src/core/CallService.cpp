#include "api/ICallService.h"
#include "core/Protocol.h"
#include "media/Media.h"
#include "media/FrameRenderer.h"
#include <utility>

namespace bupt {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

template<class F> auto checked(F action) {
    try { return action(); }
    catch (const pj::Error& err) { throw std::runtime_error(err.info()); }
}

class SignalLog final : public pj::LogWriter {
    std::vector<Event>& events;
public:
    explicit SignalLog(std::vector<Event>& out) : events(out) {}
    void write(const pj::LogEntry& entry) override {
        if (auto msg = readSignal(entry.msg)) events.emplace_back(std::move(*msg));
    }
};

class Service;
struct Line final : pj::Account {
    Service& owner;
    explicit Line(Service& service) : owner(service) {}
    void onIncomingCall(pj::OnIncomingCallParam& p) override;
};
struct Connection final : pj::Call {
    Service& owner;
    Connection(Line& line, int slot = PJSUA_INVALID_ID) : pj::Call(line,slot), owner(line.owner) {}
    void onCallState(pj::OnCallStateParam&) override;
    void onCallMediaState(pj::OnCallMediaStateParam&) override;
};

class Service final : public ICallService {
    friend struct Line;
    friend struct Connection;
    std::vector<Event> events;
    Config config;
    FrameRenderer renderer; // 生命周期覆盖 Endpoint 的注册和销毁
    pj::Endpoint ep;
    Media media;
    Line account;
    std::optional<pj::AccountConfig> settings;
    std::unique_ptr<Connection> call;
    Session session;
    CallId counter = 0;
    Windows windows;
    Clock::time_point deadline, nextStats;
    bool refresh = false;
    std::string localReason;

    void notify(State s) {
        session.state = s;
        events.emplace_back(session);
    }
    void fail(const std::string& msg) { events.emplace_back(Failure{session.id,msg}); }
    template<class F> void attempt(F f) {
        try { checked(f); } catch (const std::exception& e) { fail(e.what()); }
    }
    void require(CallId id, State state) const {
        if (!call || id != session.id || session.state != state)
            throw std::logic_error("stale call id or invalid state");
    }
    void begin(Mode mode, bool incoming, const std::string& peer) {
        session = {};
        session.id = ++counter;
        session.incoming = incoming;
        session.mode = mode;
        session.peer = peer;
        session.started = nowMs();
        localReason.clear();
        deadline = Clock::now() + std::chrono::seconds(config.timeoutSeconds);
        nextStats = Clock::now() + 1s;
    }
    void incoming(int slot) {
        if (call) {
            pj::Call busy(account, slot);
            pj::CallOpParam op;
            op.statusCode = PJSIP_SC_BUSY_HERE;
            busy.answer(op);
            return;
        }
        call = std::make_unique<Connection>(account,slot);
        auto info = call->getInfo();
        // 直连时 From 可能省略非默认端口，回拨应选用对方的 Contact。
        begin(info.remVideoCount ? Mode::Video : Mode::Voice, true,
              info.remoteContact.empty() ? info.remoteUri : info.remoteContact);
        session.sipId = info.callIdString;
        notify(State::Incoming);
        pj::CallOpParam op;
        op.statusCode = PJSIP_SC_RINGING;
        call->answer(op);
    }
    // 回调中只保存状态。必须等 libHandleEvents 返回后再释放 Call 对象。
    void changed(const pj::CallInfo& info) {
        session.sipId = info.callIdString;
        session.status = info.lastStatusCode;
        if (info.state == PJSIP_INV_STATE_DISCONNECTED) {
            session.ended = nowMs();
            session.reason = localReason.empty() ? info.lastReason : localReason;
            if (session.reason.empty()) session.reason = "remote end";
            session.cameraOn = false;
            session.state = State::Ended;
            return;
        }
        if (session.state == State::Ending || session.state == State::Ended) return;
        if (info.state == PJSIP_INV_STATE_CONFIRMED && !session.connected) {
            session.connected = nowMs();
            refresh = true;
            session.state = State::Connected;
        } else if (info.state == PJSIP_INV_STATE_EARLY && !session.incoming
                   && session.status == 180 && session.state != State::Ringing) {
            notify(State::Ringing);
        } else if (info.state == PJSIP_INV_STATE_CONNECTING && session.state != State::Connecting) {
            notify(State::Connecting);
        }
    }
    void cleanup() {
        refresh = false;
        attempt([&]{ media.reset(); });
        call.reset();
        renderer.bind({});
        windows = {};
        notify(State::Ended);
        session = {};
        notify(State::Idle);
    }
    void finish(pjsip_status_code status, const std::string& why) {
        pj::CallOpParam op;
        op.statusCode = status;
        localReason = why;
        try { checked([&]{ call->hangup(op); }); }
        catch (...) { localReason.clear(); throw; }
        if (session.state != State::Ended) notify(State::Ending);
    }
    pj::CallOpParam options() const {
        pj::CallOpParam op(true);
        op.opt.audioCount = 1;
        op.opt.videoCount = session.mode == Mode::Video ? 1 : 0;
        op.opt.textCount = 0;
        return op;
    }
    void applyDevices(int mic, int speaker, int camera) {
        auto list = devices();
        auto exists = [&](int id, bool video, bool capture) {
            return id == -1 || std::any_of(list.begin(),list.end(),[&](const Device& d){
                return d.id == id && d.video == video && (capture ? d.input : d.output);
            });
        };
        if (!exists(mic,false,true) || !exists(speaker,false,false) || !exists(camera,true,true))
            throw std::invalid_argument("unknown media device");
        if (config.testMedia) {
            ep.audDevManager().setNullDev();
            auto found = std::find_if(list.begin(),list.end(),[](const Device& d) {
                return d.video && d.input && d.driver == "Colorbar";
            });
            if (found == list.end()) throw std::runtime_error("colorbar test source unavailable");
            camera = found->id;
        } else {
            auto& audio = ep.audDevManager();
            if (mic >= 0 || config.microphone >= 0)
                audio.setCaptureDev(mic < 0 ? PJMEDIA_AUD_DEFAULT_CAPTURE_DEV : mic);
            if (speaker >= 0 || config.speaker >= 0)
                audio.setPlaybackDev(speaker < 0 ? PJMEDIA_AUD_DEFAULT_PLAYBACK_DEV : speaker);
        }
        media.configureVideo(camera);
        settings->videoConfig.defaultCaptureDevice = camera;
        config.microphone = mic;
        config.speaker = speaker;
        config.camera = camera;
    }
public:
    explicit Service(const Config& cfg) : config(cfg), media(ep,cfg.testMedia && !cfg.showTestVideo), account(*this) {
        if (!validIp(cfg.localIp) || (cfg.testMedia && cfg.localIp != "127.0.0.1")
            || !cfg.sipPort || cfg.sipPort > 65535 || !cfg.timeoutSeconds || cfg.timeoutSeconds > 3600
            || cfg.rtpBase < 1024 || cfg.rtpBase > 65480 || cfg.rtpBase % 2
            || (cfg.sipPort >= cfg.rtpBase && cfg.sipPort <= cfg.rtpBase+33))
            throw std::invalid_argument("invalid local IPv4, ports or timeout");
        ep.libCreate();
        pj::EpConfig opt;
        opt.uaConfig.threadCnt = 0;
        opt.uaConfig.mainThreadOnly = true;
        opt.uaConfig.userAgent = "BUPT-Talk/1.0.1";
        opt.medConfig.noVad = cfg.testMedia;
        opt.medConfig.sndAutoCloseTime = 1;
        opt.logConfig.level = opt.logConfig.consoleLevel = 4;
        opt.logConfig.msgLogging = 1;
        opt.logConfig.writer = new SignalLog(events); // Endpoint 接管所有权
        ep.libInit(opt);
        pj::TransportConfig sip;
        sip.port = cfg.sipPort;
        sip.boundAddress = sip.publicAddress = cfg.localIp;
        // AccountConfig 从已初始化的 UA 继承会话定时器等默认值。
        settings.emplace();
        settings->sipConfig.transportId = ep.transportCreate(PJSIP_TRANSPORT_UDP,sip);
        ep.libStart();
        if (cfg.frameVideo) {
            renderer.install();
            settings->videoConfig.defaultRenderDevice = renderer.remoteId;
            media.previewRenderer = renderer.localId;
        }
        settings->idUri = "sip:bupt@" + cfg.localIp + ":" + std::to_string(cfg.sipPort);
        auto& rtp = settings->mediaConfig.transportConfig;
        rtp.port = cfg.rtpBase;
        rtp.portRange = 32;
        rtp.boundAddress = rtp.publicAddress = cfg.localIp;
        // 单个高清关键帧可能超过默认的 64 KiB。为突发分片预留收发空间。
        rtp.sockOptParams.sockOpts.emplace_back(pj_SOL_SOCKET(),pj_SO_RCVBUF(),1024*1024);
        rtp.sockOptParams.sockOpts.emplace_back(pj_SOL_SOCKET(),pj_SO_SNDBUF(),1024*1024);
        // 首帧之后再补一帧，后续由 RTCP PLI 按需请求，减少启动时连续大帧。
        settings->videoConfig.startKeyframeCount = 2;
        settings->videoConfig.autoShowIncoming = false;
        settings->videoConfig.autoTransmitOutgoing = false;
        settings->videoConfig.windowFlags = PJMEDIA_VID_DEV_WND_BORDER | PJMEDIA_VID_DEV_WND_RESIZABLE;
        applyDevices(cfg.microphone,cfg.speaker,cfg.camera);
        account.create(*settings);
        notify(State::Idle);
    }
    ~Service() override {
        try {
            if (call && call->isActive()) {
                pj::CallOpParam op;
                call->hangup(op);
                auto until = Clock::now() + 500ms;
                while (call->isActive() && Clock::now() < until) ep.libHandleEvents(10);
            }
        } catch (...) {}
        try { media.reset(); } catch (...) {}
        call.reset();
        try { account.shutdown(); } catch (...) {}
        try { ep.libDestroy(); } catch (...) {}
    }
    Session current() const override { return session; }
    std::vector<Device> devices() const override {
        return checked([&]{
            std::vector<Device> out;
            auto& endpoint = pj::Endpoint::instance();
            for (auto& d : endpoint.audDevManager().enumDev2())
                out.push_back({d.id,d.name,d.driver,d.inputCount>0,d.outputCount>0,false});
            for (auto& d : endpoint.vidDevManager().enumDev2())
                out.push_back({d.id,d.name,d.driver,bool(d.dir & PJMEDIA_DIR_CAPTURE),
                               bool(d.dir & PJMEDIA_DIR_RENDER),true});
            return out;
        });
    }
    void selectDevices(int mic,int speaker,int camera) override {
        if (call || config.testMedia) throw std::logic_error("devices locked");
        checked([&]{ applyDevices(mic,speaker,camera); account.modify(*settings); });
    }
    void bindWindows(Windows w) override {
        if (call && session.state != State::Incoming) throw std::logic_error("windows already bound");
        if (config.frameVideo) {
            if (!w.localFrames || !w.remoteFrames) throw std::invalid_argument("missing video sinks");
            renderer.bind(w);
        }
        windows = w;
    }
    CallId dial(const std::string& uri, Mode mode) override {
        if (call) throw std::logic_error("line busy");
        destination(uri,config.testMedia);
        call = std::make_unique<Connection>(account);
        begin(mode,false,uri);
        notify(State::Dialing);
        try {
            checked([&]{
                auto op = options();
                call->makeCall(uri, op);
                if (session.state != State::Ended) session.sipId = call->getInfo().callIdString;
            });
        } catch (...) {
            session.reason = "dial failed";
            session.ended = nowMs();
            cleanup();
            throw;
        }
        return session.id;
    }
    void answer(CallId id) override {
        require(id,State::Incoming);
        checked([&]{
            auto op = options();
            op.statusCode = PJSIP_SC_OK;
            call->answer(op);
        });
    }
    void reject(CallId id) override {
        require(id,State::Incoming);
        finish(PJSIP_SC_BUSY_HERE,"rejected");
    }
    void cancel(CallId id) override {
        if (session.incoming || (session.state != State::Dialing && session.state != State::Ringing))
            throw std::logic_error("not dialing");
        require(id,session.state);
        finish(PJSIP_SC_NULL,"cancelled");
    }
    void hangup(CallId id) override {
        require(id,State::Connected);
        finish(PJSIP_SC_NULL,"local hangup");
    }
    void mute(CallId id, bool value) override {
        require(id,State::Connected);
        if (session.muted != value) checked([&]{ media.mute(*call,value); });
        session.muted = value;
        notify(State::Connected);
    }
    void camera(CallId id, bool value) override {
        require(id,State::Connected);
        if (session.mode != Mode::Video) throw std::logic_error("voice call");
        if (session.cameraOn != value)
            checked([&]{ media.camera(*call,value,windows,config.camera); });
        session.cameraOn = value;
        notify(State::Connected);
    }
    std::vector<Event> poll(unsigned wait) override {
        checked([&]{ ep.libHandleEvents(std::min(wait,100u)); });
        if (call && session.state == State::Ended) cleanup();
        if (call && session.state == State::Connected) {
            if (refresh) {
                refresh = false;
                attempt([&]{
                    media.connect(*call,call->getInfo(),session,windows,config.camera);
                });
                notify(State::Connected);
            }
            if (Clock::now() >= nextStats) {
                nextStats = Clock::now() + 1s;
                attempt([&]{ media.sample(*call,session.id,events); });
            }
        } else if (call && session.state != State::Ending && Clock::now() >= deadline) {
            attempt([&]{ finish(session.incoming ? PJSIP_SC_TEMPORARILY_UNAVAILABLE : PJSIP_SC_NULL,"timeout"); });
        }
        return std::exchange(events,{});
    }
};
void Line::onIncomingCall(pj::OnIncomingCallParam& p) {
    owner.attempt([&]{ owner.incoming(p.callId); });
}
void Connection::onCallState(pj::OnCallStateParam&) {
    owner.attempt([&]{ owner.changed(getInfo()); });
}
void Connection::onCallMediaState(pj::OnCallMediaStateParam&) { owner.refresh = true; }
} // namespace

std::unique_ptr<ICallService> createCallService(const Config& cfg) {
    return checked([&]{ return std::make_unique<Service>(cfg); });
}
const char* stateName(State s) {
    switch(s) {
#define NAME(x) case State::x: return #x
        NAME(Idle); NAME(Dialing); NAME(Incoming); NAME(Ringing); NAME(Connecting);
        NAME(Connected); NAME(Ending); NAME(Ended);
#undef NAME
    }
    return "Unknown";
}
} // namespace bupt
