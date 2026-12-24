#pragma once
#include "api/ICallService.h"
#include <chrono>
#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace bupt {
inline std::int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

inline bool validIp(const std::string& ip) {
    std::istringstream in(ip);
    std::string part;
    int count = 0;
    while (std::getline(in, part, '.')) {
        if (part.empty() || part.size() > 3 || (part.size() > 1 && part[0] == '0')
            || part.find_first_not_of("0123456789") != std::string::npos
            || std::stoi(part) > 255) return false;
        ++count;
    }
    return count == 4 && ip.back() != '.' && std::stoi(ip) > 0 && std::stoi(ip) < 224;
}

inline unsigned number(const std::string& s, unsigned limit = 65535) {
    if (s.empty() || s.size() > 5 || s.find_first_not_of("0123456789") != std::string::npos
        || std::stoul(s) > limit) throw std::invalid_argument("invalid number: " + s);
    return static_cast<unsigned>(std::stoul(s));
}

// 首版仅接受 SIP IPv4 直连，不允许附加头、密码或多行参数。
inline std::string destination(std::string uri, bool test) {
    if (uri.compare(0,4,"sip:") != 0) throw std::invalid_argument("expected sip:[user@]IPv4[:port]");
    auto host = uri.substr(4);
    auto at = host.find('@');
    if (at != std::string::npos) {
        auto user = host.substr(0, at);
        if (user.empty() || user.size() > 64 ||
            user.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.+") != std::string::npos)
            throw std::invalid_argument("invalid SIP user");
        host.erase(0, at+1);
    }
    auto colon = host.find(':');
    if (colon != std::string::npos && !number(host.substr(colon+1)))
        throw std::invalid_argument("zero port");
    auto ip = host.substr(0, colon);
    if (!validIp(ip) || (test && ip != "127.0.0.1")) throw std::invalid_argument("invalid destination IP");
    return uri;
}

inline std::optional<Signal> readSignal(const std::string& log) {
    if (log.find("--end msg--") == std::string::npos) return {};
    std::istringstream in(log);
    std::string line;
    std::getline(in, line);
    bool tx = line.find("TX ") != std::string::npos;
    if (!tx && line.find("RX ") == std::string::npos) return {};
    Signal msg{nowMs(),tx,{},{},{}};
    while (std::getline(in,line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;
        if (msg.firstLine.empty()) { msg.firstLine = line; continue; }
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        auto key = line.substr(0,colon);
        std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return std::tolower(c);});
        auto pos = line.find_first_not_of(" \t", colon+1);
        if (pos == std::string::npos) continue;
        if (key == "call-id" || key == "i") msg.sipId = line.substr(pos);
        if (key == "cseq") msg.cseq = line.substr(pos);
    }
    if (msg.sipId.empty() || msg.cseq.empty()) return {};
    return msg;
}
} // namespace bupt
