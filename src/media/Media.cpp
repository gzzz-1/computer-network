#include "Media.h"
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
    next->start(op);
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
            if (!hidden) m.videoWindow.Show(true);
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
            // 预览和解码图像可以有不同的宽高比，按实际媒体端口的格式显示。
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
