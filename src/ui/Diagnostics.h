#pragma once
#include "Design.h"
#include "storage/Store.h"

namespace talk {
class SignalView final : public QFrame {
    Q_OBJECT
    Store& store;
    QList<Signal> data;
    QComboBox* direction;
    QLineEdit* search;
    QTableWidget* messages;
    QLabel *count, *current;
    QStackedWidget* body;
    QPushButton *filter, *copy;
    bool matches(const Signal& s) const;
    void appendRow(const Signal& s);
    void refresh();
    void updateFooter();
    void exportFile();
public:
    explicit SignalView(Store& db);
    void add(const Signal& s);
    void forCall(const QString& callId);
    bool exportTo(const QString& path, QString& error) const;
signals:
    void message(QString text, bool bad);
};

struct Sample {
    Stats stats;
    std::optional<double> up, down;
    static Sample derive(const Stats& s,const Stats* last);
};
class Plot;
class QualityView final : public QFrame {
    Q_OBJECT
    QComboBox* medium;
    QPushButton* save;
    QLabel *summary,*codec,*packetTotals,*rates[4];
    QStackedWidget* body;
    Plot* graph;
    QList<Sample> streams[2];
    Session call;
    void refresh();
public:
    QualityView();
    void track(const Session& s);
    void add(const Stats& s);
    bool exportTo(const QString& path, QString& error) const;
signals:
    void message(QString text, bool bad);
};
} // namespace talk
