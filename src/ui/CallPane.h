#pragma once
#include "CallWorker.h"
#include "Design.h"

namespace talk {
class Visualizer;
class Viewport;
class VideoSurface;
class CallPane final : public QWidget {
    Q_OBJECT
    QStackedWidget* stage;
    VideoSurface *local, *remote;
    Viewport *nearView, *farView;
    QLabel *peer,*description,*clock,*note,*cameraText;
    QPushButton *accept,*finish,*mic,*camera;
    Visualizer* visual;
    Session call;
public:
    CallPane();
    void showSession(const Session& session, const QString& title, bool test);
    void lock(bool busy);
    void updateClock();
    void fitVideo(const Stats& s);
    Windows prepare();
    void showIssue(const QString& text);
signals:
    void command(talk::Action action);
    void quality();
};
} // namespace talk
