#include "Domain.h"
#include "core/Protocol.h"
#include <QDateTime>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

namespace talk {
QString from(const std::string& value) { return QString::fromStdString(value); }
QString Profile::uri() const { return QString("sip:%1:%2").arg(ip).arg(sip); }
Config Profile::config() const {
    Config c;
    c.localIp = ip.toStdString();
    c.sipPort = sip;
    c.rtpBase = rtp;
    c.testMedia = test;
    c.showTestVideo = test;
    c.frameVideo = true;
    c.microphone = mic;
    c.speaker = speaker;
    c.camera = camera;
    return c;
}
QString Profile::problem() const {
    if (!validIp(ip.toStdString()) || (test != (ip == "127.0.0.1")))
        return "请选择有效的本机 IPv4 地址";
    if (sip < 1 || sip > 65535) return "SIP 端口应为 1 至 65535";
    if (rtp < 1024 || rtp > 65480 || (rtp % 2)) return "媒体起始端口需为 1024 至 65480 之间的偶数";
    if (sip >= rtp && sip <= rtp + 33) return "SIP 端口与媒体端口范围重叠";
    return {};
}
Profile Profile::demo(bool second) {
    return {"127.0.0.1", second ? 15062 : 15060, second ? 24100 : 24000, -1,-1,-1,true};
}
QList<Address> interfaces() {
    QList<Address> result;
    for (const auto& nic : QNetworkInterface::allInterfaces()) {
        if (!(nic.flags() & QNetworkInterface::IsUp) || !(nic.flags() & QNetworkInterface::IsRunning)
            || (nic.flags() & QNetworkInterface::IsLoopBack)) continue;
        for (const auto& entry : nic.addressEntries()) {
            auto a = entry.ip();
            if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isLinkLocal()
                || !validIp(a.toString().toStdString())) continue;
            const auto name = nic.humanReadableName();
            int priority = nic.type() == QNetworkInterface::Wifi ? 0 : 1;
            if (name.contains(QRegularExpression("virtual|vmware|vEthernet|tun|tap|host.only",
                                                 QRegularExpression::CaseInsensitiveOption))) priority = 5;
            result.append({a.toString(), name, priority});
        }
    }
    std::stable_sort(result.begin(),result.end(),[](const Address& a,const Address& b){
        return a.priority < b.priority;
    });
    return result;
}
QString normalizePeer(QString text) {
    text = text.trimmed();
    if (text.startsWith("sip:", Qt::CaseInsensitive)) text = text.mid(4);
    if (!text.contains(':')) text += ":5060";
    try { return from(destination(("sip:" + text).toStdString(), false)); }
    catch (const std::exception&) { return {}; }
}
QString endpoint(const QString& text) {
    static const QRegularExpression rx("sip:(?:[^@<> ;]+@)?([0-9.]+)(?::([0-9]+))?");
    auto match = rx.match(text);
    if (!match.hasMatch()) return {};
    return "sip:" + match.captured(1) + ":" + (match.captured(2).isEmpty() ? "5060" : match.captured(2));
}
QString duration(qint64 ms) {
    auto n = std::max<qint64>(ms, 0) / 1000;
    auto fmt = [](qint64 i){ return QString::number(i).rightJustified(2, '0'); };
    return (n >= 3600 ? fmt(n/3600) + ":" : QString()) + fmt((n/60)%60) + ":" + fmt(n%60);
}
QString when(qint64 ms, bool full) {
    auto t = QDateTime::fromMSecsSinceEpoch(ms);
    if (full) return t.toString("yyyy-MM-dd HH:mm:ss.zzz");
    return t.date() == QDate::currentDate() ? t.toString("HH:mm") : t.toString("MM-dd HH:mm");
}
QString outcome(const Session& s) {
    if (s.connected) return s.incoming ? "已接听" : "已拨出";
    if (s.incoming) return s.reason == "rejected" ? "已拒接" : "未接来电";
    if (s.reason == "cancelled") return "已取消";
    if (s.reason == "timeout" || s.status == 408) return "呼叫超时";
    if (s.status == 486 || s.status == 603) return "对方忙或拒接";
    return "未接通";
}
QString caption(State state) {
    switch(state) {
    case State::Idle: return "待机";
    case State::Dialing: return "正在呼叫";
    case State::Ringing: return "等待对方接听";
    case State::Incoming: return "收到来电";
    case State::Connecting: return "正在接通";
    case State::Connected: return "通话中";
    case State::Ending: return "正在结束";
    case State::Ended: return "通话结束";
    }
    return {};
}
QString modeName(Mode m) { return m == Mode::Video ? "视频" : "语音"; }
QString errorText(const QString& reason) {
    if (reason.contains("10048") || reason.contains("in use",Qt::CaseInsensitive))
        return "当前 SIP 或媒体端口已占用，请在设置中更换端口";
    if (reason.contains("10049")) return "网卡地址已变化，请重新选择本机地址";
    if (reason.contains("invalid state")) return "通话状态已变化，请按当前状态操作";
    if (reason.contains("unknown media")) return "找不到选定的设备，请恢复默认设备";
    if (reason.contains("video not negotiated")) return "对方未协商出可发送的视频流";
    if (reason.contains("AUD_") || reason.contains("snd_dev"))
        return "音频设备不可用，请检查麦克风、扬声器及系统权限";
    if (reason.contains("VID_") || reason.contains("vid_dev"))
        return "视频设备不可用，请检查摄像头权限或占用情况";
    return reason;
}
QString csvField(QString s) {
    s.replace('"',"\"\"");
    if (s.trimmed().contains(QRegularExpression("^[=+@-]"))) s.prepend('\'');
    return '"' + s + '"';
}
bool writeCsv(const QString& path, const QList<QStringList>& rows, QString& error) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { error = f.errorString(); return false; }
    f.write("\xef\xbb\xbf",3);
    for (auto row : rows) {
        for (auto& x : row) x = csvField(x);
        auto line = (row.join(',') + "\r\n").toUtf8();
        if (f.write(line) != line.size()) { error = f.errorString(); return false; }
    }
    if (!f.commit()) { error = f.errorString(); return false; }
    return true;
}
} // namespace talk
