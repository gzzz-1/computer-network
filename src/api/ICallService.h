#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace bupt {
using CallId = std::uint64_t;  // 本地单调递增，不能用 PJSUA 可复用的槽号代替
enum class Mode { Voice, Video };
enum class State { Idle, Dialing, Incoming, Ringing, Connecting, Connected, Ending, Ended };

struct Config {
    std::string localIp = "127.0.0.1";  // 局域网测试时填实际网卡 IPv4
    unsigned sipPort = 5060, rtpBase = 4000, timeoutSeconds = 35;
    int microphone = -1, speaker = -1, camera = -1; // -1 表示系统默认
    bool testMedia = false; // 仅限回环地址，使用空声卡和色条
    bool frameVideo = false; // 桌面端通过内存帧绘制视频
    bool showTestVideo = false; // Qt 自测显示色条，命令行自动化仍使用隐藏窗口
};
struct Device {
    int id;
    std::string name, driver;
    bool input, output, video;
};
// 媒体线程只在回调期间持有像素。接收方须复制数据，不能在这里操作窗口。
struct VideoSink {
    virtual ~VideoSink() = default;
    virtual void present(const std::uint8_t* bgra, unsigned width, unsigned height) = 0;
};
struct Windows {
    std::uintptr_t preview = 0, remote = 0; // 命令行 SDL 面板
    std::shared_ptr<VideoSink> localFrames{}, remoteFrames{}; // 桌面端每次通话单独绑定
};
struct Session {
    CallId id = 0;
    State state = State::Idle;
    Mode mode = Mode::Voice;
    bool incoming = false, muted = false, cameraOn = false;
    std::string peer, sipId, reason;
    int status = 0;
    std::int64_t started = 0, connected = 0, ended = 0; // Unix epoch 毫秒
};
struct Signal {
    std::int64_t timestamp;
    bool outbound;
    std::string sipId, cseq, firstLine;
};
struct Stats {
    CallId id;
    std::int64_t timestamp;
    std::string medium, codec, direction;
    unsigned txPackets, rxPackets, txBytes, rxBytes, rxLost;
    std::optional<double> lossPercent, jitterMs;
    unsigned localWidth = 0, localHeight = 0, remoteWidth = 0, remoteHeight = 0;
    unsigned txUpdates = 0, rxUpdates = 0, reordered = 0, duplicates = 0;
    std::optional<double> rttMs = {};
    unsigned sendWidth = 0, sendHeight = 0, targetBps = 0;
};
struct Failure { CallId id; std::string message; };
using Event = std::variant<Session, Signal, Stats, Failure>;

// 每个进程一个服务。创建、调用、轮询和销毁必须在同一线程。
// 命令失败时抛出 std::exception，异步错误通过 Failure 送达。
class ICallService {
public:
    virtual ~ICallService() = default;
    virtual std::vector<Device> devices() const = 0;
    virtual void selectDevices(int microphone, int speaker, int camera) = 0; // 空闲时
    virtual void bindWindows(Windows windows) = 0; // 拨号前或接听前绑定
    virtual CallId dial(const std::string& uri, Mode mode) = 0;
    virtual void answer(CallId id) = 0;
    virtual void reject(CallId id) = 0;
    virtual void cancel(CallId id) = 0;
    virtual void hangup(CallId id) = 0;
    virtual void mute(CallId id, bool muted) = 0;
    virtual void camera(CallId id, bool enabled) = 0;
    virtual Session current() const = 0;
    virtual std::vector<Event> poll(unsigned waitMs = 0) = 0;
};
std::unique_ptr<ICallService> createCallService(const Config& config);
const char* stateName(State state);
} // namespace bupt
