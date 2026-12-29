#include "FrameRenderer.h"
#include <pjmedia-videodev/videodev.h>
#include <pjmedia-videodev/errno.h>
#include <atomic>
#include <cstring>
#include <new>
#include <utility>
#include <stdexcept>

namespace bupt {
namespace {
using Factory = pjmedia_vid_dev_factory;
using Stream = pjmedia_vid_dev_stream;
using Params = pjmedia_vid_dev_param;
using Cap = pjmedia_vid_dev_cap;
constexpr const char* driver = "BUPT";
constexpr const char* names[] = {"Local frames", "Remote frames"};

struct Output final : Stream {
    Params params;
    std::shared_ptr<VideoSink> sink;
    Output(const Params& p, std::shared_ptr<VideoSink> s)
        : Stream{}, params(p), sink(std::move(s)) {}
};

pj_status_t getParams(Stream* base, Params* out) {
    *out = static_cast<Output*>(base)->params;
    return PJ_SUCCESS;
}
pj_status_t getCap(Stream* base, Cap cap, void* value) {
    return pjmedia_vid_dev_param_get_cap(&static_cast<Output*>(base)->params,cap,value);
}
pj_status_t setCap(Stream* base, Cap cap, const void* value) {
    auto& params = static_cast<Output*>(base)->params;
    if (cap==PJMEDIA_VID_DEV_CAP_FORMAT) {
        const auto& fmt = *static_cast<const pjmedia_format*>(value);
        if (fmt.id!=PJMEDIA_FORMAT_BGRA) return PJMEDIA_EVID_BADFORMAT;
        params.fmt = fmt;
        params.disp_size = fmt.det.vid.size;
        return PJ_SUCCESS;
    }
    return pjmedia_vid_dev_param_set_cap(&params,cap,value);
}
pj_status_t putFrame(Stream* base, const pjmedia_frame* frame) {
    if (!frame->buf || !frame->size) return PJ_SUCCESS; // PJMEDIA 心跳
    const auto& output = *static_cast<Output*>(base);
    const auto size = output.params.fmt.det.vid.size;
    // 分辨率下降时，转换器可能继续复用尺寸更大的缓冲。
    if (!size.w || !size.h || frame->size/4/size.w < size.h)
        return PJMEDIA_EVID_BADFORMAT;
    try {
        output.sink->present(static_cast<const std::uint8_t*>(frame->buf),size.w,size.h);
    } catch (...) {
        return PJ_ENOMEM; // C 回调边界
    }
    return PJ_SUCCESS;
}
pj_status_t noopStream(Stream*) { return PJ_SUCCESS; }
pj_status_t destroy(Stream* base) {
    delete static_cast<Output*>(base);
    return PJ_SUCCESS;
}
pjmedia_vid_dev_stream_op streamOps = {
    getParams,getCap,setCap,noopStream,nullptr,putFrame,noopStream,destroy
};

pj_status_t info(Factory*, unsigned index, pjmedia_vid_dev_info* out) {
    if (index>=2) return PJMEDIA_EVID_INVDEV;
    *out = {};
    std::strcpy(out->driver,driver);
    std::strcpy(out->name,names[index]);
    out->dir = PJMEDIA_DIR_RENDER;
    out->caps = PJMEDIA_VID_DEV_CAP_FORMAT | PJMEDIA_VID_DEV_CAP_OUTPUT_HIDE;
    out->fmt_cnt = 1;
    pjmedia_format_init_video(&out->fmt[0],PJMEDIA_FORMAT_BGRA,640,480,30,1);
    return PJ_SUCCESS;
}
pj_status_t defaults(pj_pool_t*, Factory*, unsigned index, Params* out) {
    if (index>=2) return PJMEDIA_EVID_INVDEV;
    *out = {};
    out->dir = PJMEDIA_DIR_RENDER;
    out->cap_id = PJMEDIA_VID_INVALID_DEV;
    out->rend_id = index;
    out->clock_rate = 90000;
    out->flags = PJMEDIA_VID_DEV_CAP_FORMAT;
    pjmedia_format_init_video(&out->fmt,PJMEDIA_FORMAT_BGRA,640,480,30,1);
    return PJ_SUCCESS;
}
pj_status_t create(Factory* factory, Params* param, const pjmedia_vid_dev_cb*,
                   void*, Stream** out) {
    if (param->dir!=PJMEDIA_DIR_RENDER || param->rend_id<0 || param->rend_id>=2)
        return PJMEDIA_EVID_INVDEV;
    if (param->fmt.id!=PJMEDIA_FORMAT_BGRA) return PJMEDIA_EVID_BADFORMAT;
    auto sink = static_cast<FrameRenderer*>(factory)->target(param->rend_id);
    if (!sink) return PJ_EINVALIDOP;
    auto* stream = new(std::nothrow) Output(*param,std::move(sink));
    if (!stream) return PJ_ENOMEM;
    stream->op = &streamOps;
    *out = stream;
    return PJ_SUCCESS;
}
pj_status_t noopFactory(Factory*) { return PJ_SUCCESS; }
unsigned count(Factory*) { return 2; }
pjmedia_vid_dev_factory_op factoryOps = {
    noopFactory,noopFactory,count,info,defaults,create,noopFactory
};
} // namespace

void FrameRenderer::install() {
    op = &factoryOps;
    if (pjmedia_vid_register_factory(nullptr,this)!=PJ_SUCCESS ||
        pjmedia_vid_dev_lookup(driver,names[0],&localId)!=PJ_SUCCESS ||
        pjmedia_vid_dev_lookup(driver,names[1],&remoteId)!=PJ_SUCCESS)
        throw std::runtime_error("cannot initialize video frame renderer");
}
void FrameRenderer::bind(const Windows& windows) {
    std::atomic_store(&targets[0],windows.localFrames);
    std::atomic_store(&targets[1],windows.remoteFrames);
}
std::shared_ptr<VideoSink> FrameRenderer::target(unsigned index) const {
    return std::atomic_load(&targets[index]);
}
} // namespace bupt
