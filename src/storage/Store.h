#pragma once
#include "ui/Domain.h"
#include <QSqlDatabase>

namespace talk {
struct Contact {
    qint64 key = -1;
    QString name, uri;
};
struct Record {
    qint64 key;
    QString uri, peer, callId, result, reason;
    bool incoming, video;
    qint64 started, connected, ended;
    int status;
    QString elapsed() const;
};

class Store {
    QSqlDatabase db;
    QString problem;
    bool run(const QString& sql, const QVariantList& values = {});
public:
    Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    ~Store();
    bool open(const QString& path);
    QString error() const { return problem; }
    QList<Contact> contacts();
    bool saveContact(Contact entry);
    bool removeContact(qint64 key);
    bool record(const Session& session);
    QList<Record> history();
    bool eraseHistory(qint64 key = -1);
    bool appendSignal(const Signal& entry);
    QList<Signal> recentSignals();
    bool clearSignals();
};
} // namespace talk
