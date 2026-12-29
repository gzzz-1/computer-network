#pragma once
#include "core/Protocol.h"
#include <pjsua2.hpp>

namespace bupt {
class Media {
    pj::Endpoint& ep;
    std::unique_ptr<pj::VideoPreview> preview;
    int audioIndex = -1, videoIndex = -1, remoteId = -1;
    bool hidden;
    std::optional<pj::MediaFormatVideo> captureFormat;
public:
    Media(pj::Endpoint& endpoint, bool test) : ep(endpoint), hidden(test) {}
    int previewRenderer = PJMEDIA_VID_DEFAULT_RENDER_DEV;
    void configureVideo(int cameraId);
    void connect(pj::Call&, const pj::CallInfo&, Session&, Windows, int cameraId);
    void mute(pj::Call&, bool);
    void camera(pj::Call&, bool, Windows, int cameraId);
    void stopPreview();
    void reset();
    void sample(pj::Call&, CallId, std::vector<Event>&);
};
} // namespace bupt
