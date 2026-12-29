#include "CallWorker.h"
#include <QThread>
#include <stdexcept>

namespace talk {
void CallWorker::start(Profile profile) {
    Q_ASSERT(thread() == QThread::currentThread());
    if (!timer) {
        timer = new QTimer(this);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, &CallWorker::tick);
    }
    if (service && service->current().state != State::Idle) {
        emit commandDone("通话中无法切换配置");
        return;
    }
    timer->stop();
    service.reset();
    try {
        service = createCallService(profile.config());
        auto devices = service->devices();
        emit ready(profile, std::move(devices));
        timer->start(10);
        tick();
    } catch (const std::exception& e) {
        service.reset();
        emit initFailed(QString::fromUtf8(e.what()));
    }
}
void CallWorker::tick() {
    if (!service) return;
    try {
        auto events = service->poll(0);
        if (!events.empty()) emit received(std::move(events));
        if (terminating && service->current().state==State::Idle) release();
    } catch (const std::exception& e) {
        timer->stop();
        service.reset();
        if (terminating) { release(); return; }
        emit initFailed(QString::fromUtf8(e.what()));
    }
}
void CallWorker::perform(Request r) {
    try {
        if (!service) throw std::logic_error("通信服务未启动");
        auto& core = *service;
        switch (r.action) {
        case Action::Voice:
        case Action::Video:
            if (core.current().state != State::Idle) throw std::logic_error("当前有尚未结束的通话");
            if (r.action == Action::Video) core.bindWindows(r.windows);
            core.dial(r.destination.toStdString(), r.action == Action::Video ? Mode::Video : Mode::Voice);
            break;
        case Action::Accept:
            if (core.current().id != r.id || core.current().state != State::Incoming)
                throw std::logic_error("该来电已结束");
            if (core.current().mode == Mode::Video) core.bindWindows(r.windows);
            core.answer(r.id);
            break;
        case Action::Reject: core.reject(r.id); break;
        case Action::Cancel: core.cancel(r.id); break;
        case Action::Hangup: core.hangup(r.id); break;
        case Action::Mic: core.mute(r.id, r.enable); break;
        case Action::Camera: core.camera(r.id, r.enable); break;
        }
        tick();
        emit commandDone({});
    } catch (const std::exception& e) {
        tick();
        emit commandDone(QString::fromUtf8(e.what()));
    }
}
void CallWorker::stop() {
    if (terminating) return;
    terminating=true;
    if (!service || service->current().state==State::Idle) { release(); return; }
    // 保持轮询直至收到 Ended，以便保留关闭窗口时的最后一条记录。
    auto call=service->current();
    try {
        if (call.state==State::Incoming) service->reject(call.id);
        else if (call.state==State::Connected) service->hangup(call.id);
        else if (call.state==State::Dialing || call.state==State::Ringing) service->cancel(call.id);
    } catch (const std::exception&) { release(); return; }
    QTimer::singleShot(1800,this,&CallWorker::release);
}
void CallWorker::release() {
    if (timer) timer->stop();
    service.reset();
    emit stopped();
}
} // namespace talk
