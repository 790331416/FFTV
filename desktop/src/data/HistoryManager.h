#ifndef DATA_HISTORYMANAGER_H
#define DATA_HISTORYMANAGER_H

#include "HistoryItem.h"
#include <QObject>
#include <QList>
#include <QSettings>

/**
 * @brief 历史记录管理器
 * 负责管理观看历史的增删改查和持久化
 */
class HistoryManager : public QObject
{
    Q_OBJECT

public:
    explicit HistoryManager(QObject *parent = nullptr);
    ~HistoryManager();

    // 历史记录操作
    void addHistory(const QString& title, const QString& episode,
                   int totalEpisodes, qint64 currentPosition,
                   qint64 duration, const QString& source,
                   const QString& imageUrl = QString(),
                   int episodeIndex = 0,
                   const QString& videoId = QString());
    
    void updateHistory(const QString& id, qint64 currentPosition);
    void removeHistory(const QString& id);
    void clearHistory();
    
    // 获取历史记录
    QList<HistoryItem> getAllHistory() const;
    QList<HistoryItem> getRecentHistory(int count = 10) const;
    HistoryItem* findHistory(const QString& id);
    
    // 统计信息
    int getHistoryCount() const;
    bool isEmpty() const;

signals:
    void historyAdded(const HistoryItem& item);
    void historyUpdated(const QString& id);
    void historyRemoved(const QString& id);
    void historyCleared();

public:
    void loadHistory();
private:
    void saveHistory();
    QString getStoragePath() const;

private:
    QList<HistoryItem> m_historyList;
    QSettings* m_settings;
    static const int MAX_HISTORY_COUNT = 100; // 最大历史记录数
};

#endif // DATA_HISTORYMANAGER_H
