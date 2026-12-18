#include "HistoryItem.h"
#include <QUuid>
#include <QTime>

HistoryItem::HistoryItem(const QString& title, const QString& episode,
                         int totalEpisodes, qint64 currentPosition,
                         qint64 duration, const QString& source,
                         const QString& imageUrl, int episodeIndex)
    : m_title(title)
    , m_episode(episode)
    , m_totalEpisodes(totalEpisodes)
    , m_currentPosition(currentPosition)
    , m_duration(duration)
    , m_source(source)
    , m_imageUrl(imageUrl)
    , m_episodeIndex(episodeIndex)
    , m_watchTime(QDateTime::currentDateTime())
{
    m_id = QUuid::createUuid().toString();
    m_completed = (currentPosition >= duration * 0.95); // 播放95%以上算完成
}

void HistoryItem::setCurrentPosition(qint64 position)
{
    m_currentPosition = position;
    m_completed = (position >= m_duration * 0.95);
    updateWatchTime();
}

void HistoryItem::setCompleted(bool completed)
{
    m_completed = completed;
    if (completed && m_currentPosition < m_duration * 0.95) {
        m_currentPosition = m_duration;
    }
}

void HistoryItem::updateWatchTime()
{
    m_watchTime = QDateTime::currentDateTime();
}

QString HistoryItem::getFormattedTime() const
{
    auto formatMs = [](qint64 ms) -> QString {
        int totalSec = static_cast<int>(ms / 1000);
        int h = totalSec / 3600;
        int m = (totalSec % 3600) / 60;
        int s = totalSec % 60;
        if (h > 0) {
            return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
        }
        return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    };
    
    return QString("%1 / %2").arg(formatMs(m_currentPosition)).arg(formatMs(m_duration));
}

QString HistoryItem::getTimeAgo() const
{
    QDateTime now = QDateTime::currentDateTime();
    qint64 secsAgo = m_watchTime.secsTo(now);
    
    if (secsAgo < 60) {
        return QString("%1秒前").arg(secsAgo);
    } else if (secsAgo < 3600) {
        return QString("%1分钟前").arg(secsAgo / 60);
    } else if (secsAgo < 86400) {
        return QString("%1小时前").arg(secsAgo / 3600);
    } else {
        return QString("%1天前").arg(secsAgo / 86400);
    }
}

double HistoryItem::getProgressPercentage() const
{
    if (m_duration <= 0) return 0.0;
    return static_cast<double>(m_currentPosition) / static_cast<double>(m_duration) * 100.0;
}