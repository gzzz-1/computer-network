#include "MainWindow.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QEventLoop>
#include <QPointer>
#include <QTimer>

namespace talk {
MainWindow::MainWindow(QString dataPath,Profile initial,bool fixedDemo)
    : folder(std::move(dataPath)), demo(fixedDemo), profile(initial) {
    QDir().mkpath(folder);
    QString error;
    if (!store.open(folder+"/calls.sqlite")) error=store.error();
    makeViews();
    if (!error.isEmpty()) toast("无法打开本地数据库，联系人和历史记录不可用。"+error,true);
    connectCore();
    auto* timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,&MainWindow::tickClock);
    timer->start(250);
    setup(initial,false);
}
void MainWindow::connectCore() {
    worker=new CallWorker;
    worker->moveToThread(&thread);
    connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
    connect(worker,&CallWorker::ready,this,&MainWindow::onReady);
    connect(worker,&CallWorker::received,this,&MainWindow::handle);
    connect(worker,&CallWorker::initFailed,this,&MainWindow::onError);
    connect(worker,&CallWorker::commandDone,this,[this](QString problem){
        waiting=false;
        if (starting && !problem.isEmpty()) { starting=false; requested=false; }
        if (!problem.isEmpty()) toast(errorText(problem),true);
        refresh();
    });
    connect(worker,&CallWorker::stopped,&thread,&QThread::quit,Qt::DirectConnection);
    connect(&thread,&QThread::finished,this,[this]{
        if (call.id && !call.ended) {
            call.ended=QDateTime::currentMSecsSinceEpoch();
            call.state=State::Ended;
            call.reason="app exit";
            store.record(call);
        }
        finished=true;
        emit readyToExit();
        // Do not destroy native video surfaces until the service has shut down.
        QTimer::singleShot(0,this,&QWidget::close);
    });
    thread.start();
}
MainWindow::~MainWindow() {
    if(thread.isRunning()) {
        QEventLoop loop;
        connect(&thread,&QThread::finished,&loop,&QEventLoop::quit);
        if(!closing) { closing=true; QMetaObject::invokeMethod(worker,&CallWorker::stop,Qt::QueuedConnection); }
        if(thread.isRunning()) loop.exec();
    }
    thread.wait();
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if (finished) { event->accept(); return; }
    event->ignore();
    if (closing) return;
    closing=true;
    setEnabled(false);
    badge->setText("正在退出");
    QMetaObject::invokeMethod(worker,&CallWorker::stop,Qt::QueuedConnection);
}
void MainWindow::setup(Profile p,bool manual) {
    if(manual && (starting || waiting || inCall())) { toast("请在通话结束后再切换设置",true); return; }
    starting=true; requested=manual;
    if (!manual) settings->load(p,{});
    refresh();
    QMetaObject::invokeMethod(worker,[w=worker,p]{w->start(p);},Qt::QueuedConnection);
}
void MainWindow::onReady(Profile p,const Devices& devices) {
    if (closing) return;
    bool changed=profile.test!=p.test || profile.sip!=p.sip;
    profile=p; online=true; starting=false;
    settings->load(p, devices);
    if (changed) destination->clear();
    if (profile.test && destination->text().isEmpty())
        destination->setText(profile.sip==15060?"sip:127.0.0.1:15062":"sip:127.0.0.1:15060");
    if (requested) {
        if (!demo) persist(folder,profile);
        go(Home); toast("已应用连接与设备设置");
    }
    requested=false;
    refresh();
}
void MainWindow::onError(QString reason) {
    if(closing) return;
    starting=false; online=false; requested=false; waiting=false;
    if (inCall()) {
        call.ended=QDateTime::currentMSecsSinceEpoch();
        call.state=State::Ended; call.reason="service error";
        transition(call); transition({});
    }
    refresh(); go(Preferences);
    settings->report("启动失败。"+errorText(reason)+"。请检查网卡、端口和设备后重新应用。");
    settings->setToolTip(reason.toHtmlEscaped());
}
bool MainWindow::inCall() const { return call.state!=State::Idle; }
void MainWindow::refresh() {
    voice->setEnabled(available()); video->setEnabled(available());
    destination->setEnabled(available());
    copy->setEnabled(online&&!starting);
    settings->lock(starting || waiting || inCall());
    conversation->lock(waiting || !online);
    current->setVisible(inCall() && stack->currentIndex()!=Conversation);
    identity->setText(profile.ip);
    address->setText(profile.uri());
    mode->setText(profile.test?" 本机自测":" 局域网直连");
    mode->setIcon(symbol(profile.test?"lan":"wifi"));
    QString text=starting?"启动中":(!online?"未连接":(inCall()?caption(call.state):"就绪"));
    badge->setText("●  "+text);
    badge->setStyleSheet("font-size:13px;font-weight:600;color:"+QString(
        starting?"#927324":(!online?"#b13d52":(inCall()?"#5c50dd":"#088365")))+";");
    tickClock();
}
void MainWindow::handle(const Events& batch) {
    for (const auto& event:batch) {
        if (auto* s=std::get_if<Session>(&event)) transition(*s);
        else if (auto* e=std::get_if<Signal>(&event)) log->add(*e);
        else if (auto* m=std::get_if<Stats>(&event)) {
            quality->add(*m);
            conversation->fitVideo(*m);
        }
        else if (auto* f=std::get_if<Failure>(&event)) {
            auto message=errorText(from(f->message));
            if (inCall()) conversation->showIssue(message);
            toast(message,true);
        }
    }
    emit eventBatch(batch);
}
void MainWindow::transition(Session next) {
    const bool newCall = !inCall() && next.id;
    call=std::move(next);
    quality->track(call);
    conversation->showSession(call,directory->nameFor(from(call.peer)),profile.test);
    if (newCall) {
        feedback->hide();
        if (call.state==State::Incoming) {
            if (auto* pop=qApp->activePopupWidget()) pop->close();
            if (auto* dialog=qobject_cast<QDialog*>(qApp->activeModalWidget())) dialog->reject();
            if (isMinimized()) showNormal();
            raise(); QApplication::alert(this,10000);
        }
        go(Conversation);
    } else if (call.state==State::Ended) {
        if (!store.record(call)) toast(store.error(),true);
        else {
            directory->refresh();
            if(!closing) toast(call.connected ? "通话结束，时长 "+duration(call.ended-call.connected) : outcome(call));
        }
    } else if (call.state==State::Idle && stack->currentIndex()==Conversation) go(Home);
    else if (stack->currentIndex()==Conversation) go(Conversation);
    refresh();
}
void MainWindow::tickClock() {
    if(!inCall()) return;
    conversation->updateClock();
    QString label=call.connected?duration(QDateTime::currentMSecsSinceEpoch()-call.connected):caption(call.state);
    current->setText(" 返回  "+label);
}
void MainWindow::dial(QString text,bool isVideo) {
    if (!available()) {
        if(inCall()) go(Conversation);
        else if(!online) go(Preferences);
        toast("当前无法呼叫，请检查通话状态和连接设置",true);
        return;
    }
    auto uri=normalizePeer(text);
    if (uri.isEmpty()) { toast("请填写有效的 IPv4 或 SIP 地址，例如 sip:192.168.1.101:5060",true); destination->setFocus(); return; }
    if (endpoint(uri)==profile.uri()) { toast("这是本机地址，请填写对方的 SIP 地址",true); return; }
    if (profile.test && !endpoint(uri).startsWith("sip:127.0.0.1:")) {
        toast("本机自测只能呼叫 127.0.0.1。双机通话请在设置中选择局域网地址。",true);
        return;
    }
    destination->setText(uri);
    execute(isVideo?Action::Video:Action::Voice);
}
void MainWindow::execute(Action action) {
    if(waiting || closing || !online || starting) return;
    const bool openingVideo = action==Action::Video || (action==Action::Accept && call.mode==Mode::Video);
    // 实际设备缺失时，PJMEDIA 的默认采集源可能回退到 Colorbar。
    if (openingVideo && !profile.test && !settings->hasCamera(profile.camera)) {
        if (action==Action::Accept)
            conversation->showIssue("本机没有可用摄像头。请拒接后改拨语音，或连接摄像头并重新应用设置。");
        else
            toast("未检测到可用摄像头。请连接设备并在设置中重新应用，或改拨语音。",true);
        return;
    }
    Request r{action,call.id,destination->text(),false,{}};
    if (action==Action::Mic) r.enable=!call.muted;
    if (action==Action::Camera) r.enable=!call.cameraOn;
    if (openingVideo) r.windows=conversation->prepare();
    feedback->hide();
    conversation->showIssue({});
    waiting=true;
    refresh();
    QMetaObject::invokeMethod(worker,[w=worker,r]{w->perform(r);},Qt::QueuedConnection);
}
} // namespace talk
