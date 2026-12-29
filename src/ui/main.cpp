#include "MainWindow.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QStandardPaths>
#include <QMessageBox>
#include <QLockFile>
#include <QScreen>

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    app.setApplicationName("BUPT Talk");
    app.setApplicationVersion("1.0.0");
    talk::installTheme();
    QCommandLineParser parser;
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"demo-a","本机自测 A 端，使用 15060 端口"});
    parser.addOption({"demo-b","本机自测 B 端，使用 15062 端口"});
    parser.process(app);
    const bool second=parser.isSet("demo-b");
    const bool demo=second || parser.isSet("demo-a");
    const auto root=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    auto dir=root+(demo?(second?"/selftest-b":"/selftest-a"):"/client");
    // 自测双端首次同时启动时，两进程会竞争创建同一个父目录。
    QDir().mkpath(root);
    if (!QDir().mkpath(dir) && !QDir(dir).exists()) {
        QMessageBox::warning(nullptr,"BUPT Talk","无法创建本地数据目录。请检查写入权限。");
        return 1;
    }
    QLockFile lock(dir+"/active.lock");
    if (!lock.tryLock(0)) {
        QMessageBox::warning(nullptr,"BUPT Talk","此窗口已打开，或数据目录无法写入。请检查任务栏或文件夹权限。");
        return 1;
    }
    auto initial=demo?talk::Profile::demo(second):talk::initialProfile(dir);
    talk::MainWindow window(dir,initial,demo);
    if (demo) {
        auto area=app.primaryScreen()->availableGeometry();
        const auto w=std::min(970,std::max(830,area.width()/2-12));
        window.resize(w,std::min(735,area.height()-65));
        window.move(second?area.right()-w-10:area.left()+10,area.top()+(second?42:10));
    }
    window.show();
    return app.exec();
}
