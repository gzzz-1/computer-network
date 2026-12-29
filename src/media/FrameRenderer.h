#pragma once
#include "api/ICallService.h"
#include <pjmedia-videodev/videodev_imp.h>

namespace bupt {
// 两个被动渲染设备。PJMEDIA 负责格式转换，流只持有创建时那次通话的接收方。
class FrameRenderer final : public pjmedia_vid_dev_factory {
    std::shared_ptr<VideoSink> targets[2];
public:
    int localId = -1, remoteId = -1;
    FrameRenderer() : pjmedia_vid_dev_factory{} {}
    void install();
    void bind(const Windows& windows);
    std::shared_ptr<VideoSink> target(unsigned index) const;
};
} // namespace bupt
