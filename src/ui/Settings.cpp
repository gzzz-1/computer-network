#include "Settings.h"
#include <QSettings>
#include <QGridLayout>
#include <QSignalBlocker>

namespace talk {
Profile initialProfile(const QString& path) {
    QSettings file(path+"/client.ini",QSettings::IniFormat);
    const auto candidates=interfaces();
    if (file.value("test",false).toBool()) {
        auto p=Profile::demo();
        p.sip=file.value("sip",p.sip).toInt();
        p.rtp=file.value("rtp",p.rtp).toInt();
        return p;
    }
    if (candidates.empty()) return Profile::demo();
    auto ip=file.value("ip").toString();
    auto found=std::find_if(candidates.begin(),candidates.end(),[&](const Address& a){return a.ip==ip;});
    if (found==candidates.end() && candidates.front().priority>=5) return Profile::demo();
    Profile p;
    p.ip=found==candidates.end() ? candidates.front().ip : ip;
    p.sip=file.value("sip",5060).toInt(); p.rtp=file.value("rtp",4000).toInt();
    p.mic=file.value("mic",-1).toInt(); p.speaker=file.value("out",-1).toInt();
    p.camera=file.value("video",-1).toInt();
    return p;
}
void persist(const QString& path, const Profile& p) {
    QSettings file(path+"/client.ini",QSettings::IniFormat);
    file.setValue("test",p.test); file.setValue("ip",p.ip);
    file.setValue("sip",p.sip); file.setValue("rtp",p.rtp);
    file.setValue("mic",p.mic); file.setValue("out",p.speaker); file.setValue("video",p.camera);
}
namespace {
QComboBox* dropdown(const QString& name) {
    auto* box=new Dropdown;
    box->setObjectName(name);
    box->setMinimumHeight(39);
    box->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    return box;
}
QSpinBox* port(const QString& name, bool media) {
    auto* box=new QSpinBox;
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setObjectName(name);
    box->setRange(media?1024:1,media?65480:65535);
    box->setSingleStep(media?2:1);
    box->setMinimumHeight(39);
    box->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    return box;
}
void setDevice(QComboBox* box,int id) {
    int found=box->findData(id);
    box->setCurrentIndex(found<0?0:found);
}
} // namespace
Settings::Settings(bool demo) : fixedDemo(demo) {
    setProperty("kind","card");
    auto* col=column(this,24,13);
    auto* head=row();
    head->addWidget(label("连接方式","heading")); head->addStretch();
    rescan=button("刷新网卡","refresh","link","reloadNetworks");
    head->addWidget(rescan);
    col->addLayout(head);
    network=dropdown("nic");
    sip=port("sipPort",false); rtp=port("rtpPort",true);
    auto* grid=new QGridLayout;
    grid->setContentsMargins(0,0,0,0);
    grid->setHorizontalSpacing(14); grid->setVerticalSpacing(11);
    grid->setColumnStretch(1,1); grid->setColumnStretch(3,1);
    grid->addWidget(label("本机地址"),0,0); grid->addWidget(network,0,1,1,3);
    grid->addWidget(label("SIP 端口"),1,0); grid->addWidget(sip,1,1);
    grid->addWidget(label("媒体起始端口"),1,2); grid->addWidget(rtp,1,3);
    col->addLayout(grid);
    explain=label({},"muted"); explain->setWordWrap(true);
    col->addWidget(explain);
    col->addWidget(rule());
    auto* sub=row();
    sub->addWidget(label("音视频设备","heading")); sub->addStretch();
    auto* defaults=button("恢复默认设备",{},"link","defaultDevices");
    sub->addWidget(defaults);
    col->addLayout(sub);
    auto* devices=new QGridLayout;
    devices->setContentsMargins(0,0,0,0); devices->setVerticalSpacing(10);
    devices->setHorizontalSpacing(16); devices->setColumnStretch(1,1);
    mic=dropdown("microphone"); speaker=dropdown("speaker"); camera=dropdown("camera");
    devices->addWidget(label("麦克风"),0,0); devices->addWidget(mic,0,1);
    devices->addWidget(label("扬声器"),1,0); devices->addWidget(speaker,1,1);
    devices->addWidget(label("摄像头"),2,0); devices->addWidget(camera,2,1);
    col->addLayout(devices);
    col->addStretch();
    problem=label({},"issue"); problem->setWordWrap(true); problem->hide();
    col->addWidget(problem);
    auto* actions=row();
    actions->addWidget(label("空闲时可应用更改，通信服务会重新启动。","small"));
    actions->addStretch();
    apply=button("应用设置","check","primary","applySettings");
    actions->addWidget(apply);
    col->addLayout(actions);
    connect(rescan,&QPushButton::clicked,this,[this]{loadAddresses(network->currentData().toString());});
    connect(network,&QComboBox::currentIndexChanged,this,[this]{updateMode(true);});
    connect(defaults,&QPushButton::clicked,this,[this]{
        mic->setCurrentIndex(0); speaker->setCurrentIndex(0); camera->setCurrentIndex(0);
    });
    connect(apply,&QPushButton::clicked,this,&Settings::submit);
    if (fixedDemo) {
        network->setEnabled(false); sip->setEnabled(false); rtp->setEnabled(false);
        rescan->hide(); defaults->hide();
    }
}
void Settings::updateMode(bool defaults) {
    bool test=network->currentData().toString()=="127.0.0.1";
    if (defaults) {
        sip->setValue(test?15060:5060);
        rtp->setValue(test?24000:4000);
    }
    for (auto* box : {mic,speaker,camera}) box->setEnabled(!test);
    explain->setText(fixedDemo ? "双窗口自测使用空声卡和视频色条。要连接另一台电脑，请打开 BUPT-Talk.exe。" :
        (test ? "本机自测仅连接 127.0.0.1，使用空声卡和视频色条。两端需使用不同端口。" :
         "选择与对方处于同一局域网的网卡。SIP 与音视频均使用 UDP，请在可信实验网络中使用。"));
}
void Settings::loadAddresses(const QString& ip) {
    const QSignalBlocker block(network);
    network->clear();
    for (const auto& n:interfaces()) network->addItem(n.ip+"    /    "+n.name,n.ip);
    network->addItem("127.0.0.1    /    本机自测","127.0.0.1");
    int i=network->findData(ip);
    network->setCurrentIndex(i<0?0:i);
    updateMode(i<0);
}
void Settings::load(Profile p, const Devices& list) {
    problem->hide();
    sip->setValue(p.sip); rtp->setValue(p.rtp);
    loadAddresses(p.ip);
    for (auto* box : {mic,speaker,camera}) {box->clear(); box->addItem("系统默认设备",-1);}
    for (const auto& d:list) {
        auto name=d.driver=="WMME" ? QString::fromLocal8Bit(d.name.data(),d.name.size()) : from(d.name);
        if (name.contains(QChar::ReplacementCharacter)) name=QString::fromLocal8Bit(d.name.data(),d.name.size());
        auto text=name+"    /    "+from(d.driver);
        if (d.video) {
            if(d.input && d.driver!="Null" && d.driver!="Colorbar") camera->addItem(text,d.id);
        } else {
            if (d.input) mic->addItem(text,d.id);
            if (d.output) speaker->addItem(text,d.id);
        }
    }
    setDevice(mic,p.mic); setDevice(speaker,p.speaker); setDevice(camera,p.camera);
    if (!p.test && !list.empty() && !hasCamera(p.camera))
        report("未检测到选定的摄像头。请连接摄像头后恢复默认设备并重新应用，或使用语音通话。");
}
bool Settings::hasCamera(int id) const {
    return id < 0 ? camera->count() > 1 : camera->findData(id) > 0;
}
void Settings::lock(bool locked) { apply->setEnabled(!locked); }
void Settings::report(QString err) { problem->setText(err); problem->setVisible(!err.isEmpty()); }
void Settings::submit() {
    Profile p;
    p.ip=network->currentData().toString();
    p.sip=sip->value(); p.rtp=rtp->value();
    p.test=p.ip=="127.0.0.1";
    if(!p.test) {
        p.mic=mic->currentData().toInt(); p.speaker=speaker->currentData().toInt();
        p.camera=camera->currentData().toInt();
    }
    auto err=p.problem();
    report(err);
    if (err.isEmpty()) emit requested(p);
}
} // namespace talk
