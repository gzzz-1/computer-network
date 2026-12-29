#include "MainWindow.h"
#include <QApplication>
#include <QClipboard>
#include <QScrollArea>
#include <QScreen>
#include <QShortcut>

namespace talk {
namespace {
const QStringList titles={"发起通话","联系人","通话记录","SIP 信令","网络质量","设备与连接","通话"};
const QStringList icons={"phone","contacts","history","signal","pulse","gear"};
const QStringList nav={"通话","联系人","通话记录","SIP 信令","网络质量","设置"};
}
QWidget* MainWindow::makeRail() {
    auto* rail = new QFrame;
    rail->setObjectName("rail"); rail->setFixedWidth(196);
    auto* box=column(rail,0,5);
    box->setContentsMargins(15,24,15,22);
    auto* mast=row(nullptr,10);
    mast->setContentsMargins(7,0,0,0);
    auto* logo=label(); logo->setFixedSize(36,36);
    logo->setPixmap(brand().pixmap(QSize(36,36),2.0));
    mast->addWidget(logo); mast->addWidget(label("BUPT Talk","brand")); mast->addStretch();
    box->addLayout(mast);
    box->addSpacing(24);
    for (int i=0;i<nav.size();++i) {
        if(i==3) {
            box->addSpacing(16);
            box->addWidget(rule());
            box->addSpacing(12);
            auto* text=label("网络工具","eyebrow");
            text->setContentsMargins(17,0,0,4);
            box->addWidget(text);
        }
        if(i==5) {
            box->addStretch(1);
            current=button("返回通话","phone","primary","backToCall");
            current->setFixedHeight(44);
            connect(current,&QPushButton::clicked,this,[this]{go(Conversation);});
            current->hide();
            box->addWidget(current);
            box->addSpacing(9);
        }
        auto* tab=button("  "+nav[i],icons[i],"nav","tab"+QString::number(i));
        tab->setIconSize(QSize(20,20));
        tab->setCheckable(true);
        tab->setFixedHeight(46);
        box->addWidget(tab); tabs.append(tab);
        connect(tab,&QPushButton::clicked,this,[this,i]{go(static_cast<Page>(i));});
        auto* key=new QShortcut(QKeySequence("Ctrl+"+QString::number(i+1)),this);
        connect(key,&QShortcut::activated,tab,&QPushButton::click);
    }
    box->addSpacing(9);
    box->addWidget(rule());
    box->addSpacing(10);
    auto* user=row(nullptr,9);
    user->setContentsMargins(9,0,4,0);
    auto* device=glyph("lan","#6157d6",19);
    device->setFixedSize(34,34);
    device->setStyleSheet("background:#f0efff;border-radius:11px;");
    user->addWidget(device);
    auto* details=column(nullptr,0,3);
    details->addWidget(label(demo?(profile.sip==15060?"自测端 A":"自测端 B"):"本机","bold"));
    identity=label({},"small"); identity->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details->addWidget(identity);
    user->addLayout(details,1);
    box->addLayout(user);
    return rail;
}
QWidget* MainWindow::makeHome() {
    auto* page=new QWidget;
    auto* col=column(page,0,18);
    auto* banner=new Banner;
    auto* panel=column(banner,0,8);
    panel->setContentsMargins(26,0,18,0);
    panel->addStretch();
    auto* name=row(nullptr,7);
    name->addWidget(glyph("lan","#ebeaff",16));
    name->addWidget(label("本机 SIP 地址","bannerTitle"));
    name->addStretch(); panel->addLayout(name);
    auto* here=row(nullptr,14);
    address=label({},"address");
    address->setObjectName("localUri"); address->setTextInteractionFlags(Qt::TextSelectableByMouse);
    copy=button({},"copy","glass","copyAddress");
    copy->setFixedSize(36,34); copy->setToolTip("复制本机 SIP 地址");
    copy->setAccessibleName("复制本机 SIP 地址");
    here->addWidget(address); here->addWidget(copy); here->addStretch();
    panel->addLayout(here); panel->addStretch();
    col->addWidget(banner);
    auto* form=card();
    auto* fields=column(form,0,13);
    fields->setContentsMargins(24,16,24,22);
    auto* line=row();
    line->addWidget(label("对方地址","heading")); line->addStretch();
    auto* pick=button("从联系人选择","book","link","chooseContact");
    line->addWidget(pick);
    fields->addLayout(line);
    destination=field("输入对方 IP 或 SIP 地址","destination");
    destination->setFixedHeight(49);
    auto* add=destination->addAction(symbol("save","#675cd9",20),QLineEdit::TrailingPosition);
    add->setToolTip("保存到联系人");
    add->setObjectName("quickAdd");
    fields->addWidget(destination);
    fields->addSpacing(2);
    auto* actions=row(nullptr,14);
    voice=button("语音通话","phone","soft","dialVoice");
    video=button("视频通话","video","primary","dialVideo");
    for (auto* b:{voice,video}) {
        b->setFixedHeight(48); b->setIconSize({20,20});
        b->setStyleSheet("font-size:15px;"); actions->addWidget(b,1);
    }
    fields->addLayout(actions);
    col->addWidget(form);
    col->addWidget(directory->recentPanel,1);
    connect(copy,&QPushButton::clicked,this,[this]{
        QApplication::clipboard()->setText(profile.uri());
        toast("本机 SIP 地址已复制");
    });
    connect(voice,&QPushButton::clicked,this,[this]{ dial(destination->text(),false); });
    connect(video,&QPushButton::clicked,this,[this]{ dial(destination->text(),true); });
    connect(destination,&QLineEdit::returnPressed,voice,&QPushButton::click);
    connect(add,&QAction::triggered,this,[this]{ directory->add(destination->text().trimmed()); });
    connect(pick,&QPushButton::clicked,this,[this,pick]{ directory->choose(pick); });
    connect(directory,&Directory::browse,this,[this](bool people){go(people?People:Past);});
    connect(directory,&Directory::picked,this,[this](QString uri){
        destination->setText(uri); go(Home); destination->setFocus();
    });
    connect(directory,&Directory::redial,this,&MainWindow::dial);
    connect(directory,&Directory::trace,this,[this](QString callId){
        go(Logs); log->forCall(callId);
    });
    connect(directory,&Directory::message,this,&MainWindow::toast);
    return page;
}
void MainWindow::makeViews() {
    setWindowTitle(demo ? QString("BUPT Talk   /   本机自测 %1").arg(profile.sip==15060?"A":"B") : "BUPT Talk");
    auto* base=new QWidget;
    setCentralWidget(base);
    auto* layout=row(base,0);
    layout->addWidget(makeRail());
    auto* scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* surface=new QWidget;
    scroll->setWidget(surface);
    layout->addWidget(scroll,1);
    auto* col=column(surface,0,18);
    col->setContentsMargins(30,23,30,26);
    auto* top=row(nullptr,12);
    heading=label({},"page"); top->addWidget(heading); top->addStretch();
    badge=label(); badge->setObjectName("serviceStatus"); top->addWidget(badge);
    mode=button("局域网直连","wifi","base","connectionMode");
    mode->setIconSize(QSize(17,17)); top->addWidget(mode);
    connect(mode,&QPushButton::clicked,this,[this]{go(Preferences);});
    col->addLayout(top);
    feedback=label(); feedback->setObjectName("notice");
    feedback->setWordWrap(true); feedback->hide();
    feedbackTimer=new QTimer(this);
    feedbackTimer->setSingleShot(true);
    connect(feedbackTimer,&QTimer::timeout,feedback,&QLabel::hide);
    col->addWidget(feedback);
    stack=new QStackedWidget;
    stack->setObjectName("views");
    directory=new Directory(store,this);
    stack->addWidget(makeHome());
    stack->addWidget(directory->peoplePage);
    stack->addWidget(directory->historyPage);
    stack->addWidget(log=new SignalView(store));
    stack->addWidget(quality=new QualityView);
    stack->addWidget(settings=new Settings(demo));
    stack->addWidget(conversation=new CallPane);
    col->addWidget(stack,1);
    connect(conversation,&CallPane::command,this,&MainWindow::execute);
    connect(conversation,&CallPane::quality,this,[this]{go(Quality);});
    connect(settings,&Settings::requested,this,[this](Profile p){ setup(p,true); });
    connect(log,&SignalView::message,this,&MainWindow::toast);
    connect(quality,&QualityView::message,this,&MainWindow::toast);
    setMinimumSize(830,550);
    auto screen=QGuiApplication::primaryScreen()->availableGeometry();
    resize(std::min(1090,screen.width()-32),std::min(765,screen.height()-65));
    go(Home);
}
void MainWindow::go(Page page) {
    if(page==Home && inCall()) page=Conversation;
    if(page==Conversation && !inCall()) page=Home;
    heading->setText(page==Conversation ? (call.state==State::Incoming?"收到来电":modeName(call.mode)+"通话")
                                         : titles[page]);
    stack->setCurrentIndex(page);
    for(int i=0;i<tabs.size();++i) {
        bool on=(i==page || (i==0 && page==Conversation));
        tabs[i]->setChecked(on);
        tabs[i]->setIcon(symbol(icons[i],on?"#5246d4":"#66768c",20));
    }
    current->setVisible(inCall() && page!=Conversation);
}
void MainWindow::toast(QString text,bool bad) {
    feedback->setText(text.left(280)); feedback->setToolTip(text.toHtmlEscaped());
    feedback->setStyleSheet(QString("padding:8px 12px; border-radius:8px; background:%1; color:%2; font-size:13px;")
        .arg(bad?"#ffebef":"#e2f6f0",bad?"#b1364c":"#116853"));
    feedback->show(); feedbackTimer->start(bad?7500:3000);
}
} // namespace talk
