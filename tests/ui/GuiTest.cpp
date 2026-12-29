#include "ui/MainWindow.h"
#include <QtTest/QTest>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QProcess>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QTextStream>
#include <QScreen>
#include <QBuffer>
#include <QDataStream>
#include <QUdpSocket>

using namespace talk;
bool openTestPdu(const wchar_t* path);
void closeTestPdu();

class QtCalls final : public QObject {
    Q_OBJECT
    QTemporaryDir data;
    std::unique_ptr<MainWindow> w;
    QProcess peer;
    QByteArray output;
    QList<Stats> samples;
    QStringList errors;
    QString base;
    QString dir;
    bool full=qEnvironmentVariableIsSet("BUPT_MEASURE");
    bool colored(const QPixmap& shot,const char* view) {
        const auto widget=obj<QWidget>(view);
        const auto size=QSize(1280,720).scaled(widget->size(),Qt::KeepAspectRatio);
        const auto origin=widget->mapTo(w.get(),widget->rect().center()-QRect(QPoint(),size).center());
        const auto img=shot.toImage();
        for(int y:{12,50,88}) {
            int colors=0;
            for(int x=0;x<8;++x) {
                auto pos=origin+QPoint((2*x+1)*size.width()/16, y*size.height()/100);
                auto color=img.pixelColor(pos*shot.devicePixelRatio());
                if(color.value()>100 && color.saturation()>120) ++colors;
            }
            if (colors<4) return false;
        }
        return true;
    }
    static bool marker(QWidget* view) {
        const auto image=view->grab().toImage();
        const auto size=QSize(1280,720).scaled(image.size(),Qt::KeepAspectRatio);
        // 色条源在最右侧黑条内闪烁一个 8×8 白点。这里只读白点中心。
        const int x=(image.width()-size.width())/2+size.width()*340/352;
        const int y=(image.height()-size.height())/2+size.height()*12/288;
        return image.pixelColor(x,y).value()>120;
    }
    void checkMotion() {
        auto* local=obj<QWidget>("localVideo");
        auto* remote=obj<QWidget>("remoteVideo");
        const bool a=marker(local), b=marker(remote);
        QTRY_VERIFY_WITH_TIMEOUT(marker(local)!=a,2500);
        QTRY_VERIFY_WITH_TIMEOUT(marker(remote)!=b,2500);
        QTRY_VERIFY_WITH_TIMEOUT(marker(local)==a,2500);
        QTRY_VERIFY_WITH_TIMEOUT(marker(remote)==b,2500);
        QCOMPARE(w->session().state,State::Connected);
        qInfo() << "Both markers changed and returned on" << w->screen()->name()
                << "DPR" << w->devicePixelRatioF() << "geometry" << w->geometry();
    }
    void checkBars(const QString& name) {
        QTest::qWait(500);
        auto shot=w->grab();
        QVERIFY(!shot.isNull());
        QVERIFY(shot.save(dir+"/"+name+".png"));
        QVERIFY2(colored(shot,"localVideo"),"Local preview is missing or cropped");
        QVERIFY2(colored(shot,"remoteVideo"),"Remote video is missing or cropped");
    }
    void save(QString name) {
        QTest::qWait(160);
        if (name=="video") checkBars(name);
        else QVERIFY(w->grab().save(dir+"/"+name+".png"));
    }
    template<class T> T* obj(const char* name) {
        auto* widget=w->findChild<T*>(name);
        if (!widget) qFatal("Missing component %s",name);
        return widget;
    }
    QPushButton* key(const char* name) { return obj<QPushButton>(name); }
    void press(const char* name) {
        auto* b=key(name);
        QVERIFY2(b->isEnabled() && b->isVisible(), name);
        QTest::mouseClick(b,Qt::LeftButton);
    }
    void send(QByteArray text) { peer.write(text+'\n'); }
    void launch(bool demo=true) {
        w=std::make_unique<MainWindow>(data.path(),Profile::demo(),demo);
        connect(w.get(),&MainWindow::eventBatch,this,[this](const Events& list) {
            for (auto& e:list) {
                if (auto* m=std::get_if<Stats>(&e)) samples << *m;
                if (auto* f=std::get_if<Failure>(&e)) errors << from(f->message);
            }
        });
        w->setAttribute(Qt::WA_ShowWithoutActivating);
        w->resize(1060,752);
        w->show();
    }
    bool media(std::string type) {
        for(auto& s:samples) if (s.medium==type && s.txPackets && s.rxPackets) return true;
        return false;
    }
    void awaitEnd(){
        QTRY_VERIFY_WITH_TIMEOUT(w->available(),8000);
        QTRY_VERIFY_WITH_TIMEOUT(output.contains("STATE Idle"),5000);
        QVERIFY2(!output.contains("ERROR") && !output.contains("FATAL"),output.constData());
        QVERIFY2(errors.isEmpty(),qPrintable(errors.join(" ")));
    }
    QByteArray read(QString path) {
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly)) return {};
        return f.readAll();
    }
private slots:
    void initTestCase() {
        QVERIFY(data.isValid());
        base=QCoreApplication::applicationDirPath()+"/../..";
        dir=base+(full?"/out/measurement":"/out/gui-test");
        QVERIFY(QDir().mkpath(dir));
        if (full) QVERIFY(openTestPdu((dir+"/loopback-pdu.pcap").toStdWString().c_str()));
        QFile peerLog(dir+"/peer.log");
        QVERIFY(peerLog.open(QIODevice::WriteOnly|QIODevice::Truncate));
        peerLog.close();
        if (qEnvironmentVariableIsSet("BUPT_ICON")) {
            QFile out(base+"/out/bupt.ico");
            QVERIFY(out.open(QIODevice::WriteOnly));
            QDataStream ds(&out); ds.setByteOrder(QDataStream::LittleEndian);
            const QList<int> sizes={16,20,24,32,40,48,64,128,256};
            ds<<quint16(0)<<quint16(1)<<quint16(sizes.size());
            QByteArray content;
            for(int size:sizes) {
                QBuffer buffer;
                QVERIFY(buffer.open(QIODevice::WriteOnly));
                QVERIFY(brand().pixmap(QSize(size,size),1.0).save(&buffer,"PNG"));
                ds<<quint8(size)<<quint8(size)<<quint16(0)<<quint16(1)<<quint16(32)
                  <<quint32(buffer.size())<<quint32(6+16*sizes.size()+content.size());
                content+=buffer.data();
            }
            out.write(content);
        }
        connect(&peer,&QProcess::readyReadStandardOutput,this,[this]{
            auto bytes=peer.readAllStandardOutput(); output+=bytes;
            QFile log(dir+"/peer.log");
            if(log.open(QIODevice::Append)) log.write(bytes);
        });
        peer.setProcessChannelMode(QProcess::MergedChannels);
        peer.start(base+"/build-win/bin/bupt-call.exe",
                   {"--test-media","--port","15062","--rtp","24100","--panel"});
        QVERIFY(peer.waitForStarted(5000));
        QTRY_VERIFY_WITH_TIMEOUT(output.contains("READY"),10000);
        launch();
        QTRY_VERIFY_WITH_TIMEOUT(w->available(),12000);
    }
    void addressesAndRates(){
        QCOMPARE(normalizePeer(" 192.168.2.100 "), "sip:192.168.2.100:5060");
        QCOMPARE(normalizePeer("SIP:1002@192.168.2.101:6050"),"sip:1002@192.168.2.101:6050");
        QCOMPARE(endpoint("<sip:bupt@127.0.0.1:15062;ob>"),"sip:127.0.0.1:15062");
        QVERIFY(normalizePeer("sip:1.1.1.1:65536").isEmpty());
        QVERIFY(normalizePeer("sip:1.1.1.1\r\nHeader:").isEmpty());
        QCOMPARE(duration(3661000),"01:01:01");
        auto cfg=Profile::demo(); cfg.rtp=15060; QVERIFY(!cfg.problem().isEmpty());
        cfg.rtp=25001; QVERIFY(!cfg.problem().isEmpty());
        Stats s{}; s.timestamp=10; s.txBytes=20; s.medium="audio";
        Stats next=s; next.timestamp+=2000; next.txBytes+=16000; next.rxBytes+=12000;
        auto first=Sample::derive(s,nullptr);
        QVERIFY(!first.up && !first.down);
        auto rates=Sample::derive(next,&s);
        QCOMPARE(rates.up.value_or(-1),64.0);
        QCOMPARE(rates.down.value_or(-1),48.0);
        next.medium="video"; QVERIFY(!Sample::derive(next,&s).up);
        next.medium="audio"; next.txBytes=0; QVERIFY(!Sample::derive(next,&s).up);
        next.timestamp=s.timestamp; QVERIFY(!Sample::derive(next,&s).down);
        QCOMPARE(csvField("=1+1"),"\"'=1+1\"");
    }
    void deviceSelection() {
        Settings panel(false);
        Profile lan;
        Devices list={{0,"Speaker","WMME",false,true,false},
                      {1,"Bars","Colorbar",true,false,true},
                      {2,"Null capture","Null",true,false,true},
                      {3,"Renderer","SDL",false,true,true}};
        panel.load(lan,list);
        QVERIFY(!panel.hasCamera(-1));
        QVERIFY(!panel.hasCamera(1));
        list.push_back({4,"USB camera","dshow",true,false,true});
        panel.load(lan,list);
        QVERIFY(panel.hasCamera(-1));
        QVERIFY(panel.hasCamera(4));
        QVERIFY(!panel.hasCamera(2));
        QVERIFY(!panel.hasCamera(5));
    }
    void storage(){
        Store db;
        QVERIFY(db.open(":memory:"));
        QVERIFY(db.saveContact({-1,"Alice","10.0.0.1"}));
        QVERIFY(!db.saveContact({-1,"重复","sip:10.0.0.1:5060"}));
        auto contact=db.contacts().first();
        contact.name="张同学"; QVERIFY(db.saveContact(contact));
        QCOMPARE(db.contacts().first().name,"张同学");
        QVERIFY(db.removeContact(contact.key)); QVERIFY(db.contacts().isEmpty());
        Session s; s.incoming=true; s.id=1; s.started=100; s.ended=200; s.state=State::Ended;
        s.peer="<sip:bupt@127.0.0.1:15062;ob>";
        QVERIFY(db.record(s)); s.reason="rejected"; QVERIFY(db.record(s));
        auto rows=db.history();
        QCOMPARE(rows.size(),2); QCOMPARE(rows[0].result,"已拒接"); QCOMPARE(rows[1].result,"未接来电");
        QCOMPARE(rows[0].uri,Profile::demo(true).uri());
        QVERIFY(db.eraseHistory(rows[0].key)); QCOMPARE(db.history().size(),1);
        QVERIFY(db.eraseHistory()); QVERIFY(db.history().empty());
    }
    void homeAndSettings() {
        save("home");
        press("tab5"); save("settings");
        press("tab0");
        auto* line=obj<QLineEdit>("destination");
        line->setText("invalid");
        press("dialVoice"); QVERIFY(w->available()); QVERIFY(obj<QLabel>("notice")->isVisible());
        line->setText(Profile::demo().uri()); press("dialVideo"); QVERIFY(w->available());
        line->setText(Profile::demo(true).uri());
        w->resize(900,643);
        save("small");
        w->resize(1060,752);
        press("tab1");
        auto* names=obj<QTableWidget>("contacts");
        QTimer::singleShot(120,w.get(),[&]{
            if(auto* dlg=qobject_cast<QDialog*>(qApp->activeModalWidget())) {
                dlg->findChild<QLineEdit*>("contactName")->setText("自测端 B");
                dlg->findChild<QLineEdit*>("contactUri")->setText(Profile::demo(true).uri());
                dlg->findChild<QPushButton*>("saveContact")->click();
            }
        });
        press("newContact");
        QCOMPARE(names->rowCount(),1);
        save("contacts");
        obj<QLineEdit>("searchContacts")->setText("no match");
        QCOMPARE(names->rowCount(),0);
        obj<QLineEdit>("searchContacts")->clear();
        QCOMPARE(names->rowCount(),1);
        press("tab0");
    }
    void voiceOut() {
        output.clear(); samples.clear();
        press("dialVoice"); key("dialVoice")->click();
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,6000);
        QTRY_VERIFY(output.contains("STATE Incoming"));
        save("ringing");
        send("answer");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Connected,8000);
        QTRY_VERIFY_WITH_TIMEOUT(media("audio"),6000);
        QTRY_VERIFY(output.contains("RTP audio"));
        auto time=w->session().connected;
        save("voice");
        QTest::qWait(full?13000:1250);
        QString err;
        QVERIFY2(w->findChild<QualityView*>()->exportTo(dir+"/voice.csv",err),qPrintable(err));
        press("mute"); QTRY_VERIFY(w->session().muted);
        press("mute"); QTRY_VERIFY(!w->session().muted);
        QCOMPARE(w->session().connected,time);
        send("hangup"); awaitEnd();
        QCOMPARE(obj<QTableWidget>("calls")->rowCount(),1);
    }
    void rejectIncoming() {
        output.clear(); send("voice sip:127.0.0.1:15060");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Incoming,6000);
        QCOMPARE(endpoint(from(w->session().peer)),Profile::demo(true).uri());
        save("incoming");
        press("end"); awaitEnd();
        QVERIFY(output.contains("486 Busy Here"));
        QCOMPARE(obj<QTableWidget>("calls")->item(0,2)->text(),"已拒接");
    }
    void cancelOutgoing() {
        output.clear(); press("dialVoice");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,6000);
        press("end"); awaitEnd();
        QVERIFY(output.contains("CANCEL "));
        QCOMPARE(obj<QTableWidget>("calls")->item(0,2)->text(),"已取消");
    }
    void missedIncoming() {
        output.clear(); send("voice sip:127.0.0.1:15060");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Incoming,6000);
        QTRY_VERIFY(output.contains("STATE Ringing"));
        send("cancel"); awaitEnd();
        QCOMPARE(obj<QTableWidget>("calls")->item(0,2)->text(),"未接来电");
    }
    void answerVoice() {
        output.clear(); samples.clear();
        send("voice sip:127.0.0.1:15060");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Incoming,6000);
        press("accept"); key("accept")->click();
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Connected,8000);
        QTRY_VERIFY_WITH_TIMEOUT(media("audio"),6000);
        press("end"); awaitEnd();
    }
    void videoOut() {
        output.clear(); samples.clear();
        press("dialVideo");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,6000);
        send("answer");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Connected,10000);
        QTRY_VERIFY_WITH_TIMEOUT(media("audio") && media("video"),8000);
        QTRY_VERIFY(output.contains("RTP video"));
        QVERIFY(w->session().cameraOn);
        auto* local=obj<QWidget>("localVideo");
        auto* remote=obj<QWidget>("remoteVideo");
        QVERIFY(local->isVisible() && remote->isVisible());
        QVERIFY(!local->testAttribute(Qt::WA_NativeWindow) && !remote->testAttribute(Qt::WA_NativeWindow));
        QTest::qWait(full?13000:2100);
        save("video");
        checkMotion();
        press("liveQuality");
        save("quality");
        auto* details=obj<QLabel>("streamInfo");
        QVERIFY2(details->text().contains("发送 1280×720") && details->text().contains("接收 1280×720"),
                 qPrintable(details->text()));
        auto* panel=w->findChild<QualityView*>();
        QString err;
        QVERIFY2(panel->exportTo(dir+"/video.csv",err),qPrintable(err));
        QVERIFY(read(dir+"/video.csv").contains("\"video\""));
        QVERIFY(read(dir+"/video.csv").contains("\"1280\",\"720\",\"2500000\""));
        QVERIFY(obj<QLabel>("metric0")->text()!="—");
        press("backToCall");
        checkBars("return");
        press("toggleVideo"); QTRY_VERIFY(!w->session().cameraOn);
        press("toggleVideo"); QTRY_VERIFY(w->session().cameraOn);
        samples.clear(); QTRY_VERIFY_WITH_TIMEOUT(media("video"),6000);
        checkBars("restore");
        w->resize(941,693);
        checkBars("resized");
        checkMotion();
        const auto initial=w->geometry();
        auto screens=QGuiApplication::screens();
        if (screens.size()>1) screens.append(screens.front());
        int step=0;
        for (auto* screen:screens) {
            w->move(screen->availableGeometry().center()-w->rect().center());
            QTRY_COMPARE(w->screen(),screen);
            checkBars("display-"+QString::number(step++));
            checkMotion();
        }
        w->showMinimized();
        QTest::qWait(250);
        w->showNormal();
        w->setGeometry(initial);
        w->resize(1060,752);
        checkBars("restored-window");
        checkMotion();
        press("end"); awaitEnd();
    }
    void videoIncoming() {
        output.clear(); samples.clear();
        send("video sip:127.0.0.1:15060");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Incoming,6000);
        press("accept");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Connected,10000);
        QTRY_VERIFY_WITH_TIMEOUT(media("video") && media("audio"),8000);
        checkBars("second-video");
        checkMotion();
        send("hangup"); awaitEnd();
        QTest::qWait(3200);
        save("recent");
    }
    void filterSignals() {
        press("tab2"); save("history");
        auto* history=obj<QTableWidget>("calls");
        QCOMPARE(history->rowCount(),7);
        press("tab3"); save("signals");
        auto* msgs=obj<QTableWidget>("signalsTable");
        QVERIFY(msgs->rowCount()>=36);
        auto* view=w->findChild<SignalView*>();
        QString error;
        QVERIFY(view->exportTo(dir+"/signals.csv",error));
        auto last=msgs->item(msgs->rowCount()-1,4)->text();
        view->forCall(last);
        QVERIFY(msgs->rowCount()>=6);
        for(int i=0;i<msgs->rowCount();++i) QCOMPARE(msgs->item(i,4)->text(),last);
        QVERIFY(view->exportTo(dir+"/one-call.csv",error));
        QCOMPARE(read(dir+"/one-call.csv").count('\n'),msgs->rowCount()+1);
        obj<QComboBox>("signalDirection")->setCurrentIndex(1);
        QVERIFY(msgs->rowCount()>1);
        for(int i=0;i<msgs->rowCount();++i) QCOMPARE(msgs->item(i,1)->text(),"发送");
    }
    void restartAndReconfigure() {
        w->close(); QTRY_VERIFY_WITH_TIMEOUT(w->shutdownComplete(),9000);
        w.reset(); launch();
        QTRY_VERIFY_WITH_TIMEOUT(w->available(),10000);
        QCOMPARE(obj<QTableWidget>("contacts")->rowCount(),1);
        QCOMPARE(obj<QTableWidget>("calls")->rowCount(),7);
        QVERIFY(obj<QTableWidget>("signalsTable")->rowCount()>=36);
        press("tab5"); press("applySettings");
        QTRY_VERIFY_WITH_TIMEOUT(w->available(),10000);
        output.clear();
        press("dialVoice"); QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,7000);
        press("end"); awaitEnd();
    }
    void closeDuringCall() {
        output.clear(); samples.clear(); press("dialVoice");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,6000);
        send("answer");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Connected,8000);
        w->close(); QTRY_VERIFY_WITH_TIMEOUT(w->shutdownComplete(),10000);
        QTRY_VERIFY(output.contains("RX BYE"));
        w.reset();
        Store db;
        QVERIFY(db.open(data.path()+"/calls.sqlite"));
        QCOMPARE(db.history().size(),9);
        QCOMPARE(db.history().front().result,"已拨出");
    }
    void portRecovery() {
        QUdpSocket reserved;
        QVERIFY(reserved.bind(QHostAddress::LocalHost,15060,QUdpSocket::DontShareAddress));
        launch(false);
        QTRY_VERIFY_WITH_TIMEOUT(key("applySettings")->isVisible() && key("applySettings")->isEnabled(),10000);
        QVERIFY(!w->available());
        reserved.close();
        obj<QSpinBox>("rtpPort")->setValue(15060);
        press("applySettings"); QVERIFY(!w->available());
        obj<QSpinBox>("rtpPort")->setValue(24000);
        press("applySettings");
        QTRY_VERIFY_WITH_TIMEOUT(w->available(),10000);
        output.clear(); press("dialVoice");
        QTRY_COMPARE_WITH_TIMEOUT(w->session().state,State::Ringing,6000);
        press("end"); awaitEnd();
    }
    void cleanupTestCase() {
        if(w) {
            w->close();
            QTRY_VERIFY_WITH_TIMEOUT(w->shutdownComplete(),10000);
            w.reset();
        }
        if (peer.state()!=QProcess::NotRunning) { send("quit"); QVERIFY(peer.waitForFinished(7000)); }
        QCOMPARE(peer.exitCode(),0);
        if (full) closeTestPdu();
    }
};
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    installTheme();
    QtCalls suite;
    return QTest::qExec(&suite,argc,argv);
}
#include "GuiTest.moc"
