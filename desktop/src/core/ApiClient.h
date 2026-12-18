#ifndef APICLIENT_H
#define APICLIENT_H

#include <QJsonArray>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include "../data/VideoItem.h"

class ApiClient : public QObject
{
    Q_OBJECT

public:
    explicit ApiClient(QObject* parent = nullptr);

    void searchVideosMultiSource(const QString& keyword, const QStringList& enabledSources,
                                 bool includeLegacy = false);
    void cancelSearch();
    void cancelDetail();
    void getVideoDetail(const QString& videoId, const QString& sourceName);

    static QStringList availableSourceNames();
    static QStringList defaultEnabledSourceNames();
    static QStringList normalizeEnabledSourceNames(const QStringList& saved);
    static QMap<QString, QString>& sourceUrlMap();

signals:
    void searchCompleted(const QList<models::VideoItem>& results);
    void searchFailed(const QString& error);
    void searchFinished();
    void detailCompleted(const models::VideoItem& videoDetail);
    void detailFailed(const QString& error);

private:
    void requestCollection(const QString& source, const QStringList& endpoints,
                           int endpoint, const QString& value, bool search);
    void finishSearchSource(const QString& source, const QJsonArray& list, bool responded);

    QNetworkAccessManager* m_networkManager;
    QNetworkReply* m_detailReply = nullptr;
    QList<QNetworkReply*> m_searchReplies;
    QList<models::VideoItem> m_searchResults;
    qsizetype m_pendingSources = 0;
    quint64 m_searchGeneration = 0;
    bool m_sourceResponded = false;
};

#endif // APICLIENT_H
