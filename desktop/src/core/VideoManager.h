#ifndef VIDEOMANAGER_H
#define VIDEOMANAGER_H

#include <QObject>
#include <QList>
#include <QString>
#include "../data/VideoItem.h"
#include "ApiClient.h"
#include "ConfigManager.h"

namespace models {
    class VideoItem;
}

class VideoManager : public QObject
{
    Q_OBJECT

public:
    explicit VideoManager(QObject *parent = nullptr);

    void fetchPopularVideos();
    void searchVideos(const QString& keyword);
    void searchVideosWithSources(const QString& keyword, const QStringList& enabledSources);
    void cancelSearch();

signals:
    void popularVideosReady(const QList<models::VideoItem>& videos);
    void searchResultsReady(const QList<models::VideoItem>& videos);
    void searchFinished();
    void errorOccurred(const QString& error);

private:
    void loadSampleData();
    void loadSampleSearchResults();
    QString simplifyKeyword(const QString& keyword);
    
    ApiClient* m_apiClient;  // API客户端
    ConfigManager* m_configManager;
    
private slots:
    void onApiSearchCompleted(const QList<models::VideoItem>& results);
    void onApiSearchFailed(const QString& error);
};
#endif // VIDEOMANAGER_H
