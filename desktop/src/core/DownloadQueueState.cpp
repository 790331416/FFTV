#include "DownloadQueue.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QUdpSocket>
#ifdef Q_OS_WIN
#include <winsock2.h>
#include <iphlpapi.h>
#endif

void DownloadQueue::setJobsPaused(const QStringList& keys, bool paused)
{
    if (paused && keys.contains(m_active)) stopActive();
    for (auto& job : m_jobs) {
        if (keys.contains(job.key()) && localFile(job.key()).isEmpty()) job.paused = paused;
    }
    save();
    emit changed();
    schedule();
}

void DownloadQueue::setWifiOnly(bool enabled)
{
    m_wifiOnly = enabled;
    m_settings.setValue("Offline/wifiOnly", enabled);
    refreshNetwork();
}

void DownloadQueue::refreshNetwork()
{
    bool waiting = m_wifiOnly;
#ifdef Q_OS_WIN
    // 查询 Windows 选中的出站接口，不发送探测流量。仅开启无线网卡不代表走 Wi-Fi。
    DWORD index = 0;
    if (m_wifiOnly && GetBestInterface(htonl(0x01010101), &index) == NO_ERROR) {
        const auto route = QNetworkInterface::interfaceFromIndex(index);
        waiting = route.type() != QNetworkInterface::Wifi || !route.flags().testFlag(QNetworkInterface::IsRunning);
    }
#elif defined(Q_OS_MACOS)
    if (m_wifiOnly) {
        // UDP connect 只查询默认路由，不发送数据。
        QUdpSocket socket;
        socket.connectToHost(QHostAddress("1.1.1.1"), 53);
        const auto local = socket.localAddress();
        for (const auto& net : QNetworkInterface::allInterfaces()) {
            if (net.type() != QNetworkInterface::Wifi) continue;
            for (const auto& addr : net.addressEntries())
                if (addr.ip() == local) waiting = false;
        }
    }
#endif
    if (waiting == m_waitingForWifi) return;
    m_waitingForWifi = waiting;
    if (waiting) stopActive();
    emit changed();
    schedule();
}

int DownloadQueue::windowAnchor(int episode, int position, int duration)
{
    return episode + (duration > 0 && qint64(position) * 2 >= duration ? 1 : 0);
}

void DownloadQueue::updateWindow(const models::VideoItem& video, int line, int anchor, bool enabled)
{
    const int last = qMin(anchor + 100, int(video.getEpisodeUrls().size()) - 1);
    QStringList expired;
    for (const auto& job : std::as_const(m_jobs)) {
        if (job.automatic && job.videoId == video.getId() && job.source == video.getSourceName()
            && (!enabled || job.episode <= anchor || job.episode > last)
            && localFile(job.key()).isEmpty()) expired.append(job.key());
    }
    if (!expired.isEmpty()) {
        if (expired.contains(m_active)) stopActive();
        // 自动窗口只收回待下载任务，文件删除只允许由用户主动发起。
        m_jobs.removeIf([&](const OfflineEpisode& job) { return expired.contains(job.key()); });
    }
    QList<int> next;
    if (enabled) for (int i = anchor + 1; i <= last; ++i) next.append(i);
    enqueue(video, line, next, true);
}

void DownloadQueue::save()
{
    QJsonArray rows;
    for (const auto& job : std::as_const(m_jobs)) {
        rows.append(QJsonObject{{"source", job.source}, {"id", job.videoId}, {"title", job.title},
            {"episode", job.episode}, {"total", job.total}, {"line", job.line},
            {"automatic", job.automatic}, {"paused", job.paused}, {"error", job.error},
            {"complete", !localFile(job.key()).isEmpty()}});
    }
    m_settings.setValue("Offline/paused", m_paused);
    // 不落盘带临时签名的 URL，重启和失败重试时重新查同源详情。
    m_settings.setValue("Offline/jobs", QJsonDocument(rows).toJson(QJsonDocument::Compact));
    m_settings.sync();
}

void DownloadQueue::restore()
{
    m_paused = m_settings.value("Offline/paused", false).toBool();
    m_wifiOnly = m_settings.value("Offline/wifiOnly", false).toBool();
    const auto rows = QJsonDocument::fromJson(m_settings.value("Offline/jobs").toByteArray()).array();
    for (const auto& row : rows) {
        const auto obj = row.toObject();
        OfflineEpisode job{obj.value("source").toString(), obj.value("id").toString(),
            obj.value("title").toString(), obj.value("episode").toInt(-1),
            obj.value("total").toInt(), obj.value("line").toInt()};
        if (job.source.isEmpty() || job.videoId.isEmpty() || job.episode < 0
            || job.episode >= job.total || job.total > 100000 || job.line < 0) continue;
        job.automatic = obj.value("automatic").toBool();
        job.paused = obj.value("paused").toBool();
        job.error = obj.value("error").toString();
        if (obj.value("complete").toBool() && localFile(job.key()).isEmpty())
            job.error = tr("本地文件已丢失");
        m_jobs.append(job);
    }
}
