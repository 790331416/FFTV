#ifndef EPISODEDOWNLOADSTORE_H
#define EPISODEDOWNLOADSTORE_H

#include <QProcess>
#include <QTemporaryFile>
#include <QUrl>
#include <memory>

class EpisodeDownloadStore : public QObject
{
    Q_OBJECT

public:
    explicit EpisodeDownloadStore(QObject *parent = nullptr);
    ~EpisodeDownloadStore() override;

    QString localFile(const QString &episodeKey) const;
    bool isActive() const;
    void start(const QString &episodeKey, const QUrl &mediaUrl, qint64 durationSeconds = 0);
    void cancel();

signals:
    // -1 indicates that the episode duration is unknown.
    void progressChanged(int percent);
    void finished(const QString &episodeKey, const QString &localFile, const QString &error);

private:
    void readProgress();
    void processFinished(int exitCode, QProcess::ExitStatus status);
    void finish(const QString &file, const QString &error);

    QString m_episodeKey;
    QString m_destination;
    qint64 m_durationSeconds = 0;
    int m_percent = -1;
    bool m_cancelled = false;
    QByteArray m_errorOutput;
    std::unique_ptr<QTemporaryFile> m_partial;
    QProcess m_process;
};

#endif
