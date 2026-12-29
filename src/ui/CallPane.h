#pragma once
#include "CallWorker.h"
#include "Design.h"

namespace talk {
class Visualizer;
class VideoSurface;
class CallPane final : public QWidget {
    Q_OBJECT
    QStackedWidget* stage;
    VideoSurface *local, *remote;
    QLabel *peer,*description,*clock,*note,*cameraText;
    QPushButton *accept,*finish,*mic,*camera;
    Visualizer* visual;
    Session call;
public:
    CallPane();
    void showSession(const Session& session, const QString& title, bool test);
    void lock(bool busy);
    void updateClock();
    Windows prepare();
    void showIssue(const QString& text);
signals:
    void command(talk::Action action);
    void quality();
};
} // namespace talk
