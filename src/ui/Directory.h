#pragma once
#include "Design.h"
#include "storage/Store.h"

namespace talk {
class Directory final : public QObject {
    Q_OBJECT
    Store& store;
    QWidget* owner;
    QLineEdit *query, *pastQuery;
    QComboBox* type;
    QTableWidget *names, *calls;
    QPushButton* erase;
    QStackedWidget *peopleBody, *historyBody, *recentBody;
    QWidget* recentList;
    QVBoxLayout* recent;
    QList<Contact> contacts;
    QList<Record> records;
    void edit(Contact entry);
    void refreshPeople();
    void refreshHistory();
    void refreshRecent();
    void showRecord(Record record);
    void exportHistory();
    QList<Record> filtered() const;
public:
    Directory(Store& database, QWidget* window);
    QWidget* peoplePage;
    QWidget* historyPage;
    QWidget* recentPanel;
    void refresh();
    QString nameFor(const QString& uri) const;
    void add(const QString& uri);
    void choose(QWidget* anchor);
signals:
    void picked(QString uri);
    void redial(QString uri, bool video);
    void browse(bool people);
    void trace(QString callId);
    void message(QString text, bool bad);
};
} // namespace talk
