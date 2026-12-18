#pragma once

#include <QObject>
#include <QPointer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

class PlaybackUrlResolver final : public QObject
{
    Q_OBJECT

public:
    explicit PlaybackUrlResolver(QNetworkAccessManager* network, QObject* parent);
    void resolve(const QUrl& url);
    void cancel();

signals:
    void resolved(const QUrl& url);
    void failed(const QString& reason);

private:
    QNetworkAccessManager* m_network;
    QPointer<QNetworkReply> m_reply;
};
