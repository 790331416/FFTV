#include "VideoManager.h"
#include <QDebug>
#include <QTimer>
#include <QRegularExpression>

VideoManager::VideoManager(QObject *parent)
    : QObject(parent)
    , m_apiClient(new ApiClient(this))
    , m_configManager(new ConfigManager(this))
{
    qDebug() << "VideoManager initialized";
    
    // 连接API客户端的信号
    connect(m_apiClient, &ApiClient::searchCompleted, this, &VideoManager::onApiSearchCompleted);
    connect(m_apiClient, &ApiClient::searchFailed, this, &VideoManager::onApiSearchFailed);
    connect(m_apiClient, &ApiClient::searchFinished, this, &VideoManager::searchFinished);
}

void VideoManager::fetchPopularVideos()
{
    qDebug() << "Fetching popular videos...";
    QTimer::singleShot(100, this, [this]() {
        loadSampleData();
    });
}

void VideoManager::searchVideos(const QString& keyword)
{
    qDebug() << "Searching videos:" << keyword;
    
    // 简化搜索关键词：去除特殊字符、标点、截取核心部分
    QString simplified = simplifyKeyword(keyword);
    qDebug() << "简化后关键词:" << simplified;
    
    // 读取设置中启用的API源
    QStringList enabledApis = m_configManager->getEnabledApis();
    
    qDebug() << "使用启用的API源:" << enabledApis;
    m_apiClient->searchVideosMultiSource(simplified, enabledApis);
}

QString VideoManager::simplifyKeyword(const QString& keyword)
{
    QString text = keyword.trimmed();
    if (text.isEmpty()) return text;
    
    // 在常见分隔符处截断，只取第一段作为核心关键词
    static const QStringList delimiters = {
        "！", "!", "～", "~", "→", "->", "——", "—",
        "（", "(", "｜", "|", "：", ":", "；", ";",
        "，", "、"
    };
    for (const auto& delim : delimiters) {
        int pos = text.indexOf(delim);
        if (pos > 0) {
            text = text.left(pos).trimmed();
            break;
        }
    }
    
    // 去除残留的特殊字符
    text.remove(QRegularExpression("[※★☆♪♫\\*\\#\\@\\^]"));
    
    // 如果还是太长（>15个字符），截取前15个
    if (text.length() > 15) {
        text = text.left(15).trimmed();
    }
    
    return text.isEmpty() ? keyword.left(10) : text;
}

void VideoManager::searchVideosWithSources(const QString& keyword, const QStringList& enabledSources)
{
    qDebug() << "Searching videos with specific sources:" << keyword;
    m_apiClient->searchVideosMultiSource(keyword, enabledSources);
}

void VideoManager::loadSampleData()
{
    QList<models::VideoItem> sampleVideos;
    
    // 创建一些示例视频数据
    models::VideoItem video1;
    video1.setId("1");
    video1.setTitle("超时空辉夜姬!");
    video1.setRating(8.4);
    video1.setCoverImageUrl("");
    sampleVideos.append(video1);
    
    models::VideoItem video2;
    video2.setId("2");
    video2.setTitle("风林火山");
    video2.setRating(6.4);
    video2.setCoverImageUrl("");
    sampleVideos.append(video2);
    
    models::VideoItem video3;
    video3.setId("3");
    video3.setTitle("克里斯蒂");
    video3.setRating(6.6);
    video3.setCoverImageUrl("");
    sampleVideos.append(video3);
    
    emit popularVideosReady(sampleVideos);
}

void VideoManager::loadSampleSearchResults()
{
    // 这个方法现在不再使用，保留作为备用
    qDebug() << "loadSampleSearchResults() 不再使用，现在使用真实API";
}

void VideoManager::cancelSearch()
{
    qDebug() << "VideoManager::cancelSearch()";
    m_apiClient->cancelSearch();
}

void VideoManager::onApiSearchCompleted(const QList<models::VideoItem>& results)
{
    qDebug() << "API搜索完成，获得" << results.size() << "个结果";
    if (!m_configManager->isContentFilterEnabled()) {
        emit searchResultsReady(results);
        return;
    }
    
    // 黄色内容过滤（敏感分类关键词）
    static const QStringList bannedKeywords = {
        "伦理片", "福利", "里番动漫", "门事件", "萝莉少女",
        "制服诱惑", "国产传媒", "cosplay", "黑丝诱惑",
        "无码", "日本无码", "有码", "日本有码", "SWAG",
        "网红主播", "色情片", "同性片", "福利视频", "福利片",
        "伦理", "成人", "AV", "18禁", "三级片"
    };
    
    QList<models::VideoItem> filtered;
    int blockedCount = 0;
    for (const auto& item : results) {
        QString typeName = item.getTypeName();
        bool blocked = false;
        for (const QString& keyword : bannedKeywords) {
            if (typeName.contains(keyword, Qt::CaseInsensitive)) {
                blocked = true;
                break;
            }
        }
        if (!blocked) {
            filtered.append(item);
        } else {
            blockedCount++;
        }
    }
    
    if (blockedCount > 0) {
        qDebug() << "[FILTER] 过滤了" << blockedCount << "个敏感内容，剩余" << filtered.size() << "个结果";
    }
    
    emit searchResultsReady(filtered);
}

void VideoManager::onApiSearchFailed(const QString& error)
{
    qDebug() << "API搜索失败:" << error;
    emit errorOccurred(error);
}
