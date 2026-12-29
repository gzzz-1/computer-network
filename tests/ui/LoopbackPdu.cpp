// 仅链接至 gui-test。记录本测试进程在 PJLIB 边界实际收发的本机 UDP 载荷。
// 使用 Wireshark Upper PDU 标签保留协议、地址和端口，不构造链路层、IP 或 UDP 包头。
// https://www.wireshark.org/docs/wsar_html/exported__pdu__tlvs_8h_source.html
#include <pj/sock.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>

namespace {
std::mutex guard;
FILE* trace=nullptr;
void u32(std::uint32_t v) { std::fwrite(&v,4,1,trace); }
void option(unsigned tag, unsigned value) {
    auto header=pj_htonl((tag<<16)|4u);
    u32(header);
    u32(pj_htonl(value));
}
void record(pj_sock_t sock,const pj_sockaddr_t* peer,const void* data,pj_ssize_t size,bool out) {
    if (!peer || size<=0 || size>65535) return;
    auto* remote=static_cast<const pj_sockaddr_in*>(peer);
    if(remote->sin_family!=pj_AF_INET() || pj_ntohl(remote->sin_addr.s_addr)!=0x7f000001) return;
    unsigned other=pj_sockaddr_in_get_port(remote);
    if (other!=15062 && (other<24100 || other>24133)) return;
    std::lock_guard<std::mutex> lock(guard);
    if(!trace) return;
    pj_sockaddr_in local{};
    int bytes=sizeof(local);
    if(pj_sock_getsockname(sock,&local,&bytes)!=PJ_SUCCESS || pj_ntohl(local.sin_addr.s_addr)!=0x7f000001) return;
    const unsigned self=pj_sockaddr_in_get_port(&local);
    const bool sip=self==15060 && other==15062;
    if (!sip && (self<24000 || self>24033 || other<24100 || other>24133)) return;
    using namespace std::chrono;
    auto ts=duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
    // 6 个四字节 TLV 值及其头部，最后是空结束标记。
    u32(ts/1000000); u32(ts%1000000); u32(52+size); u32(52+size);
    u32(pj_htonl((12u<<16)|4u));
    std::fwrite(sip?"sip":(self%2?"rtcp":"rtp"),1,4,trace);
    option(20,0x7f000001u); option(21,0x7f000001u); option(24,3);
    option(25,out?self:other); option(26,out?other:self);
    u32(0);
    std::fwrite(data,1,size,trace);
}
} // namespace
bool openTestPdu(const wchar_t* path) {
    std::lock_guard<std::mutex> lock(guard);
    trace=_wfopen(path,L"wb");
    if (!trace) return false;
    u32(0xa1b2c3d4u); u32((4u<<16)|2); u32(0); u32(0); u32(131072); u32(252);
    return true;
}
void closeTestPdu() {
    std::lock_guard<std::mutex> lock(guard);
    if(trace) std::fclose(trace);
    trace=nullptr;
}
extern "C" {
pj_status_t __real_pj_sock_sendto(pj_sock_t,const void*,pj_ssize_t*,unsigned,const pj_sockaddr_t*,int);
pj_status_t __real_pj_sock_recvfrom(pj_sock_t,void*,pj_ssize_t*,unsigned,pj_sockaddr_t*,int*);
pj_status_t __wrap_pj_sock_sendto(pj_sock_t s,const void* buf,pj_ssize_t* len,unsigned flags,const pj_sockaddr_t* to,int n) {
    auto status=__real_pj_sock_sendto(s,buf,len,flags,to,n);
    if (status==PJ_SUCCESS && len) record(s,to,buf,*len,true);
    return status;
}
pj_status_t __wrap_pj_sock_recvfrom(pj_sock_t s,void* buf,pj_ssize_t* len,unsigned flags,pj_sockaddr_t* from,int* n) {
    auto status=__real_pj_sock_recvfrom(s,buf,len,flags,from,n);
    if (status==PJ_SUCCESS && len) record(s,from,buf,*len,false);
    return status;
}
}
