#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVersionNumber>

namespace {
void checkRelease(QPushButton *button, bool automatic)
{
    if (!button->isEnabled()) return;
    button->setEnabled(false);
    auto *network = new QNetworkAccessManager(button);
    QNetworkRequest request(QUrl("https://api.github.com/repos/790331416/FFTV/releases/latest"));
    request.setRawHeader("User-Agent", "FFTV");
    request.setTransferTimeout(9000);
    auto *reply = network->get(request);
    QObject::connect(reply, &QNetworkReply::finished, button, [=] {
        network->deleteLater();
        button->setEnabled(true);
        if (automatic && !QSettings().value("updates/enabled", true).toBool()) return;
        auto *parent = button->window();
        auto failed = [=] {
            if (!automatic) QMessageBox::information(parent, "检查更新", "暂时无法检查更新，请稍后再试。");
        };
        if (reply->error() != QNetworkReply::NoError) return failed();
        const auto release = QJsonDocument::fromJson(reply->readAll()).object();
        const auto tag = release.value("tag_name").toString();
        const auto version = QVersionNumber::fromString(tag.mid(1));
        if (release.value("draft").toBool(true) || release.value("prerelease").toBool(true)
            || version.segmentCount() != 3 || tag != "v" + version.toString()) return failed();
        if (version <= QVersionNumber::fromString(QApplication::applicationVersion())) {
            QSettings().setValue("updates/checked", QDateTime::currentSecsSinceEpoch());
            if (!automatic) QMessageBox::information(parent, "检查更新", "已是最新正式版。");
            return;
        }
#ifdef Q_OS_MACOS
        const QString suffix = "macOS-arm64.dmg";
#else
        const QString suffix = "Windows-x64.exe";
#endif
        const QString file = "FFTV-" + version.toString() + "-" + suffix;
        for (const auto &item : release.value("assets").toArray()) {
            const auto asset = item.toObject();
            if (asset.value("name").toString() != file || asset.value("state").toString() != "uploaded") continue;
            if (automatic && (!parent->isActiveWindow() || parent->isFullScreen())) return;
            QSettings().setValue("updates/checked", QDateTime::currentSecsSinceEpoch());
            QMessageBox prompt(QMessageBox::Information, "发现新版本",
                               "FFTV " + version.toString() + " 已发布，是否通过浏览器下载安装包？",
                               QMessageBox::NoButton, parent);
            auto *download = prompt.addButton("下载更新", QMessageBox::AcceptRole);
            prompt.addButton("稍后", QMessageBox::RejectRole);
            prompt.exec();
            if (prompt.clickedButton() == download) {
                const QUrl url("https://github.com/790331416/FFTV/releases/download/" + tag + "/" + file);
                if (!QDesktopServices::openUrl(url)) QMessageBox::information(parent, "下载地址", url.toString());
            }
            return;
        }
        failed();
    });
}
}

QWidget *releaseSettings(QWidget *parent)
{
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(16, 10, 16, 10);
    row->setStyleSheet("QCheckBox{color:#e2edf9;} QPushButton{color:#eff8ff;background:#155997;"
                       "border-radius:8px;padding:9px;} QPushButton:hover{background:#1976c4;}");
    auto *enabled = new QCheckBox("自动检查更新", row);
    enabled->setChecked(QSettings().value("updates/enabled", true).toBool());
    auto *button = new QPushButton("检查更新  ·  " + QApplication::applicationVersion(), row);
    layout->addWidget(enabled);
    layout->addStretch();
    layout->addWidget(button);
    QObject::connect(enabled, &QCheckBox::toggled, row, [](bool on) { QSettings().setValue("updates/enabled", on); });
    QObject::connect(button, &QPushButton::clicked, row, [button] { checkRelease(button, false); });
    QTimer::singleShot(3500, row, [=] {
        if (enabled->isChecked() && QDateTime::currentSecsSinceEpoch()
            - QSettings().value("updates/checked", 0).toLongLong() >= 86400) checkRelease(button, true);
    });
    return row;
}
