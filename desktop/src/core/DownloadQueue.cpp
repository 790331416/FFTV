#include "DownloadQueue.h"
#include <QFile>
#include <QTimer>
#include <algorithm>

QString DownloadQueue::key(const QString& source, const QString& id, int index)
{
    return id.isEmpty() ? QString{} : QString("%1|%2|%3").arg(source, id).arg(index);
}

QString OfflineEpisode::key() const { return DownloadQueue::key(source, videoId, episode); }
QString OfflineEpisode::label() const { return QObject::tr("%1 · 第 %2 集").arg(title).arg(episode + 1); }

DownloadQueue::DownloadQueue(QObject* parent)
    : QObject(parent), m_resolver(&m_network, nullptr)
{
    restore();
    auto* networkTimer = new QTimer(this);
    networkTimer->setInterval(2000);
    connect(networkTimer, &QTimer::timeout, this, &DownloadQueue::refreshNetwork);
    networkTimer->start();
    refreshNetwork();
    connect(&m_api, &ApiClient::detailCompleted, this, [this](const models::VideoItem& video) {
        const auto* job = find(m_active);
        if (!job) return;
        const auto urls = episodeUrlsForLine(video.getRawPlayUrl().section("$$$", job->line, job->line));
        m_resolver.resolve(QUrl(urls.value(job->episode)));
    });
    connect(&m_api, &ApiClient::detailFailed, this, &DownloadQueue::finish);
    connect(&m_resolver, &PlaybackUrlResolver::failed, this, &DownloadQueue::finish);
    connect(&m_resolver, &PlaybackUrlResolver::resolved, this, [this](const QUrl& url) {
        if (const auto* job = find(m_active)) m_store.start(m_active, url, job->duration);
    });
    connect(&m_store, &EpisodeDownloadStore::finished, this,
            [this](const QString& id, const QString&, const QString& error) {
        if (id == m_active) finish(error);
        else schedule();
    });
    connect(&m_store, &EpisodeDownloadStore::progressChanged, this, [this](int percent) {
        m_percent = percent;
        if (const auto* job = find(m_active)) emit progress(job->label() + "  " + status(*job));
    });
    schedule();
}

OfflineEpisode* DownloadQueue::find(const QString& id)
{
    for (auto& job : m_jobs) if (job.key() == id) return &job;
    return nullptr;
}

QString DownloadQueue::status(const OfflineEpisode& job) const
{
    if (!job.error.isEmpty()) return job.error;
    if (!localFile(job.key()).isEmpty()) return tr("已缓存");
    if (job.key() == m_active)
        return m_percent < 0 ? tr("下载中") : tr("下载中 %1%").arg(m_percent);
    if (m_paused || job.paused) return tr("已暂停");
    return m_waitingForWifi ? tr("等待 Wi-Fi") : tr("排队中");
}

void DownloadQueue::schedule()
{
    if (m_scheduled) return;
    m_scheduled = true;
    QTimer::singleShot(0, this, [this] { m_scheduled = false; startNext(); });
}

void DownloadQueue::startNext()
{
    if (m_paused || m_waitingForWifi || !m_active.isEmpty() || m_store.isActive()) return;
    for (const auto& job : std::as_const(m_jobs)) {
        if (job.paused || !job.error.isEmpty() || !localFile(job.key()).isEmpty()) continue;
        m_active = job.key();
        m_percent = -1;
        emit changed();
        if (job.input.isEmpty()) m_api.getVideoDetail(job.videoId, job.source);
        else m_resolver.resolve(job.input);
        return;
    }
}

void DownloadQueue::finish(const QString& error)
{
    if (auto* job = find(m_active)) job->error = error;
    m_active.clear();
    save();
    emit changed();
    schedule();
}

void DownloadQueue::stopActive()
{
    m_active.clear();
    m_api.cancelDetail();
    m_resolver.cancel();
    m_store.cancel();
}

void DownloadQueue::setPaused(bool paused)
{
    m_paused = paused;
    if (paused) stopActive();
    save();
    emit changed();
    schedule();
}

void DownloadQueue::retry(const QString& id)
{
    auto* job = find(id);
    if (!job || job->error.isEmpty()) return;
    job->error.clear();
    job->paused = false;
    job->input.clear();
    save();
    emit changed();
    schedule();
}

void DownloadQueue::remove(const QStringList& keys)
{
    if (keys.contains(m_active)) stopActive();
    for (int i = m_jobs.size() - 1; i >= 0; --i) {
        auto& job = m_jobs[i];
        if (!keys.contains(job.key())) continue;
        const auto file = localFile(job.key());
        if (file.isEmpty() || QFile::moveToTrash(file)) m_jobs.removeAt(i);
        else job.error = tr("文件正在使用，请稍后移除");
    }
    save();
    emit changed();
    schedule();
}

void DownloadQueue::enqueue(const models::VideoItem& video, int line, const QList<int>& indices,
                            bool automatic, int current, int duration)
{
    if (video.getId().isEmpty()) return;
    const auto urls = video.getEpisodeUrls();
    for (const int index : indices) {
        if (urls.value(index).isEmpty()) continue;
        OfflineEpisode job{video.getSourceName(), video.getId(), video.getTitle(),
                           index, int(urls.size()), line};
        if (auto* existing = find(job.key())) {
            if (!automatic) existing->automatic = false;
            continue;
        }
        job.automatic = automatic;
        job.input = QUrl(urls.at(index));
        job.duration = index == current ? duration : 0;
        m_jobs.append(job);
    }
    save();
    emit changed();
    schedule();
}
