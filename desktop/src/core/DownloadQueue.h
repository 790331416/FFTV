#pragma once

#include "ApiClient.h"
#include "EpisodeDownloadStore.h"
#include "../player/PlaybackUrlResolver.h"
#include <QSettings>

struct OfflineEpisode {
    QString source, videoId, title;
    int episode = 0, total = 0, line = 0;
    QString key() const;
    QString label() const;
    bool automatic = false;
    bool paused = false;
    QString error;
    QUrl input;
    int duration = 0;
};

class DownloadQueue final : public QObject {
    Q_OBJECT
public:
    explicit DownloadQueue(QObject* parent = nullptr);
    static QString key(const QString& source, const QString& id, int index);
    static int windowAnchor(int episode, int position, int duration);
    const QList<OfflineEpisode>& entries() const { return m_jobs; }
    QString localFile(const QString& id) const { return m_store.localFile(id); }
    QString activeKey() const { return m_active; }
    bool paused() const { return m_paused; }
    bool wifiOnly() const { return m_wifiOnly; }
    void setWifiOnly(bool enabled);
    void setJobsPaused(const QStringList& keys, bool paused);
    QString status(const OfflineEpisode& job) const;
    void enqueue(const models::VideoItem& video, int line, const QList<int>& indices,
                 bool automatic = false, int current = -1, int duration = 0);
    void updateWindow(const models::VideoItem& video, int line, int anchor, bool enabled);
    void setPaused(bool paused);
    void retry(const QString& key);
    void remove(const QStringList& keys);
signals:
    void changed();
    void progress(const QString& label);
private:
    void schedule();
    void startNext();
    void finish(const QString& error);
    void stopActive();
    void save();
    void restore();
    void refreshNetwork();
    OfflineEpisode* find(const QString& key);
    QNetworkAccessManager m_network;
    PlaybackUrlResolver m_resolver;
    EpisodeDownloadStore m_store;
    ApiClient m_api;
    QList<OfflineEpisode> m_jobs;
    QSettings m_settings;
    QString m_active;
    int m_percent = -1;
    bool m_paused = false;
    bool m_scheduled = false;
    bool m_wifiOnly = false;
    bool m_waitingForWifi = false;
};
