#include "HistoryManager.h"
#include <QStandardPaths>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <algorithm>

HistoryManager::HistoryManager(QObject *parent)
    : QObject(parent)
{
    // 初始化设置存储
    QString configPath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(configPath);
    QString storagePath = getStoragePath();
    qDebug() << "[HistoryManager] 创建实例, 存储路径:" << storagePath << "parent:" << (parent ? parent->metaObject()->className() : "null");
    m_settings = new QSettings(storagePath, QSettings::IniFormat, this);
    
    loadHistory();
    qDebug() << "[HistoryManager] 初始加载完成, 历史数量:" << m_historyList.size();
}

HistoryManager::~HistoryManager()
{
    // 不在析构函数中保存 - 所有修改操作已实时保存
    // 避免空实例覆盖有效数据
}

void HistoryManager::addHistory(const QString& title, const QString& episode,
                               int totalEpisodes, qint64 currentPosition,
                               qint64 duration, const QString& source,
                               const QString& imageUrl, int episodeIndex, const QString& videoId)
{
    qDebug() << "[HistoryManager] addHistory:" << title << episode << "source:" << source << "epIdx:" << episodeIndex;
    HistoryItem newItem(title, episode, totalEpisodes, currentPosition, duration, source, imageUrl, episodeIndex);
    newItem.setVideoId(videoId);
    
    auto it = std::find_if(m_historyList.begin(), m_historyList.end(),
                          [&](const HistoryItem& item) {
                              if (item.getSource() != source) return false;
                              if (!videoId.isEmpty() && !item.getVideoId().isEmpty())
                                  return item.getVideoId() == videoId;
                              return item.getTitle() == title;
                          });
    
    if (it != m_historyList.end()) {
        // 更新现有记录的所有字段
        qDebug() << "[HistoryManager] 更新已有记录:" << title;
        it->setEpisode(episode);
        it->setTotalEpisodes(totalEpisodes);
        if (duration > 0) {
            it->setDuration(duration);
        }
        it->setCurrentPosition(currentPosition);
        if (!videoId.isEmpty()) it->setVideoId(videoId);
        if (!imageUrl.isEmpty()) {
            it->setImageUrl(imageUrl);
        }
        it->setEpisodeIndex(episodeIndex);
        it->updateWatchTime();
        // 移到列表最前面
        HistoryItem updated = *it;
        m_historyList.erase(it);
        m_historyList.prepend(updated);
    } else {
        // 添加新记录
        qDebug() << "[HistoryManager] 添加新记录:" << title;
        m_historyList.prepend(newItem);
        
        // 保持最大记录数限制
        if (m_historyList.size() > MAX_HISTORY_COUNT) {
            m_historyList.removeLast();
        }
    }
    
    saveHistory();
    qDebug() << "[HistoryManager] 保存后历史数量:" << m_historyList.size();
    emit historyAdded(newItem);
}

void HistoryManager::updateHistory(const QString& id, qint64 currentPosition)
{
    HistoryItem* item = findHistory(id);
    if (item) {
        item->setCurrentPosition(currentPosition);
        saveHistory();
        emit historyUpdated(id);
    }
}

void HistoryManager::removeHistory(const QString& id)
{
    auto it = std::find_if(m_historyList.begin(), m_historyList.end(),
                          [&id](const HistoryItem& item) {
                              return item.getId() == id;
                          });
    
    if (it != m_historyList.end()) {
        m_historyList.erase(it);
        saveHistory();
        emit historyRemoved(id);
    }
}

void HistoryManager::clearHistory()
{
    m_historyList.clear();
    saveHistory();
    emit historyCleared();
}

QList<HistoryItem> HistoryManager::getAllHistory() const
{
    return m_historyList;
}

QList<HistoryItem> HistoryManager::getRecentHistory(int count) const
{
    QList<HistoryItem> recent;
    int actualCount = qMin(count, m_historyList.size());
    
    for (int i = 0; i < actualCount; ++i) {
        recent.append(m_historyList[i]);
    }
    
    return recent;
}

HistoryItem* HistoryManager::findHistory(const QString& id)
{
    auto it = std::find_if(m_historyList.begin(), m_historyList.end(),
                          [&id](const HistoryItem& item) {
                              return item.getId() == id;
                          });
    
    return (it != m_historyList.end()) ? &(*it) : nullptr;
}

int HistoryManager::getHistoryCount() const
{
    return m_historyList.size();
}

bool HistoryManager::isEmpty() const
{
    return m_historyList.isEmpty();
}

void HistoryManager::loadHistory()
{
    m_historyList.clear();
    m_settings->sync(); // 确保读取最新文件数据
    qDebug() << "[HistoryManager] loadHistory, 文件:" << m_settings->fileName();
    m_settings->beginGroup("History");
    
    int size = m_settings->beginReadArray("Items");
    for (int i = 0; i < size; ++i) {
        m_settings->setArrayIndex(i);
        
        QString title = m_settings->value("title").toString();
        QString episode = m_settings->value("episode").toString();
        int totalEpisodes = m_settings->value("totalEpisodes", 1).toInt();
        qint64 currentPosition = m_settings->value("currentPosition", 0).toLongLong();
        qint64 duration = m_settings->value("duration", 0).toLongLong();
        QString source = m_settings->value("source").toString();
        
        QString imageUrl = m_settings->value("imageUrl").toString();
        
        int episodeIndex = m_settings->value("episodeIndex", 0).toInt();
        
        QDateTime watchTime = m_settings->value("watchTime").toDateTime();
        
        if (!title.isEmpty()) {
            HistoryItem item(title, episode, totalEpisodes, currentPosition, duration, source, imageUrl, episodeIndex);
            item.setVideoId(m_settings->value("videoId").toString());
            if (watchTime.isValid()) {
                item.setWatchTime(watchTime);
            }
            m_historyList.append(item);
        }
    }
    m_settings->endArray();
    m_settings->endGroup();
    qDebug() << "[HistoryManager] loadHistory完成, 加载了" << m_historyList.size() << "条记录";
}

void HistoryManager::saveHistory()
{
    qDebug() << "[HistoryManager] saveHistory, 保存" << m_historyList.size() << "条到" << m_settings->fileName();
    m_settings->beginGroup("History");
    m_settings->beginWriteArray("Items");
    
    for (int i = 0; i < m_historyList.size(); ++i) {
        m_settings->setArrayIndex(i);
        const HistoryItem& item = m_historyList[i];
        m_settings->setValue("title", item.getTitle());
        m_settings->setValue("episode", item.getEpisode());
        m_settings->setValue("totalEpisodes", item.getTotalEpisodes());
        m_settings->setValue("currentPosition", item.getCurrentPosition());
        m_settings->setValue("duration", item.getDuration());
        m_settings->setValue("source", item.getSource());
        m_settings->setValue("videoId", item.getVideoId());
        m_settings->setValue("imageUrl", item.getImageUrl());
        m_settings->setValue("episodeIndex", item.getEpisodeIndex());
        m_settings->setValue("watchTime", item.getWatchTime());
    }
    
    m_settings->endArray();
    m_settings->endGroup();
    m_settings->sync();
}

QString HistoryManager::getStoragePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/history.ini";
}
