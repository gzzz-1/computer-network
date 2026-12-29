// 仅链接到回环测试。沿用 PJMEDIA 色条设备的时钟，输入与摄像头相同的 YUY2。
#include "api/ICallService.h"
#include <pjsua-lib/pjsua.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

using namespace bupt;
using Clock = std::chrono::steady_clock;
namespace {
unsigned width=1280, height=720;
bool dropBurst=false;

void pattern(pjmedia_frame& frame) {
    static std::vector<unsigned char> texture;
    static unsigned counter=0;
    if (texture.empty()) {
        texture.resize(width*height*4);
        unsigned noise=36847;
        for (unsigned y=0;y<height;++y) for (unsigned x=0;x<2*width;++x) {
            const unsigned pos=(y*2*width+x)*2;
            noise=1664525u*noise+1013904223u;
            int luma=122+int(40*std::sin(.52*x+.83*y)+30*std::cos(.3*x-.25*y)
                            +18*std::sin(1.73*x-.12*y)+10*std::cos(.032*x+.11*y));
            texture[pos]=luma+(y>=height/3 ? int(noise>>28)-8 : 0);
            texture[pos+1]=128;
        }
    }
    // 上部为固定细节，下部的每个区域以不同速度平移。
    ++counter;
    auto* dst=static_cast<unsigned char*>(frame.buf);
    for (unsigned y=0;y<height;++y) {
        unsigned dx=y<height/3 ? 0 : (counter*(5+y/36))%width;
        std::memcpy(dst+y*width*2,texture.data()+(y*width*2+dx)*2,width*2);
    }
    // 左上角八个灰度块编码帧序号，解码后直接读像素检测停帧。
    for (unsigned j=0;j<8;++j) for (unsigned y=0;y<32;++y)
        for (unsigned x=j*32;x<(j+1)*32;++x)
            dst[(y*width+x)*2]=(counter&(1u<<j)) ? 225 : 24;
}

struct View final : VideoSink {
    int previous=-1;
    std::atomic<unsigned> changes{0},w{0},h{0};
    void present(const std::uint8_t* data,unsigned x,unsigned y) override {
        if (x<320 || y<32) return;
        w=x;
        h=y;
        int id=0;
        for (int j=0;j<8;++j)
            if (data[(x*16+16+j*32)*4]>120) id|=1<<j;
        if (id!=previous) ++changes;
        previous=id;
    }
};
} // namespace

extern "C" {
pj_status_t __real_pjmedia_vid_dev_get_info(int,pjmedia_vid_dev_info*);
pj_status_t __wrap_pjmedia_vid_dev_get_info(int id,pjmedia_vid_dev_info* dev) {
    auto result=__real_pjmedia_vid_dev_get_info(id,dev);
    if (result==PJ_SUCCESS && !std::strcmp(dev->driver,"Colorbar")) {
        dev->fmt_cnt=1;
        pjmedia_format_init_video(dev->fmt,PJMEDIA_FORMAT_YUY2,width,height,30,1);
    }
    return result;
}

pj_status_t __real_pjsua_vid_dev_get_info(int,pjmedia_vid_dev_info*);
pj_status_t __wrap_pjsua_vid_dev_get_info(int id,pjmedia_vid_dev_info* dev) {
    auto result=__real_pjsua_vid_dev_get_info(id,dev);
    // 设备枚举仍只选色条，读取能力时走正式的采集格式选择分支。
    if (result==PJ_SUCCESS && !std::strcmp(dev->driver,"Colorbar"))
        std::strcpy(dev->driver,"Synthetic");
    return result;
}

pj_status_t __real_pjmedia_vid_dev_stream_get_frame(pjmedia_vid_dev_stream*,pjmedia_frame*);
pj_status_t __wrap_pjmedia_vid_dev_stream_get_frame(pjmedia_vid_dev_stream* stream,pjmedia_frame* frame) {
    auto result=__real_pjmedia_vid_dev_stream_get_frame(stream,frame);
    if (result==PJ_SUCCESS && frame->buf && frame->size==width*height*2) pattern(*frame);
    return result;
}

pj_status_t __real_pj_ioqueue_sendto(pj_ioqueue_key_t*,pj_ioqueue_op_key_t*,const void*,
                                    pj_ssize_t*,pj_uint32_t,const pj_sockaddr_t*,int);
pj_status_t __wrap_pj_ioqueue_sendto(pj_ioqueue_key_t* key,pj_ioqueue_op_key_t* op,const void* data,
                                    pj_ssize_t* size,pj_uint32_t flags,const pj_sockaddr_t* to,int n) {
    // 固定依赖中的 VP8 负载类型为 102。第 5 秒模拟连续三个分片丢失。
    if (dropBurst && *size>12 && (static_cast<const unsigned char*>(data)[1]&127)==102) {
        static const auto start=Clock::now();
        static std::atomic<unsigned> skipped{0};
        if (Clock::now()-start>std::chrono::seconds(5) && skipped++<3) return PJ_SUCCESS;
    }
    return __real_pj_ioqueue_sendto(key,op,data,size,flags,to,n);
}
}

int main(int argc,char** argv) try {
    if (argc!=4) return 2;
    bool caller=std::string(argv[1])=="A";
    if (std::string(argv[2])=="640") { width=640; height=480; }
    dropBurst=std::string(argv[3])=="drop";
    Config cfg;
    cfg.testMedia=cfg.frameVideo=cfg.showTestVideo=true;
    cfg.sipPort=caller ? 16050 : 16052;
    cfg.rtpBase=caller ? 25000 : 25100;
    auto service=createCallService(cfg);
    auto local=std::make_shared<View>(),remote=std::make_shared<View>();
    auto bind=[&] { service->bindWindows({0,0,local,remote}); };
    if (caller) {
        bind();
        service->dial("sip:127.0.0.1:16052",Mode::Video);
    }
    std::cout<<"READY"<<std::endl;
    auto started=Clock::now();
    while (Clock::now()-started<std::chrono::seconds(25)) {
        for (auto& event:service->poll(10)) {
            if (auto* s=std::get_if<Session>(&event)) {
                if (s->state==State::Incoming) { bind(); service->answer(s->id); }
                if (s->state==State::Ended) return 0;
            }
            if (auto* f=std::get_if<Failure>(&event)) {
                std::cerr<<f->message<<std::endl;
                return 3;
            }
            if (auto* m=std::get_if<Stats>(&event); m && m->medium=="video") {
                std::cout<<"FRAME "<<m->sendWidth<<" "<<m->sendHeight<<" "<<m->targetBps
                         <<" "<<local->w<<" "<<local->h<<" "<<local->changes
                         <<" "<<remote->w<<" "<<remote->h<<" "<<remote->changes
                         <<" "<<m->txBytes<<" "<<m->rxLost<<std::endl;
            }
        }
        auto s=service->current();
        if (caller && s.state==State::Connected && Clock::now()-started>std::chrono::milliseconds(10700))
            service->hangup(s.id);
    }
    return 4;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
}
