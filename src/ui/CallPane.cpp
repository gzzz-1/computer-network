#include "CallPane.h"
#include <QDateTime>
#include <QPainter>
#include <cmath>
#include <mutex>
#include <utility>

namespace talk {
// 每路只保留最新帧。窗口拖动、切屏或暂时隐藏时，媒体线程不用等待界面。
class LatestFrame final : public VideoSink {
    std::mutex mutex;
    QImage pending;
public:
    void present(const std::uint8_t* data, unsigned w, unsigned h) override {
        auto image = QImage(data,int(w),int(h),int(w*4),QImage::Format_RGB32).copy();
        std::lock_guard<std::mutex> lock(mutex);
        pending.swap(image);
    }
    QImage take() {
        std::lock_guard<std::mutex> lock(mutex);
        return std::exchange(pending,QImage{});
    }
};

class VideoSurface final : public QWidget {
    std::shared_ptr<LatestFrame> frames;
    QImage current;
    QTimer refresh;
    void pull() {
        if (!frames) return;
        auto image = frames->take();
        if (!image.isNull()) {
            current.swap(image);
            update();
        }
    }
public:
    VideoSurface() {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        setMinimumSize(120,90);
        refresh.setInterval(16);
        connect(&refresh,&QTimer::timeout,this,[this]{pull();});
    }
    std::shared_ptr<VideoSink> prepare() {
        current = {};
        frames = std::make_shared<LatestFrame>();
        return frames;
    }
    void clear(bool detach) {
        current = {};
        if (detach) frames.reset();
        else if (frames) frames->take();
        update();
    }
protected:
    void showEvent(QShowEvent*) override { pull(); refresh.start(); }
    void hideEvent(QHideEvent*) override { refresh.stop(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#1a1e3d"));
        if (current.isNull()) return;
        QRect target(QPoint(),current.size().scaled(size(),Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target,current);
    }
};

// Decorative waiting indicator. The diagnostics page shows measured rates.
class Visualizer : public QWidget {
    QTimer animation;
    double phase=0;
    Mode mode=Mode::Voice;
    bool connected=false;
public:
    Visualizer() {
        setMinimumHeight(148);
        animation.setInterval(50);
        connect(&animation,&QTimer::timeout,this,[this]{ phase+=.1; update(); });
    }
    void setCall(Mode m,bool active) { mode=m; connected=active; update(); }
    void showEvent(QShowEvent*) override { animation.start(); }
    void hideEvent(QHideEvent*) override { animation.stop(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width()/2.,height()/2.);
        QRadialGradient glow(0,0,200);
        glow.setColorAt(0,QColor("#443b90")); glow.setColorAt(1,QColor(26,30,61,0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(QPointF(),210,210);
        for(int i=-35;i<=35;++i) {
            const int x=i*10;
            double v=std::cos(i*.35+phase)*std::sin(i*.1-phase);
            double h=1.+(17+16*v)*std::exp(-.045*std::abs(i));
            p.setPen(QPen(QColor(153,164,255,150-std::abs(i)*4),3,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(QPointF(x,-h),QPointF(x,h));
        }
        p.setPen(Qt::NoPen);
        for(int i=0;i<3;++i) {
            double r=45+std::fmod(phase*8+i*14,42.);
            p.setBrush(QColor(142,124,255,int((88-r)*1.25)));
            p.drawEllipse(QPointF(),r,r);
        }
        p.setBrush(QColor(connected?"#178c82":"#695de8"));
        p.drawEllipse(QPointF(),44,44);
        symbol(mode==Mode::Voice?"phone":"video","white",36).paint(&p,QRect(-18,-18,36,36));
    }
};
CallPane::CallPane() {
    auto* col=column(this,0,14);
    auto* top=card();
    auto* row1=row(top,15);
    row1->setContentsMargins(20,16,20,16);
    peer=label({},"heading"); peer->setObjectName("peer");
    description=label({},"muted"); description->setObjectName("stateText");
    peer->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    description->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    auto* who=column(nullptr,0,4); who->addWidget(peer); who->addWidget(description);
    row1->addLayout(who,1);
    clock=label("00:00","time"); clock->setObjectName("elapsed");
    row1->addWidget(clock);
    auto* metrics=button("网络质量","pulse","soft","liveQuality");
    row1->addWidget(metrics);
    connect(metrics,&QPushButton::clicked,this,&CallPane::quality);
    col->addWidget(top);
    auto* base=new QFrame;
    base->setObjectName("surface");
    auto* content=column(base,14,6);
    stage=new QStackedWidget;
    visual=new Visualizer;
    stage->addWidget(visual);
    auto* video=new QWidget;
    auto* split=row(video,12);
    local=new VideoSurface; remote=new VideoSurface;
    local->setObjectName("localVideo");
    remote->setObjectName("remoteVideo");
    auto* left=column(nullptr,0,10);
    auto* right=column(nullptr,0,10);
    left->addWidget(remote,1); right->addWidget(local,1);
    auto* remoteTitle=label("对方画面");
    cameraText=label("本地预览");
    for(auto* text : {remoteTitle,cameraText}) {
        text->setStyleSheet("font-size:13px;color:#d6ddfa;");
        text->setAlignment(Qt::AlignCenter);
    }
    left->addWidget(remoteTitle); right->addWidget(cameraText);
    split->addLayout(left,1); split->addLayout(right,1);
    stage->addWidget(video);
    content->addWidget(stage,1);
    col->addWidget(base,1);
    note=label({},"issue");
    note->setWordWrap(true); note->hide();
    col->addWidget(note);
    auto* controls=card();
    auto* line=row(controls,12);
    line->setContentsMargins(12,16,12,16);
    line->addStretch();
    mic=button("静音","mic","base","mute");
    camera=button("关闭摄像头","video","base","toggleVideo");
    accept=button("接听","phone","answer","accept");
    finish=button("挂断","hang","danger","end");
    for(auto* b:{mic,camera,accept,finish}) {
        b->setMinimumSize(123,46);
        line->addWidget(b);
    }
    line->addStretch();
    col->addWidget(controls);
    connect(accept,&QPushButton::clicked,this,[this]{emit command(Action::Accept);});
    connect(mic,&QPushButton::clicked,this,[this]{emit command(Action::Mic);});
    connect(camera,&QPushButton::clicked,this,[this]{emit command(Action::Camera);});
    connect(finish,&QPushButton::clicked,this,[this]{
        if (call.state==State::Incoming) emit command(Action::Reject);
        else if (call.state==State::Connected) emit command(Action::Hangup);
        else if (call.state==State::Dialing || call.state==State::Ringing) emit command(Action::Cancel);
    });
}
Windows CallPane::prepare() {
    return {0,0,local->prepare(),remote->prepare()};
}
void CallPane::lock(bool busy) {
    bool active=call.state==State::Connected;
    accept->setEnabled(!busy && call.state==State::Incoming);
    mic->setEnabled(!busy && active);
    camera->setEnabled(!busy && active && call.mode==Mode::Video);
    finish->setEnabled(!busy && (active || call.state==State::Incoming ||
                           call.state==State::Dialing || call.state==State::Ringing));
}
void CallPane::showSession(const Session& s, const QString& title, bool test) {
    if (call.id!=s.id || call.started!=s.started) showIssue({});
    if (s.state==State::Ended || s.state==State::Idle) {
        local->clear(true);
        remote->clear(true);
    } else if (call.cameraOn && !s.cameraOn) {
        local->clear(false);
    }
    call=s;
    bool active=s.state==State::Connected;
    bool incoming=s.state==State::Incoming;
    bool video=s.mode==Mode::Video;
    peer->setText(title); peer->setToolTip(title.toHtmlEscaped());
    QString status=modeName(s.mode)+"通话  ·  "+caption(s.state);
    if(test) status+=video?"  ·  视频色条 / 空声卡":"  ·  空声卡自测";
    description->setText(status);
    description->setToolTip(from(s.peer).toHtmlEscaped());
    visual->setCall(s.mode,active);
    bool viewing=video && s.connected && (active || s.state==State::Ending);
    stage->setCurrentIndex(viewing?1:0);
    if (viewing) {
        cameraText->setText(s.cameraOn?"本地预览":"摄像头已关闭");
        local->setVisible(s.cameraOn);
    }
    if (s.state==State::Idle) local->show();
    accept->setVisible(incoming);
    mic->setVisible(active); camera->setVisible(active && video);
    mic->setText(s.muted?" 解除静音":" 静音");
    mic->setIcon(symbol(s.muted?"mute":"mic",s.muted?"#cf4254":"#566581"));
    camera->setText(s.cameraOn?" 关闭摄像头":" 开启摄像头");
    camera->setIcon(symbol(s.cameraOn?"video":"noVideo",s.cameraOn?"#566581":"#cf4254"));
    finish->setText(incoming?" 拒接":s.connected?" 挂断":" 取消呼叫");
    clock->setVisible(s.connected!=0);
    updateClock();
    lock(false);
}
void CallPane::updateClock() {
    if (call.connected) clock->setText(duration(QDateTime::currentMSecsSinceEpoch()-call.connected));
}
void CallPane::showIssue(const QString& text) {
    note->setText(text); note->setVisible(!text.isEmpty());
}
} // namespace talk
