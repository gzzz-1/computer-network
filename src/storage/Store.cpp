#include "Store.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace talk {
QString Record::elapsed() const {
    return connected ? duration(ended - connected) : QStringLiteral("—");
}
Store::Store() : db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {}
Store::~Store() {
    const QString connection = db.connectionName();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(connection);
}
bool Store::run(const QString& sql, const QVariantList& values) {
    QSqlQuery query(db);
    if (!query.prepare(sql)) { problem = query.lastError().text(); return false; }
    for (const auto& v : values) query.addBindValue(v);
    if (query.exec()) { problem.clear(); return true; }
    problem = query.lastError().nativeErrorCode() == "2067" || query.lastError().text().contains("UNIQUE")
        ? "该 SIP 地址已在联系人中" : query.lastError().text();
    return false;
}
bool Store::open(const QString& path) {
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1500");
    if (!db.open()) { problem = db.lastError().text(); return false; }
    return run("CREATE TABLE IF NOT EXISTS messages (id INTEGER PRIMARY KEY, stamp INTEGER, "
               "tx INTEGER, sip_id TEXT, cseq TEXT, summary TEXT)") &&
           run("CREATE TABLE IF NOT EXISTS contacts (id INTEGER PRIMARY KEY, name TEXT NOT NULL, "
               "uri TEXT UNIQUE NOT NULL)") &&
           run("CREATE TABLE IF NOT EXISTS calls (id INTEGER PRIMARY KEY, uri TEXT, peer TEXT, "
               "sip_id TEXT, result TEXT, reason TEXT, incoming INTEGER, video INTEGER, "
               "started INTEGER, connected INTEGER, ended INTEGER, status INTEGER)");
}
QList<Contact> Store::contacts() {
    QList<Contact> out;
    QSqlQuery q(db);
    if (!q.exec("SELECT id,name,uri FROM contacts ORDER BY name COLLATE NOCASE")) problem = q.lastError().text();
    while (q.next()) out.append({q.value(0).toLongLong(),q.value(1).toString(),q.value(2).toString()});
    return out;
}
bool Store::saveContact(Contact entry) {
    auto uri = normalizePeer(entry.uri);
    auto name = entry.name.trimmed();
    if (name.isEmpty() || name.size() > 48 || uri.isEmpty()) {
        problem = "请填写姓名和有效的 SIP 地址";
        return false;
    }
    if (entry.key < 0) return run("INSERT INTO contacts(name,uri) VALUES(?,?)", {name,uri});
    return run("UPDATE contacts SET name=?,uri=? WHERE id=?", {name,uri,entry.key});
}
bool Store::removeContact(qint64 key) { return run("DELETE FROM contacts WHERE id=?", {key}); }
bool Store::record(const Session& s) {
    if (s.state != State::Ended || !s.started || !s.ended) { problem = "缺少通话起止时间"; return false; }
    const auto peer = from(s.peer);
    auto uri = normalizePeer(peer);
    if (uri.isEmpty()) uri = endpoint(peer);
    return run("INSERT INTO calls(uri,peer,sip_id,result,reason,incoming,video,started,connected,ended,status)"
               " VALUES (?,?,?,?,?,?,?,?,?,?,?)",
               {uri,peer,from(s.sipId),outcome(s),from(s.reason),s.incoming,s.mode==Mode::Video,
                qint64(s.started),qint64(s.connected),qint64(s.ended),s.status});
}
QList<Record> Store::history() {
    QList<Record> out;
    QSqlQuery q(db);
    if (!q.exec("SELECT id,uri,peer,sip_id,result,reason,incoming,video,started,connected,ended,status "
                "FROM calls ORDER BY started DESC,id DESC")) problem = q.lastError().text();
    while (q.next()) out.append({q.value(0).toLongLong(),q.value(1).toString(),q.value(2).toString(),
         q.value(3).toString(),q.value(4).toString(),q.value(5).toString(),q.value(6).toBool(),
         q.value(7).toBool(),q.value(8).toLongLong(),q.value(9).toLongLong(),q.value(10).toLongLong(),q.value(11).toInt()});
    return out;
}
bool Store::eraseHistory(qint64 key) {
    return key < 0 ? run("DELETE FROM calls") : run("DELETE FROM calls WHERE id=?", {key});
}
bool Store::appendSignal(const Signal& e) {
    return run("INSERT INTO messages(stamp,tx,sip_id,cseq,summary) VALUES (?,?,?,?,?)",
               {qint64(e.timestamp),e.outbound,from(e.sipId),from(e.cseq),from(e.firstLine)}) &&
           run("DELETE FROM messages WHERE id <= (SELECT MAX(id)-5000 FROM messages)");
}
QList<Signal> Store::recentSignals() {
    QList<Signal> out;
    QSqlQuery q(db);
    if (!q.exec("SELECT stamp,tx,sip_id,cseq,summary FROM messages ORDER BY id")) problem = q.lastError().text();
    while (q.next()) out.append({q.value(0).toLongLong(),q.value(1).toBool(),q.value(2).toString().toStdString(),
                                 q.value(3).toString().toStdString(),q.value(4).toString().toStdString()});
    return out;
}
bool Store::clearSignals() { return run("DELETE FROM messages"); }
} // namespace talk
