#pragma once
#include "CallPane.h"
#include "Diagnostics.h"
#include "Directory.h"
#include "Settings.h"
#include <QMainWindow>
#include <QThread>

namespace talk {
class MainWindow final : public QMainWindow {
    Q_OBJECT
    enum Page { Home, People, Past, Logs, Quality, Preferences, Conversation };
    QString folder;
    bool demo = false, online = false, starting = true, requested = false;
    bool closing = false, finished = false, waiting = false;
    Profile profile;
    Session call;
    Store store;
    QThread thread;
    CallWorker* worker;
    QStackedWidget* stack;
    QList<QPushButton*> tabs;
    QPushButton *voice, *video, *copy, *mode, *current;
    QLabel *heading, *address, *badge, *identity, *feedback;
    QTimer* feedbackTimer;
    QLineEdit* destination;
    Settings* settings;
    Directory* directory;
    SignalView* log;
    QualityView* quality;
    CallPane* conversation;
    QWidget* makeRail();
    QWidget* makeHome();
    void makeViews();
    void connectCore();
    void go(Page page);
    void toast(QString message,bool bad = false);
    void refresh();
    void setup(Profile p,bool manual);
    void onReady(Profile p, const Devices& devices);
    void onError(QString reason);
    void handle(const Events& events);
    void transition(Session next);
    void execute(Action action);
    void dial(QString uri,bool isVideo);
    void tickClock();
    bool inCall() const;
protected:
    void closeEvent(QCloseEvent* e) override;
public:
    MainWindow(QString dataPath,Profile initial,bool fixedDemo=false);
    ~MainWindow() override;
    Session session() const { return call; }
    bool available() const { return online && !starting && !waiting && !inCall() && !closing; }
    bool shutdownComplete() const { return finished; }
signals:
    void eventBatch(talk::Events events);
    void readyToExit();
};
} // namespace talk
