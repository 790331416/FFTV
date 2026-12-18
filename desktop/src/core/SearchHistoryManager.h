#ifndef SEARCHHISTORYMANAGER_H
#define SEARCHHISTORYMANAGER_H

#include <QObject>
#include <QStringList>
#include <QDateTime>
#include <QSettings>

class SearchHistoryManager : public QObject
{
    Q_OBJECT
    
public:
    struct SearchHistoryItem {
        QString text;
        QDateTime timestamp;
        
        SearchHistoryItem() = default;
        SearchHistoryItem(const QString& t, const QDateTime& ts) 
            : text(t), timestamp(ts) {}
    };
    
    explicit SearchHistoryManager(QObject *parent = nullptr);
    ~SearchHistoryManager();
    
    // 添加搜索历史
    void addSearch(const QString& query);
    
    // 获取搜索历史列表
    QList<SearchHistoryItem> getHistory() const;
    
    // 删除单条历史记录
    void removeSingleHistory(const QString& query);
    
    // 清空所有历史记录
    void clearHistory();
    
    // 设置最大历史记录数量
    void setMaxHistorySize(int size);
    
    // 获取最大历史记录数量
    int getMaxHistorySize() const { return m_maxHistorySize; }
    
signals:
    void historyChanged();
    
private:
    void loadHistory();
    void saveHistory();
    void cleanExpiredHistory();
    
    QList<SearchHistoryItem> m_history;
    QSettings* m_settings;
    int m_maxHistorySize;
    static const int DEFAULT_MAX_SIZE = 10;
    static const qint64 EXPIRY_DAYS = 60; // 60天过期
};

#endif // SEARCHHISTORYMANAGER_H
