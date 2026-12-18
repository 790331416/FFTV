#include "DoubanManager.h"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSettings>
#include <QTimer>
#include <QDebug>

DoubanManager::DoubanManager(QObject *parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
    , m_timeoutTimer(new QTimer(this))
{
    setupDefaultTags();
    loadUserTags();
    
    // 连接网络管理器信号
    connect(m_networkManager, &QNetworkAccessManager::finished,
            this, &DoubanManager::onRecommendationsReplyFinished);
    
    // 设置超时定时器
    m_timeoutTimer->setSingleShot(true);
    m_timeoutTimer->setInterval(10000); // 10秒超时
    connect(m_timeoutTimer, &QTimer::timeout, this, &DoubanManager::onTimeout);
    
    qDebug() << "DoubanManager initialized";
}

DoubanManager::~DoubanManager()
{
    if (m_currentReply) {
        m_currentReply->abort();
        m_currentReply->deleteLater();
    }
}

void DoubanManager::setupDefaultTags()
{
    // 默认电影标签
    m_defaultMovieTags = QStringList() 
        << "热门" << "最新" << "经典" << "豆瓣高分" << "冷门佳片" 
        << "华语" << "欧美" << "韩国" << "日本" << "动作" 
        << "喜剧" << "爱情" << "科幻" << "悬疑" << "恐怖" << "治愈";
    
    // 默认电视剧标签
    m_defaultTvTags = QStringList() 
        << "热门" << "美剧" << "英剧" << "韩剧" << "日剧" 
        << "国产剧" << "港剧" << "日本动画" << "综艺" << "纪录片";
}

void DoubanManager::loadUserTags()
{
    QSettings settings;
    
    // 加载用户自定义的电影标签
    QStringList savedMovieTags = settings.value("douban/userMovieTags").toStringList();
    if (!savedMovieTags.isEmpty()) {
        m_movieTags = savedMovieTags;
    } else {
        m_movieTags = m_defaultMovieTags;
    }
    
    // 加载用户自定义的电视剧标签
    QStringList savedTvTags = settings.value("douban/userTvTags").toStringList();
    if (!savedTvTags.isEmpty()) {
        m_tvTags = savedTvTags;
    } else {
        m_tvTags = m_defaultTvTags;
    }
    
    qDebug() << "Loaded user tags - Movie:" << m_movieTags.size() 
             << "TV:" << m_tvTags.size();
}

void DoubanManager::saveUserTags()
{
    QSettings settings;
    settings.setValue("douban/userMovieTags", m_movieTags);
    settings.setValue("douban/userTvTags", m_tvTags);
    settings.sync();
    
    qDebug() << "Saved user tags - Movie:" << m_movieTags.size() 
             << "TV:" << m_tvTags.size();
}

void DoubanManager::fetchRecommendations(const QString& tag, int limit, int start)
{
    if (!m_enabled) {
        qDebug() << "Douban is disabled";
        return;
    }
    
    // 如果有正在进行的请求，先断开信号再取消（防止abort触发错误回调返回假数据）
    if (m_currentReply) {
        m_currentReply->disconnect();
        m_currentReply->abort();
        m_currentReply->deleteLater();
        m_currentReply = nullptr;
    }
    
    m_currentTag = tag;
    m_pageStart = start;
    
    // 构建豆瓣API URL
    QString type = m_isMovieMode ? "movie" : "tv";
    QString doubanUrl = QString("https://movie.douban.com/j/search_subjects?"
                                "type=%1&tag=%2&sort=recommend&page_limit=%3&page_start=%4")
                        .arg(type)
                        .arg(QString::fromUtf8(QUrl::toPercentEncoding(tag)))
                        .arg(limit)
                        .arg(start);
    
    qDebug() << "Fetching douban recommendations:" << doubanUrl;
    qDebug() << "Tag:" << tag << "Limit:" << limit << "Start:" << start;
    
    // 方案1：先尝试直接访问豆瓣API（部分API允许跨域）
    QUrl url(doubanUrl);
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    request.setRawHeader("Referer", "https://movie.douban.com/");
    request.setRawHeader("Accept", "application/json, text/plain, */*");
    
    qDebug() << "尝试直接访问豆瓣API...";
    emit loadingStarted();
    
    m_currentReply = m_networkManager->get(request);
    m_timeoutTimer->start(30000); // 增加到30秒超时
}

void DoubanManager::fetchMovieTags()
{
    QUrl url("https://movie.douban.com/j/search_tags?type=movie");
    QNetworkRequest request = createRequest(url);
    
    qDebug() << "Fetching movie tags:" << url.toString();
    
    QNetworkReply* reply = m_networkManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QStringList tags = parseTags(data);
            if (!tags.isEmpty()) {
                m_movieTags = tags;
                emit movieTagsReady(tags);
            }
        }
        reply->deleteLater();
    });
}

void DoubanManager::fetchTvTags()
{
    QUrl url("https://movie.douban.com/j/search_tags?type=tv");
    QNetworkRequest request = createRequest(url);
    
    qDebug() << "Fetching TV tags:" << url.toString();
    
    QNetworkReply* reply = m_networkManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QStringList tags = parseTags(data);
            if (!tags.isEmpty()) {
                m_tvTags = tags;
                emit tvTagsReady(tags);
            }
        }
        reply->deleteLater();
    });
}

void DoubanManager::addCustomTag(const QString& tag, bool isMovie)
{
    if (tag.trimmed().isEmpty()) return;
    
    QStringList& tags = isMovie ? m_movieTags : m_tvTags;
    
    // 检查是否已存在
    if (tags.contains(tag, Qt::CaseInsensitive)) {
        emit errorOccurred("标签已存在");
        return;
    }
    
    tags.append(tag);
    saveUserTags();
    
    if (isMovie) {
        emit movieTagsReady(m_movieTags);
    } else {
        emit tvTagsReady(m_tvTags);
    }
    
    qDebug() << "Added custom tag:" << tag << "to" << (isMovie ? "movie" : "tv");
}

void DoubanManager::removeCustomTag(const QString& tag, bool isMovie)
{
    // "热门"标签不能删除
    if (tag == "热门") {
        emit errorOccurred("热门标签不能删除");
        return;
    }
    
    QStringList& tags = isMovie ? m_movieTags : m_tvTags;
    tags.removeAll(tag);
    saveUserTags();
    
    // 如果当前选中的是被删除的标签，重置为"热门"
    if (m_currentTag == tag) {
        m_currentTag = "热门";
        m_pageStart = 0;
        fetchRecommendations(m_currentTag, PAGE_SIZE, m_pageStart);
    }
    
    if (isMovie) {
        emit movieTagsReady(m_movieTags);
    } else {
        emit tvTagsReady(m_tvTags);
    }
    
    qDebug() << "Removed tag:" << tag << "from" << (isMovie ? "movie" : "tv");
}

void DoubanManager::resetToDefaultTags(bool isMovie)
{
    if (isMovie) {
        m_movieTags = m_defaultMovieTags;
    } else {
        m_tvTags = m_defaultTvTags;
    }
    
    m_currentTag = "热门";
    m_pageStart = 0;
    saveUserTags();
    
    fetchRecommendations(m_currentTag, PAGE_SIZE, m_pageStart);
    
    if (isMovie) {
        emit movieTagsReady(m_movieTags);
    } else {
        emit tvTagsReady(m_tvTags);
    }
    
    qDebug() << "Reset to default tags for" << (isMovie ? "movie" : "tv");
}

void DoubanManager::onRecommendationsReplyFinished()
{
    m_timeoutTimer->stop();
    
    if (!m_currentReply) return;
    
    emit loadingFinished();
    
    QNetworkReply::NetworkError error = m_currentReply->error();
    
    if (error != QNetworkReply::NoError) {
        QString errorStr = QString("豆瓣API请求失败 [错误码:%1]: %2")
                           .arg(error)
                           .arg(m_currentReply->errorString());
        qDebug() << errorStr;
        qDebug() << "请求URL:" << m_currentReply->url().toString();
        
        // 提供更友好的错误提示
        QString userFriendlyError;
        if (error == QNetworkReply::OperationCanceledError) {
            userFriendlyError = "请求被取消，可能是网络连接问题";
        } else if (error == QNetworkReply::TimeoutError) {
            userFriendlyError = "请求超时，请检查网络连接";
        } else if (error == QNetworkReply::HostNotFoundError) {
            userFriendlyError = "无法连接到豆瓣服务器，请检查网络";
        } else if (error == QNetworkReply::ContentAccessDenied) {
            userFriendlyError = "豆瓣API访问被拒绝";
        } else {
            userFriendlyError = "网络请求失败: " + m_currentReply->errorString();
        }
        
        m_currentReply->deleteLater();
        m_currentReply = nullptr;
        
        // 被取消的请求不返回假数据（用户快速点击换一批时会触发）
        if (error == QNetworkReply::OperationCanceledError) {
            qDebug() << "请求被取消（换一批快速点击），跳过假数据";
            return;
        }
        
        emit errorOccurred(userFriendlyError);
        
        // 真正的网络错误才返回模拟数据
        qDebug() << "返回模拟豆瓣数据用于测试...";
        QList<models::DoubanItem> mockItems = createMockData();
        emit recommendationsReady(mockItems);
        return;
    }
    
    QByteArray data = m_currentReply->readAll();
    QList<models::DoubanItem> items = parseRecommendations(data);
    
    qDebug() << "Parsed" << items.size() << "douban items";
    
    if (items.isEmpty()) {
        qDebug() << "警告：解析结果为空，返回模拟数据";
        items = createMockData();
    }
    
    emit recommendationsReady(items);
    
    m_currentReply->deleteLater();
    m_currentReply = nullptr;
}

void DoubanManager::onTagsReplyFinished()
{
    // 这个方法用于处理标签请求的回复
    // 具体实现在fetchMovieTags和fetchTvTags的lambda中
}

void DoubanManager::onTimeout()
{
    if (m_currentReply) {
        m_currentReply->abort();
        m_currentReply->deleteLater();
        m_currentReply = nullptr;
    }
    
    emit loadingFinished();
    emit errorOccurred("豆瓣API请求超时");
    qDebug() << "Douban API request timeout";
}

QList<models::DoubanItem> DoubanManager::parseRecommendations(const QByteArray& data)
{
    QList<models::DoubanItem> items;
    
    qDebug() << "Parsing douban data, size:" << data.size();
    qDebug() << "Raw data preview:" << data.left(200);
    
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << "JSON parse error:" << parseError.errorString();
        return items;
    }
    
    if (!doc.isObject()) {
        qDebug() << "Invalid JSON format: not an object";
        return items;
    }
    
    QJsonObject obj = doc.object();
    
    // 检查是否是 allorigins.win 的响应格式
    if (obj.contains("contents")) {
        qDebug() << "Detected allorigins.win proxy response";
        QString contents = obj["contents"].toString();
        
        // 重新解析内部的JSON
        QJsonDocument innerDoc = QJsonDocument::fromJson(contents.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            qDebug() << "Inner JSON parse error:" << parseError.errorString();
            return items;
        }
        
        if (!innerDoc.isObject()) {
            qDebug() << "Invalid inner JSON format";
            return items;
        }
        
        obj = innerDoc.object();
    }
    
    QJsonArray subjects = obj["subjects"].toArray();
    qDebug() << "Found" << subjects.size() << "subjects in response";
    
    for (const QJsonValue& value : subjects) {
        if (!value.isObject()) continue;
        
        QJsonObject subject = value.toObject();
        models::DoubanItem item;
        
        item.setId(subject["id"].toString());
        item.setTitle(subject["title"].toString());
        
        // 豆瓣API返回的rate是字符串，需要先toString()再转为double
        QString rateStr = subject["rate"].toString();
        double rating = 0.0;
        if (!rateStr.isEmpty()) {
            bool ok = false;
            rating = rateStr.toDouble(&ok);
            if (!ok) {
                qDebug() << "Failed to parse rating:" << rateStr;
                rating = 0.0;
            }
        }
        item.setRating(rating);
        
        item.setCoverUrl(QUrl(subject["cover"].toString()));
        item.setUrl(subject["url"].toString());
        item.setType(m_isMovieMode ? "movie" : "tv");
        
        if (!item.getTitle().isEmpty()) {
            items.append(item);
            qDebug() << "  - Added:" << item.getTitle() << "Rating:" << item.getRating();
        }
    }
    
    qDebug() << "Total parsed items:" << items.size();
    return items;
}

QStringList DoubanManager::parseTags(const QByteArray& data)
{
    QStringList tags;
    
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << "Tags JSON parse error:" << parseError.errorString();
        return tags;
    }
    
    if (!doc.isObject()) {
        qDebug() << "Invalid tags JSON format: not an object";
        return tags;
    }
    
    QJsonObject obj = doc.object();
    QJsonArray tagsArray = obj["tags"].toArray();
    
    for (const QJsonValue& value : tagsArray) {
        QString tag = value.toString().trimmed();
        if (!tag.isEmpty()) {
            tags.append(tag);
        }
    }
    
    return tags;
}

QNetworkRequest DoubanManager::createRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    request.setRawHeader("Referer", "https://movie.douban.com/");
    request.setRawHeader("Accept", "application/json, text/plain, */*");
    return request;
}

QList<models::DoubanItem> DoubanManager::createMockData()
{
    QList<models::DoubanItem> items;
    
    // 创建模拟豆瓣推荐数据
    QStringList titles = {
        "肉蒲团",
        "流浪地球2",
        "霸王别姬",
        "罗马假日",
        "恐怖游轮",
        "超脱脱脱脱脱脱脱脱",
        "三大队",
        "肖申克的救赎",
        "阿甘正传",
        "星际穿越",
        "盗梦空间",
        "泰坦尼克号",
        "千与千寻",
        "龙猫",
        "大话西游",
        "周星驰"
    };
    
    for (int i = 0; i < qMin(titles.size(), 16); ++i) {
        models::DoubanItem item;
        item.setId(QString::number(1000 + i));
        item.setTitle(titles[i]);
        item.setRating(7.5 + (i % 3) * 0.5);  // 7.5, 8.0, 8.5
        item.setUrl("https://movie.douban.com/subject/" + QString::number(1000 + i));
        item.setType(m_isMovieMode ? "movie" : "tv");
        // 模拟数据没有封面URL，会显示"豆瓣推荐"文字
        items.append(item);
    }
    
    qDebug() << "Created" << items.size() << "mock douban items";
    return items;
}