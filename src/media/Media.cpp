#include "Media.h"
#include <cmath>
#include <pjmedia-codec/config.h>
#include <pjmedia-videodev/config.h>

#if !PJMEDIA_HAS_VIDEO || !PJMEDIA_HAS_VPX_CODEC || !PJMEDIA_VIDEO_DEV_HAS_SDL || !PJMEDIA_VIDEO_DEV_HAS_DSHOW
#error "Required video features missing. Run scripts/build.ps1 with the pinned Windows dependencies."
#endif

namespace bupt {
static pj::VideoWindowHandle handle(std::uintptr_t id) {
    pj::VideoWindowHandle win{};
    win.type = PJMEDIA_VID_DEV_HWND_TYPE_WINDOWS;
    win.handle.window = reinterpret_cast<void*>(id);
    return win;
}

void Media::configureVideo(int cameraId) {
    captureFormat.reset();
    // 按设备原生尺寸编码，避免把 4:3 预览裁成旧版默认的 720×480。
    try {
        const auto dev = ep.vidDevManager().getDevInfo(cameraId);
        if (dev.driver=="Colorbar") {
            pj::MediaFormatVideo bars;
            bars.init(PJMEDIA_FORMAT_I420,1280,720,30,1);
            captureFormat = bars;
        } else {
            for (auto fmt : dev.fmt) {
                if (fmt.id!=PJMEDIA_FORMAT_I420 && fmt.id!=PJMEDIA_FORMAT_YUY2 &&
                    fmt.id!=PJMEDIA_FORMAT_RGB24) continue;
                if (!fmt.width || !fmt.height || fmt.width>1280 || fmt.height>720 ||
                    fmt.width%2 || fmt.height%2 || fmt.fpsDenum<=0) continue;
                const int fps = std::min(30,int(std::lround(double(fmt.fpsNum)/fmt.fpsDenum)));
                if (fps<15) continue;
                fmt.fpsNum = fps;
                fmt.fpsDenum = 1;
                auto score = [](const auto& f) {
                    return std::make_pair(f.width*f.height,f.fpsNum);
                };
                if (!captureFormat || score(fmt)>score(*captureFormat)) captureFormat = fmt;
            }
        }
    } catch (const pj::Error&) {
        // 无可用摄像头时仍可接听语音。
    }
    const unsigned width = captureFormat ? captureFormat->width : 640;
    const unsigned height = captureFormat ? captureFormat->height : 480;
    const int fps = captureFormat ? captureFormat->fpsNum : 25;
    // maxBps 也会成为 SDP 的 b=TIAS。VGA 端仍可接收完整的高清码流。
    constexpr unsigned hdBps = 2500000;
    const unsigned bitrate = width*height>640*480 ? hdBps : 1200000;
    for (const auto& codec : ep.videoCodecEnum2()) {
        if (codec.codecId.find("VP8/")!=0 && codec.codecId.find("VP9/")!=0) continue;
        auto params = ep.getVideoCodecParam(codec.codecId);
        params.encFmt.init(params.encFmt.id,width,height,fps,1,bitrate,hdBps);
        // 720p 对应 80 × 45 个 16×16 宏块。接收能力独立于本机摄像头。
        params.decFmtp = {{"max-fr","30"},{"max-fs","3600"}};
        ep.setVideoCodecParam(codec.codecId,params);
    }
}

void Media::stopPreview() {
    if (!preview) return;
    auto old = std::move(preview);
    old->stop();
}

void Media::reset() {
    audioIndex = videoIndex = remoteId = -1;
    stopPreview();
}

void Media::mute(pj::Call& call, bool muted) {
    if (audioIndex < 0) throw std::logic_error("no active microphone stream");
    auto stream = call.getAudioMedia(audioIndex);
    auto& input = ep.audDevManager().getCaptureDevMedia();
    if (muted) input.stopTransmit(stream);
    else input.startTransmit(stream);
}

void Media::camera(pj::Call& call, bool enabled, Windows windows, int cameraId) {
    if (videoIndex < 0) throw std::logic_error("no negotiated video stream");
    pj::CallVidSetStreamParam param;
    param.medIdx = videoIndex;
    if (!enabled) {
        stopPreview();
        call.vidSetStream(PJSUA_CALL_VID_STRM_STOP_TRANSMIT, param);
        return;
    }
    // 先打开预览，再由发送流共享同一采集设备。失败时回滚预览。
    auto next = std::make_unique<pj::VideoPreview>(cameraId);
    pj::VideoPreviewOpParam op;
    op.show = !hidden;
    op.windowFlags = PJMEDIA_VID_DEV_WND_BORDER | PJMEDIA_VID_DEV_WND_RESIZABLE;
    if (windows.preview) op.window = handle(windows.preview);
    op.rendId = previewRenderer;
    if (captureFormat) op.format = *captureFormat;
    try {
        next->start(op);
    } catch (const pj::Error&) {
        if (!captureFormat) throw;
        // 驱动可能枚举出当前 USB 带宽下无法打开的格式。
        op.format = pj::VideoPreviewOpParam().format;
        next->start(op);
    }
    try {
        if (windows.preview && next->getVideoWindow().getInfo().winHandle.handle.window
                != reinterpret_cast<void*>(windows.preview))
            throw std::runtime_error("preview window binding mismatch");
        call.vidSetStream(PJSUA_CALL_VID_STRM_START_TRANSMIT, param);
    } catch (...) {
        next->stop();
        throw;
    }
    preview = std::move(next);
}

void Media::connect(pj::Call& call, const pj::CallInfo& info, Session& session,
                    Windows windows, int cameraId) {
    for (const auto& m : info.media) {
        if (m.status != PJSUA_CALL_MEDIA_ACTIVE) continue;
        if (m.type == PJMEDIA_TYPE_AUDIO) {
            auto stream = call.getAudioMedia(m.index);
            auto& devices = ep.audDevManager();
            if (m.dir & PJMEDIA_DIR_DECODING) stream.startTransmit(devices.getPlaybackDevMedia());
            if ((m.dir & PJMEDIA_DIR_ENCODING) && !session.muted)
                devices.getCaptureDevMedia().startTransmit(stream);
            audioIndex = m.index;
        }
    }
    if (session.mode != Mode::Video) return;
    for (auto m : info.media) {
        if (m.status != PJSUA_CALL_MEDIA_ACTIVE || m.type != PJMEDIA_TYPE_VIDEO) continue;
        if (m.videoIncomingWindowId >= 0 && m.videoIncomingWindowId != remoteId) {
            if (windows.remote) {
                m.videoWindow.setWindow(handle(windows.remote));
                if (m.videoWindow.getInfo().winHandle.handle.window != reinterpret_cast<void*>(windows.remote))
                    throw std::runtime_error("remote window binding mismatch");
            }
            if (!hidden && !windows.remoteFrames) m.videoWindow.Show(true);
            remoteId = m.videoIncomingWindowId;
        }
        if ((m.dir & PJMEDIA_DIR_ENCODING) && videoIndex < 0) {
            videoIndex = m.index;
            camera(call, true, windows, cameraId);
            session.cameraOn = true;
        }
    }
    if (videoIndex < 0) throw std::runtime_error("video not negotiated for sending");
}

void Media::sample(pj::Call& call, CallId id, std::vector<Event>& events) {
    for (auto& m : call.getInfo().media) {
        if (m.status != PJSUA_CALL_MEDIA_ACTIVE ||
            (m.type != PJMEDIA_TYPE_AUDIO && m.type != PJMEDIA_TYPE_VIDEO)) continue;
        auto stream = call.getStreamInfo(m.index);
        auto stats = call.getStreamStat(m.index).rtcp;
        auto& rx = stats.rxStat;
        auto& tx = stats.txStat;
        const char* dir = m.dir == PJMEDIA_DIR_ENCODING_DECODING ? "sendrecv" :
                          m.dir == PJMEDIA_DIR_ENCODING ? "sendonly" :
                          m.dir == PJMEDIA_DIR_DECODING ? "recvonly" : "inactive";
        Stats row{id, nowMs(), m.type == PJMEDIA_TYPE_AUDIO ? "audio" : "video",
                  stream.codecName, dir, tx.pkt, rx.pkt, tx.bytes, rx.bytes, rx.loss, {}, {}};
        double expected = double(rx.pkt) + rx.loss;
        if (expected > 0) row.lossPercent = 100.0 * rx.loss / expected;
        if (rx.jitterUsec.n > 0) row.jitterMs = rx.jitterUsec.mean / 1000.0;
        row.txUpdates = tx.updateCount;
        row.rxUpdates = rx.updateCount;
        row.reordered = rx.reorder;
        row.duplicates = rx.dup;
        if (stats.rttUsec.n > 0) row.rttMs = stats.rttUsec.mean / 1000.0;
        if (m.type == PJMEDIA_TYPE_VIDEO) {
            const auto& enc = stream.vidCodecParam.encFmt;
            row.sendWidth = enc.width;
            row.sendHeight = enc.height;
            row.targetBps = enc.avgBps;
            // 摄像头、发送编码和接收解码的尺寸可以不同。
            try {
                if (preview) {
                    const auto local = preview->getVideoMedia().getPortInfo().format;
                    row.localWidth = local.width;
                    row.localHeight = local.height;
                }
                if (m.dir & PJMEDIA_DIR_DECODING) {
                    const auto remote = call.getDecodingVideoMedia(m.index).getPortInfo().format;
                    row.remoteWidth = remote.width;
                    row.remoteHeight = remote.height;
                }
            } catch (const pj::Error&) {
                // 切换设备时格式可能暂时不可用，保留本轮 RTP 统计。
            }
        }
        events.emplace_back(row);
    }
}
} // namespace bupt
