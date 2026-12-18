#include "EpisodeDownloadStore.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
QString offlinePath(const QString &episodeKey)
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto hash = QCryptographicHash::hash(episodeKey.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(root).filePath(QStringLiteral("offline/%1.mkv").arg(QString::fromLatin1(hash)));
}

QString ffmpegProgram()
{
    const QString name = QStringLiteral("ffmpeg");
    const QString bundled = QStandardPaths::findExecutable(name, {QCoreApplication::applicationDirPath()});
    return bundled.isEmpty() ? QStandardPaths::findExecutable(name) : bundled;
}
}

EpisodeDownloadStore::EpisodeDownloadStore(QObject *parent)
    : QObject(parent)
{
#ifdef Q_OS_WIN
    m_process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif
    connect(&m_process, &QProcess::started, this, [this] { emit progressChanged(m_percent); });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &EpisodeDownloadStore::readProgress);
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_errorOutput = (m_errorOutput + m_process.readAllStandardError()).right(4096);
    });
    connect(&m_process, &QProcess::finished, this, &EpisodeDownloadStore::processFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish({}, m_cancelled ? tr("已取消下载") : tr("无法启动 FFmpeg"));
    });
}

EpisodeDownloadStore::~EpisodeDownloadStore()
{
    // QProcess stops the child before QTemporaryFile removes an incomplete output.
    m_process.disconnect(this);
}

QString EpisodeDownloadStore::localFile(const QString &episodeKey) const
{
    if (episodeKey.isEmpty())
        return {};
    const QFileInfo file(offlinePath(episodeKey));
    return file.isFile() && file.size() > 0 ? file.filePath() : QString{};
}

bool EpisodeDownloadStore::isActive() const
{
    return !m_episodeKey.isEmpty();
}

void EpisodeDownloadStore::start(const QString &episodeKey, const QUrl &mediaUrl, qint64 durationSeconds)
{
    if (isActive()) {
        emit finished(episodeKey, {}, tr("已有一集正在下载"));
        return;
    }

    const auto scheme = mediaUrl.scheme();
    if (episodeKey.isEmpty() || !mediaUrl.isValid() || mediaUrl.host().isEmpty() ||
        !mediaUrl.userInfo().isEmpty() || (scheme != QStringLiteral("https") && scheme != QStringLiteral("http"))) {
        emit finished(episodeKey, {}, tr("当前集没有可下载的视频地址"));
        return;
    }

    const auto existing = localFile(episodeKey);
    if (!existing.isEmpty()) {
        emit finished(episodeKey, existing, {});
        return;
    }

    const auto ffmpeg = ffmpegProgram();
    if (ffmpeg.isEmpty()) {
        emit finished(episodeKey, {}, tr("找不到 FFmpeg，无法下载"));
        return;
    }

    const QString destination = offlinePath(episodeKey);
    if (!QDir().mkpath(QFileInfo(destination).absolutePath())) {
        emit finished(episodeKey, {}, tr("无法创建离线视频目录"));
        return;
    }

    auto partial = std::make_unique<QTemporaryFile>(destination + QStringLiteral(".XXXXXX.part"));
    if (!partial->open()) {
        emit finished(episodeKey, {}, tr("无法创建临时下载文件"));
        return;
    }
    partial->close();

    m_episodeKey = episodeKey;
    m_destination = destination;
    m_durationSeconds = durationSeconds;
    m_percent = durationSeconds > 0 ? 0 : -1;
    m_cancelled = false;
    m_errorOutput.clear();
    m_partial = std::move(partial);
    m_process.start(ffmpeg, {
        QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-xerror"),
        QStringLiteral("-progress"), QStringLiteral("pipe:1"), QStringLiteral("-nostats"),
        QStringLiteral("-rw_timeout"), QStringLiteral("15000000"),
        QStringLiteral("-protocol_whitelist"), QStringLiteral("http,https,tcp,tls,crypto"),
        QStringLiteral("-user_agent"), QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"),
        QStringLiteral("-referer"), QStringLiteral("https://www.google.com/"),
        QStringLiteral("-i"), QString::fromLatin1(mediaUrl.toEncoded()),
        QStringLiteral("-map"), QStringLiteral("0:v:0"),
        QStringLiteral("-map"), QStringLiteral("0:a:0?"),
        QStringLiteral("-c"), QStringLiteral("copy"),
        QStringLiteral("-abort_on"), QStringLiteral("empty_output"),
        QStringLiteral("-f"), QStringLiteral("matroska"),
        QStringLiteral("-y"), m_partial->fileName()
    });
}

void EpisodeDownloadStore::cancel()
{
    if (!isActive())
        return;
    m_cancelled = true;
    m_process.kill();
}

void EpisodeDownloadStore::readProgress()
{
    while (m_process.canReadLine()) {
        const auto line = m_process.readLine();
        if (m_durationSeconds <= 0 || !line.startsWith("out_time_us="))
            continue;
        bool ok = false;
        const auto timeUs = line.mid(12).trimmed().toLongLong(&ok);
        if (!ok)
            continue;
        const int percent = static_cast<int>(qBound(0.0, timeUs / 10000.0 / m_durationSeconds, 99.0));
        if (percent > m_percent) {
            m_percent = percent;
            emit progressChanged(percent);
        }
    }
}

void EpisodeDownloadStore::processFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_cancelled) {
        finish({}, tr("已取消下载"));
        return;
    }
    if (status != QProcess::NormalExit || exitCode != 0 || QFileInfo(m_partial->fileName()).size() == 0) {
        m_errorOutput += m_process.readAllStandardError();
        static const QRegularExpression httpCode(QStringLiteral("(?:HTTP error|Server returned) ([45][0-9]{2})"),
                                                 QRegularExpression::CaseInsensitiveOption);
        const auto code = httpCode.match(QString::fromUtf8(m_errorOutput)).captured(1);
        finish({}, code.isEmpty() ? tr("下载失败，视频无法读取或保存") : tr("下载失败（HTTP %1）").arg(code));
        return;
    }
    if (m_partial->rename(m_destination)) {
        m_partial->setAutoRemove(false);
        finish(m_destination, {});
    } else {
        const auto existing = localFile(m_episodeKey);
        finish(existing, existing.isEmpty() ? tr("无法保存离线视频") : QString{});
    }
}

void EpisodeDownloadStore::finish(const QString &file, const QString &error)
{
    const auto key = std::exchange(m_episodeKey, QString{});
    m_partial.reset();
    emit finished(key, file, error);
}
