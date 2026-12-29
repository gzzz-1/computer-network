#pragma once
#include "Domain.h"
#include <QObject>
#include <QTimer>

namespace talk {
using Events = std::vector<Event>;
using Devices = std::vector<Device>;
enum class Action { Voice, Video, Accept, Reject, Cancel, Hangup, Mic, Camera };
struct Request {
    Action action;
    CallId id;
    QString destination;
    bool enable;
    Windows windows;
};

// All methods execute on this object's thread, including teardown.
class CallWorker final : public QObject {
    Q_OBJECT
    std::unique_ptr<ICallService> service;
    QTimer* timer = nullptr;
    bool terminating = false;
    void release();
    void tick();
public:
    void start(Profile profile);
    void perform(Request request);
    void stop();
signals:
    void ready(talk::Profile profile, talk::Devices devices);
    void initFailed(QString message);
    void received(talk::Events events);
    void commandDone(QString problem);
    void stopped();
};
} // namespace talk
Q_DECLARE_METATYPE(talk::Events)
Q_DECLARE_METATYPE(talk::Devices)
Q_DECLARE_METATYPE(talk::Profile)
