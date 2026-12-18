#ifndef HISTORYITEM_H
#define HISTORYITEM_H

#include <QString>
#include <QDateTime>

/**
 * @brief 观看历史记录项
 */
class HistoryItem
{
public:
    HistoryItem() = default;
    HistoryItem(const QString& title, const QString& episode, 
                int totalEpisodes, qint64 currentPosition, 
                qint64 duration, const QString& source,
                const QString& imageUrl = QString(),
                int episodeIndex = 0);

    // Getters
    QString getId() const { return m_id; }
    QString getTitle() const { return m_title; }
    QString getEpisode() const { return m_episode; }
    int getTotalEpisodes() const { return m_totalEpisodes; }
    qint64 getCurrentPosition() const { return m_currentPosition; }
    qint64 getDuration() const { return m_duration; }
    QString getSource() const { return m_source; }
    QString getVideoId() const { return m_videoId; }
    QString getImageUrl() const { return m_imageUrl; }
    int getEpisodeIndex() const { return m_episodeIndex; }
    QDateTime getWatchTime() const { return m_watchTime; }
    bool isCompleted() const { return m_completed; }

    // Setters
    void setCurrentPosition(qint64 position);
    void setEpisode(const QString& episode) { m_episode = episode; }
    void setTotalEpisodes(int total) { m_totalEpisodes = total; }
    void setDuration(qint64 duration) { m_duration = duration; }
    void setSource(const QString& source) { m_source = source; }
    void setVideoId(const QString& id) { m_videoId = id; }
    void setImageUrl(const QString& url) { m_imageUrl = url; }
    void setEpisodeIndex(int idx) { m_episodeIndex = idx; }
    void setCompleted(bool completed);
    void setWatchTime(const QDateTime& time) { m_watchTime = time; }
    void updateWatchTime();

    // Helper methods
    QString getFormattedTime() const;
    QString getTimeAgo() const;
    double getProgressPercentage() const;

private:
    QString m_id;              // 唯一标识符
    QString m_title;           // 视频标题
    QString m_episode;         // 集数信息
    int m_totalEpisodes = 1;   // 总集数
    qint64 m_currentPosition = 0; // 当前播放位置(毫秒)
    qint64 m_duration = 0;     // 总时长(毫秒)
    QString m_source;          // 播放源
    QString m_videoId;
    QString m_imageUrl;        // 封面图URL
    int m_episodeIndex = 0;    // 当前集数索引
    QDateTime m_watchTime;     // 观看时间
    bool m_completed = false;  // 是否已完成
};

#endif // HISTORYITEM_H
