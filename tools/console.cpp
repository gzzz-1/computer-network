#include "api/ICallService.h"
#include "core/Protocol.h"
#include <deque>
#include <iostream>
#include <mutex>
#include <thread>
#include "VideoPanel.h"

using namespace bupt;
namespace {
void print(const Session& s) {
    std::cout << "STATE " << stateName(s.state) << " id=" << s.id;
    if (s.id) std::cout << " " << (s.incoming ? "in " : "out ")
        << (s.mode == Mode::Video ? "video" : "voice") << " peer=" << s.peer
        << " Call-ID=" << s.sipId << " code=" << s.status << " muted=" << s.muted
        << " camera=" << s.cameraOn << " start=" << s.started << " connected=" << s.connected
        << " end=" << s.ended << " reason=" << s.reason;
    std::cout << std::endl;
}
void print(const Signal& e) {
    std::cout << "SIP " << e.timestamp << (e.outbound ? " TX " : " RX ") << e.firstLine
              << " Call-ID=" << e.sipId << " CSeq=" << e.cseq << std::endl;
}
void print(const Stats& s) {
    auto value = [](const std::optional<double>& n){return n ? std::to_string(*n) : "NA";};
    std::cout << "RTP " << s.medium << " " << s.codec << " " << s.direction
              << " tx=" << s.txPackets << " rx=" << s.rxPackets << " txB=" << s.txBytes
              << " rxB=" << s.rxBytes << " lost=" << s.rxLost << " loss%=" << value(s.lossPercent)
              << " jitterMs=" << value(s.jitterMs) << " id=" << s.id << " time=" << s.timestamp << std::endl;
}
void print(const Failure& e) { std::cout << "ERROR " << e.message << std::endl; }
void devices(ICallService& client) {
    for (auto& d : client.devices()) {
        std::cout << "DEVICE " << (d.video ? "video " : "audio ") << d.id
                  << (d.input ? " in" : "") << (d.output ? " out" : "")
                  << " [" << d.driver << "] " << d.name << std::endl;
    }
}
const char* commands = "voice sip:IP:port | video sip:IP:port | answer | reject | cancel | hangup\n"
    "mute | unmute | camera-on | camera-off | devices | select MIC SPEAKER CAMERA | status | quit";
void command(ICallService& client, const std::string& line, VideoPanel* panel, bool hidden) {
    std::istringstream input(line);
    std::string cmd, arg;
    input >> cmd >> arg;
    auto id = client.current().id;
    if (panel && (cmd == "video" || (cmd == "answer" && client.current().mode == Mode::Video)))
        client.bindWindows(panel->open(hidden));
    if (cmd == "voice" || cmd == "video") client.dial(arg,cmd == "voice" ? Mode::Voice : Mode::Video);
    else if (cmd == "answer") client.answer(id);
    else if (cmd == "reject") client.reject(id);
    else if (cmd == "cancel") client.cancel(id);
    else if (cmd == "hangup") client.hangup(id);
    else if (cmd == "mute" || cmd == "unmute") client.mute(id,cmd == "mute");
    else if (cmd == "camera-on" || cmd == "camera-off") client.camera(id,cmd == "camera-on");
    else if (cmd == "status") print(client.current());
    else if (cmd == "devices") devices(client);
    else if (cmd == "select") {
        int speaker, camera;
        if (!(input >> speaker >> camera)) throw std::invalid_argument("select MIC SPEAKER CAMERA");
        client.selectDevices(arg == "-1" ? -1 : int(number(arg)),speaker,camera);
        std::cout << "OK devices" << std::endl;
    } else std::cout << commands << std::endl;
}
struct Inbox {
    std::mutex guard;
    std::deque<std::string> lines;
};
} // namespace
int main(int argc, char** argv) try {
    Config cfg;
    bool listOnly = false, panelMode = false;
    for (int i = 1; i < argc; ++i) {
        std::string key = argv[i];
        if (key == "--test-media") cfg.testMedia = true;
        else if (key == "--panel") panelMode = true;
        else if (key == "--devices") listOnly = true;
        else if (key == "--help") {
            std::cout << "bupt-call [--bind IPv4] [--port N] [--rtp EVEN] [--timeout SECONDS] "
                         "[--devices] [--test-media] [--panel]\n" << commands << std::endl;
            return 0;
        } else if (++i >= argc) throw std::invalid_argument("missing option value");
        else if (key == "--bind") cfg.localIp = argv[i];
        else if (key == "--port") cfg.sipPort = number(argv[i]);
        else if (key == "--rtp") cfg.rtpBase = number(argv[i]);
        else if (key == "--timeout") cfg.timeoutSeconds = number(argv[i]);
        else throw std::invalid_argument("unknown option: " + key);
    }
    VideoPanel panel;
    auto client = createCallService(cfg);
    if (listOnly) { devices(*client); return 0; }

    Inbox inbox;
    std::thread reader([&]{
        for (;;) {
            std::string line;
            if (!std::getline(std::cin,line)) line = "quit";
            std::lock_guard<std::mutex> lock(inbox.guard);
            inbox.lines.push_back(line);
            if (line == "quit") return;
        }
    });
    std::cout << commands << "\nREADY sip:" << cfg.localIp << ":" << cfg.sipPort << std::endl;
    for (;;) {
        try {
            for (auto& e : client->poll(10)) std::visit([](auto& val){ print(val); },e);
            std::string line;
            {
                std::lock_guard<std::mutex> lock(inbox.guard);
                if (inbox.lines.empty()) continue;
                line = inbox.lines.front();
                inbox.lines.pop_front();
            }
            if (line == "quit") break;
            command(*client,line,panelMode ? &panel : nullptr,cfg.testMedia);
        } catch (const std::exception& e) { std::cout << "ERROR " << e.what() << std::endl; }
    }
    reader.join();
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FATAL " << e.what() << std::endl;
    return 1;
}
