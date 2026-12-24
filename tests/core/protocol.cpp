#include "core/Protocol.h"
#include <iostream>
using namespace bupt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "failed: " #expr; return 1; } } while (0)

int main() {
    CHECK(validIp("192.168.1.1"));
    for (auto bad : {"","0.0.0.0","224.0.0.1","1.2.3.4.","127.0.0.01","1.2.3.256","localhost"})
        CHECK(!validIp(bad));
    CHECK(destination("sip:b@127.0.0.1:5060",true) == "sip:b@127.0.0.1:5060");
    for (auto bad : {"sip:127.0.0.1:0","sip:127.0.0.1:65536","sip:127.0.0.1:5\r\nHeader",
                     "sip:192.168.1.1","sips:a@127.0.0.1","sip:foo@a@127.0.0.1"}) {
        try { destination(bad,true); CHECK(false); } catch (const std::invalid_argument&) {}
    }
    auto msg = readSignal("log: RX 250 bytes from UDP:\nSIP/2.0 200 OK\r\ni: abc\r\nCSeq: 42 CANCEL\r\n\r\n--end msg--");
    CHECK(msg && !msg->outbound && msg->sipId == "abc" && msg->cseq == "42 CANCEL");
    CHECK(!readSignal("unrelated line"));
    return 0;
}
