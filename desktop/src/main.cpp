#include <QApplication>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QScreen>
#include "ui/MainWindow.h"

void myMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg) {
    static QFile logFile("debug.log");
    if (!logFile.isOpen()) {
        if (!logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) return;
    }
    QTextStream out(&logFile);
    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    out << timestamp << " [" << type << "] " << msg << Qt::endl;
    out.flush();
    
    // 同时输出到标准输出
    fprintf(stderr, "%s\n", msg.toLocal8Bit().constData());
}

int main(int argc, char *argv[]) {
    qInstallMessageHandler(myMessageOutput);
    QApplication app(argc, argv);
    
    // 设置应用程序属性
    app.setApplicationName("FFVideo");
    app.setApplicationVersion(FFTV_VERSION);
    app.setOrganizationName("FFTV");
    
    QScreen* target = nullptr;
    if (app.arguments().contains("--secondary-screen")) {
        for (auto* display : app.screens()) {
            if (display != app.primaryScreen()) { target = display; break; }
        }
        if (!target) return 2;
    }
    MainWindow mainWindow;
    if (target) {
        mainWindow.setScreen(target);
        const auto area = target->availableGeometry();
        QRect frame(QPoint(), mainWindow.size().boundedTo(area.size()));
        frame.moveCenter(area.center());
        mainWindow.setGeometry(frame);
        qInfo() << "FFVideo screen" << target->name() << area << frame;
    }
    mainWindow.show();
    
    return app.exec();
}
