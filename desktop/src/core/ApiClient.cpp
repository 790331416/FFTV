#include "ApiClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QSet>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <utility>

namespace {
const QString movieHeaven = QStringLiteral("电影天堂资源");

const QMap<QString, QString>& retiredSources()
{
    static const QMap<QString, QString> urls{
        {"豆瓣资源", "https://dbzy.tv/api.php/provide/vod"},
        {"卧龙资源", "https://collect.wolongzyw.com/api.php/provide/vod"},
        {"黑木耳", "https://json.heimuer.xyz/api.php/provide/vod"},
        {"iqiyi资源", "https://cj.ikuapi.com/api.php/provide/vod"},
        {"天涯资源", "https://tyyszy.com/api.php/provide/vod"},
        {"小猫咪资源", "https://cj.xmflv.com/api.php/provide/vod"}
    };
    return urls;
}

QString canonicalSource(const QString& source)
{
    const QString name = source.trimmed();
    return name == "电影天堂" && !ApiClient::sourceUrlMap().contains(name) ? movieHeaven : name;
}

QStringList collectionEndpoints(const QString& source, bool includeLegacy)
{
    const auto active = ApiClient::sourceUrlMap().value(source);
    if (source == movieHeaven) {
        return {active,
            "https://dyttzy2.tv/api.php/provide/vod",
            "https://dyttzy3.tv/api.php/provide/vod",
            "https://dyttzy4.tv/api.php/provide/vod",
            "https://dyttzy5.tv/api.php/provide/vod"};
    }
    if (!active.isEmpty()) return {active};
    const auto legacy = retiredSources().value(source);
    return includeLegacy && !legacy.isEmpty() ? QStringList{legacy} : QStringList{};
}

constexpr bool transientCollectionFailure(int status, QNetworkReply::NetworkError error)
{
    if (status >= 400) return status == 500 || status == 502 || status == 504;
    return error == QNetworkReply::HostNotFoundError
        || error == QNetworkReply::ConnectionRefusedError
        || error == QNetworkReply::RemoteHostClosedError
        || error == QNetworkReply::TemporaryNetworkFailureError
        || error == QNetworkReply::TimeoutError
        || error == QNetworkReply::OperationCanceledError;
}
static_assert(transientCollectionFailure(504, QNetworkReply::UnknownServerError));
static_assert(!transientCollectionFailure(403, QNetworkReply::ContentAccessDenied));
static_assert(!transientCollectionFailure(0, QNetworkReply::SslHandshakeFailedError));

QString vodId(const QJsonObject& item)
{
    return item.value("vod_id").toVariant().toString().trimmed();
}

models::VideoItem parseListing(const QJsonObject& item, const QString& source)
{
    models::VideoItem video;
    video.setId(vodId(item));
    video.setTitle(item.value("vod_name").toString().trimmed());
    video.setCoverImageUrl(item.value("vod_pic").toString());
    video.setYear(item.value("vod_year").toVariant().toInt());
    video.setTypeName(item.value("type_name").toString());
    video.setCategory(video.getTypeName());
    video.setRemarks(item.value("vod_remarks").toString());
    video.setSourceName(source);
    return video;
}

models::VideoItem parseDetail(const QJsonObject& item, const QString& source)
{
    auto video = parseListing(item, source);
    video.setDirector(item.value("vod_director").toString());
    video.setCast(item.value("vod_actor").toString());
    video.setDescription(item.value("vod_content").toString());
    video.setRegion(item.value("vod_area").toString());
    video.setLanguage(item.value("vod_lang").toString());
    video.setRating(item.value("vod_score").toVariant().toDouble());
    const QString playUrl = item.value("vod_play_url").toString();
    video.setRawPlayUrl(playUrl);
    video.setEpisodeUrls(episodeUrlsForLine(playUrl.section("$$$", 0, 0)));
    return video;
}
}

ApiClient::ApiClient(QObject* parent)
    : QObject(parent), m_networkManager(new QNetworkAccessManager(this))
{
}

QMap<QString, QString>& ApiClient::sourceUrlMap()
{
    static QMap<QString, QString> urls{
        {movieHeaven, "https://caiji.dyttzyapi.com/api.php/provide/vod"},
        {"暴风资源", "https://bfzyapi.com/api.php/provide/vod"},
        {"非凡影视", "https://cj.ffzyapi.com/api.php/provide/vod"},
        {"如意资源", "https://cj.rycjapi.com/api.php/provide/vod"},
        {"360资源", "https://360zy.com/api.php/provide/vod"},
        {"红牛资源", "https://www.hongniuzy2.com/api.php/provide/vod"},
        {"金鹰资源", "https://jyzyapi.com/provide/vod/from/jinyingm3u8"},
        {"光速资源", "https://api.guangsuapi.com/api.php/provide/vod/from/gsm3u8"},
        {"豪华资源", "https://hhzyapi.com/api.php/provide/vod"},
        {"魔都资源", "https://caiji.moduapi.cc/api.php/provide/vod"}
    };
    return urls;
}

QStringList ApiClient::availableSourceNames()
{
    return sourceUrlMap().keys();
}

QStringList ApiClient::defaultEnabledSourceNames()
{
    return {movieHeaven, "暴风资源", "如意资源", "红牛资源", "金鹰资源", "光速资源"};
}

QStringList ApiClient::normalizeEnabledSourceNames(const QStringList& saved)
{
    QStringList names;
    for (const auto& entry : saved) {
        const auto name = canonicalSource(entry);
        if (sourceUrlMap().contains(name) && !names.contains(name)) names.append(name);
    }
    const auto legacy = retiredSources().keys();
    const QStringList retained{movieHeaven, "暴风资源", "非凡影视", "如意资源", "360资源"};
    const QStringList retiredOnly{movieHeaven, "暴风资源", "如意资源", "天涯资源"};
    if (std::all_of(legacy.cbegin(), legacy.cend(), [&saved](const auto& name) { return saved.contains(name); })
        && std::all_of(retained.cbegin(), retained.cend(), [&names](const auto& name) { return names.contains(name); })) {
        return availableSourceNames();
    }
    if (saved.size() == retiredOnly.size()
        && std::all_of(retiredOnly.cbegin(), retiredOnly.cend(), [&saved](const auto& name) { return saved.contains(name); })) {
        return defaultEnabledSourceNames();
    }
    return names.isEmpty() && !saved.isEmpty() ? defaultEnabledSourceNames() : names;
}

void ApiClient::searchVideosMultiSource(const QString& keyword, const QStringList& enabledSources, bool includeLegacy)
{
    cancelSearch();
    QStringList sources = enabledSources;
    for (auto& source : sources) source = canonicalSource(source);
    sources.removeDuplicates();
    sources.removeIf([includeLegacy](const auto& source) {
        return collectionEndpoints(source, includeLegacy).isEmpty();
    });

    m_pendingSources = sources.size();
    if (m_pendingSources == 0) {
        emit searchFailed(tr("没有可用的搜索源"));
        emit searchFinished();
        return;
    }
    for (const auto& source : sources) {
        requestCollection(source, collectionEndpoints(source, includeLegacy), 0, keyword, true);
    }
}

void ApiClient::cancelSearch()
{
    ++m_searchGeneration;
    m_pendingSources = 0;
    m_sourceResponded = false;
    m_searchResults.clear();
    for (auto* reply : std::exchange(m_searchReplies, {})) {
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
}

void ApiClient::cancelDetail()
{
    if (auto* reply = std::exchange(m_detailReply, nullptr)) {
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
}

void ApiClient::getVideoDetail(const QString& videoId, const QString& sourceName)
{
    cancelDetail();
    const QString source = canonicalSource(sourceName);
    const auto endpoints = collectionEndpoints(source, true);
    if (endpoints.isEmpty() || videoId.trimmed().isEmpty()) {
        emit detailFailed(tr("来源或视频编号不可用"));
        return;
    }
    requestCollection(source, endpoints, 0, videoId.trimmed(), false);
}

void ApiClient::requestCollection(const QString& source, const QStringList& endpoints,
                                  int endpoint, const QString& value, bool search)
{
    QUrl url(endpoints.at(endpoint));
    QUrlQuery query(url);
    query.addQueryItem("ac", "videolist");
    query.addQueryItem(search ? "wd" : "ids", QString::fromLatin1(QUrl::toPercentEncoding(value)));
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    auto* reply = m_networkManager->get(request);
    if (search) m_searchReplies.append(reply);
    else m_detailReply = reply;

    // 主站超时后仍给同源镜像留出时间，单源最长等候 10.6 秒。
    const int deadline = endpoints.size() == 1 ? 6500 : (endpoint == 0 ? 4200 : 1600);
    QTimer::singleShot(deadline, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, source, endpoints, endpoint, value, search] {
        if (search) m_searchReplies.removeOne(reply);
        else m_detailReply = nullptr;
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = reply->error();
        if (endpoint + 1 < endpoints.size() && transientCollectionFailure(status, error)) {
            requestCollection(source, endpoints, endpoint + 1, value, search);
            return;
        }
        const auto root = error == QNetworkReply::NoError
            ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject{};
        const auto list = root.value("list");
        const bool valid = list.isArray() && (!root.contains("code") || root.value("code").toVariant().toInt() == 1);
        if (!search) {
            if (valid) {
                for (const auto& entry : list.toArray()) {
                    const auto item = entry.toObject();
                    if (vodId(item) == value) {
                        emit detailCompleted(parseDetail(item, source));
                        return;
                    }
                }
                emit detailFailed(tr("该来源未返回编号匹配的影片"));
            } else {
                emit detailFailed(status && error != QNetworkReply::NoError
                    ? tr("获取详情失败（HTTP %1）").arg(status) : tr("详情接口不可用或响应异常"));
            }
            return;
        }
        finishSearchSource(source, valid ? list.toArray() : QJsonArray{}, valid);
    });
}

void ApiClient::finishSearchSource(const QString& source, const QJsonArray& list, bool responded)
{
    m_sourceResponded |= responded;
    const auto previousCount = m_searchResults.size();
    QSet<QString> ids;
    for (const auto& entry : list) {
        auto result = parseListing(entry.toObject(), source);
        const auto id = result.getId();
        if (id.isEmpty() || result.getTitle().isEmpty() || ids.contains(id)) continue;
        ids.insert(id);
        m_searchResults.append(std::move(result));
    }
    --m_pendingSources;
    const auto generation = m_searchGeneration;
    if (m_searchResults.size() != previousCount) emit searchCompleted(m_searchResults);
    if (generation != m_searchGeneration || m_pendingSources != 0) return;
    if (m_searchResults.isEmpty()) {
        emit searchFailed(m_sourceResponded ? tr("未找到相关视频") : tr("资源站暂时无法响应，请稍后重试"));
    }
    if (generation == m_searchGeneration) emit searchFinished();
}
