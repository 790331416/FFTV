#include "PlaybackUrlResolver.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

namespace {
bool isWebUrl(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == "https" || url.scheme() == "http");
}

bool isMediaPath(const QUrl& url)
{
    static const QRegularExpression suffix(R"(\.(m3u8|mp4|webm|mkv|mov|ts|mpd|flv)$)",
                                           QRegularExpression::CaseInsensitiveOption);
    return suffix.match(url.path()).hasMatch();
}

bool isMediaResponse(QNetworkReply* reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
    return status >= 200 && status < 300 && isWebUrl(reply->url())
        && (isMediaPath(reply->url()) || type.startsWith("video/") || type.contains("mpegurl"));
}
}

PlaybackUrlResolver::PlaybackUrlResolver(QNetworkAccessManager* network, QObject* parent)
    : QObject(parent), m_network(network)
{
}

void PlaybackUrlResolver::cancel()
{
    if (auto* reply = m_reply.data()) {
        m_reply.clear();
        reply->abort();
    }
}

void PlaybackUrlResolver::resolve(const QUrl& url)
{
    cancel();
    if (!isWebUrl(url)) {
        emit failed(tr("这集没有可用的在线播放地址"));
        return;
    }
    if (isMediaPath(url)) {
        emit resolved(url);
        return;
    }

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    request.setRawHeader("Referer", url.toEncoded());
    request.setTransferTimeout(7000);
    auto* reply = m_network->get(request);
    m_reply = reply;
    // 解析的是媒体入口页。限制正文读取，防止无扩展名的视频被当作 HTML 全部读入。
    constexpr qint64 bodyLimit = 512 * 1024;
    reply->setReadBufferSize(bodyLimit + 1);
    connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply] {
        if (m_reply != reply || !isMediaResponse(reply)) return;
        const QUrl media = reply->url();
        cancel();
        emit resolved(media);
    });
    connect(reply, &QNetworkReply::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > bodyLimit) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (m_reply != reply) return;
        m_reply.clear();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            emit failed(status ? tr("播放源返回 HTTP %1").arg(status) : tr("播放地址请求失败或超时"));
            return;
        }
        const QUrl finalUrl = reply->url();
        const QString body = QString::fromUtf8(reply->read(bodyLimit)).trimmed();
        if (isMediaResponse(reply) || (isWebUrl(finalUrl) && body.startsWith("#EXTM3U"))) {
            emit resolved(finalUrl);
            return;
        }
        static const QRegularExpression media(
            R"re((?:\b(?:url|file|source|play_url)\s*[:=]\s*|["']url["']\s*:\s*)["']([^"']+\.(?:m3u8|mp4|mpd)(?:[?#][^"']*)?)["'])re",
            QRegularExpression::CaseInsensitiveOption);
        QString page = body;
        page.replace("\\/", "/");
        const QUrl candidate = finalUrl.resolved(QUrl(media.match(page).captured(1)));
        if (candidate != finalUrl && isWebUrl(candidate) && isMediaPath(candidate)) {
            emit resolved(candidate);
        } else {
            emit failed(tr("线路没有返回可播放的视频地址"));
        }
    });
}
