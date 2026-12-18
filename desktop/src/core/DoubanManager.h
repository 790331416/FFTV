#ifndef DOUBAN_MANAGER_H
#define DOUBAN_MANAGER_H

#include <QObject>
#include <QList>
#include <QStringList>
#include <QNetworkAccessManager>
#include <QTimer>
#include "../models/DoubanItem.h"

class DoubanManager : public QObject
{
    Q_OBJECT

public:
    explicit DoubanManager(QObject *parent = nullptr);
    ~DoubanManager();
    
    // 豆瓣推荐核心功能
    void fetchRecommendations(const QString& tag = "热门", int limit = 16, int start = 0);
    void fetchMovieTags();
    void fetchTvTags();
    
    // 标签管理
    QStringList getMovieTags() const { return m_movieTags; }
    QStringList getTvTags() const { return m_tvTags; }
    void addCustomTag(const QString& tag, bool isMovie = true);
    void removeCustomTag(const QString& tag, bool isMovie = true);
    void resetToDefaultTags(bool isMovie = true);
    
    // 状态控制
    void setEnabled(bool enabled) { m_enabled = enabled; }
    bool isEnabled() const { return m_enabled; }
    void setMovieMode(bool isMovie) { m_isMovieMode = isMovie; }
    bool isMovieMode() const { return m_isMovieMode; }
    
    // 当前状态
    QString getCurrentTag() const { return m_currentTag; }
    void setCurrentTag(const QString& tag) { m_currentTag = tag; }
    
signals:
    void recommendationsReady(const QList<models::DoubanItem>& items);
    void movieTagsReady(const QStringList& tags);
    void tvTagsReady(const QStringList& tags);
    void errorOccurred(const QString& error);
    void loadingStarted();
    void loadingFinished();

private slots:
    void onRecommendationsReplyFinished();
    void onTagsReplyFinished();
    void onTimeout();

private:
    void setupDefaultTags();
    void loadUserTags();
    void saveUserTags();
    QList<models::DoubanItem> parseRecommendations(const QByteArray& data);
    QStringList parseTags(const QByteArray& data);
    QNetworkRequest createRequest(const QUrl& url);
    QList<models::DoubanItem> createMockData();  // 添加模拟数据方法
    
public:
    QNetworkAccessManager* networkManager() const { return m_networkManager; }
    
private:
    QNetworkAccessManager* m_networkManager;
    QTimer* m_timeoutTimer;
    
    // 标签系统
    QStringList m_defaultMovieTags;
    QStringList m_defaultTvTags;
    QStringList m_movieTags;
    QStringList m_tvTags;
    
    // 当前状态
    bool m_enabled = true;
    bool m_isMovieMode = true;  // true为电影，false为电视剧
    QString m_currentTag = "热门";
    int m_pageStart = 0;
    static const int PAGE_SIZE = 16;
    
    // 请求相关
    QNetworkReply* m_currentReply = nullptr;
};

#endif // DOUBAN_MANAGER_H