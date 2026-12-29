#pragma once
#include "api/ICallService.h"
#include <QString>
#include <QStringList>
#include <QList>

namespace talk {
using namespace bupt;
struct Profile {
    QString ip;
    int sip = 5060, rtp = 4000, mic = -1, speaker = -1, camera = -1;
    bool test = false;
    QString uri() const;
    Config config() const;
    QString problem() const;
    static Profile demo(bool second = false);
};

struct Address { QString ip; QString name; int priority; };
QList<Address> interfaces();
QString normalizePeer(QString text);
QString endpoint(const QString& text);
QString duration(qint64 ms);
QString when(qint64 ms, bool full = false);
QString outcome(const Session& s);
QString caption(State state);
QString errorText(const QString& reason);
QString modeName(Mode mode);
QString from(const std::string& value);
QString csvField(QString text);
bool writeCsv(const QString& path, const QList<QStringList>& rows, QString& error);
} // namespace talk
