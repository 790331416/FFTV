#include "MainWindow.h"

#include <QMessageBox>

namespace {
bool matchesHistorySource(const QString& saved, const QString& actual)
{
    return saved == actual || (saved == "电影天堂" && actual == "电影天堂资源");
}
}

void MainWindow::setupHistoryResume()
{
    connect(m_apiClient, &ApiClient::searchCompleted, this,
            [this](const QList<models::VideoItem>& results) {
        if (!m_historyResume || !m_historyResume->getVideoId().isEmpty()) return;
        const auto& history = *m_historyResume;
        for (const auto& result : results) {
            if (result.getTitle() != history.getTitle()
                || !matchesHistorySource(history.getSource(), result.getSourceName())) continue;
            if (m_legacyHistoryVideoId.isEmpty()) m_legacyHistoryVideoId = result.getId();
            else if (m_legacyHistoryVideoId != result.getId()) {
                cancelHistoryResume();
                QMessageBox::warning(this, tr("续播失败"), tr("历史来源中有多部同名影片，请从搜索结果手动选择。"));
                return;
            }
        }
    });
    connect(m_apiClient, &ApiClient::searchFinished, this, [this] {
        if (!m_historyResume || !m_historyResume->getVideoId().isEmpty()) return;
        if (m_legacyHistoryVideoId.isEmpty()) {
            cancelHistoryResume();
            QMessageBox::warning(this, tr("续播失败"), tr("历史来源当前没有返回同名影片。"));
            return;
        }
        m_historyResume->setVideoId(m_legacyHistoryVideoId);
        m_apiClient->getVideoDetail(m_historyResume->getVideoId(), m_historyResume->getSource());
    });
    connect(m_apiClient, &ApiClient::detailCompleted, this, [this](const models::VideoItem& video) {
        if (m_refreshingOfflineHistory) {
            m_refreshingOfflineHistory = false;
            if (m_videoPlayerPage->isVisible()) m_videoPlayerPage->refreshOfflineEpisodes(video);
            return;
        }
        if (!m_historyResume) return;
        const HistoryItem history = *m_historyResume;
        cancelHistoryResume();
        const int episode = history.getEpisodeIndex();
        if (episode < 0 || episode >= video.getEpisodeUrls().size()) {
            QMessageBox::warning(this, tr("续播失败"), tr("原来源当前没有第 %1 集。").arg(episode + 1));
            return;
        }
        m_videoPlayerPage->setResumePosition(episode, static_cast<int>(history.getCurrentPosition() / 1000));
        showVideoPlayerPage(video);
    });
    connect(m_apiClient, &ApiClient::detailFailed, this, [this](const QString& error) {
        const bool openingHistory = m_historyResume.has_value();
        cancelHistoryResume();
        if (openingHistory) QMessageBox::warning(this, tr("续播失败"), error);
    });
}

void MainWindow::cancelHistoryResume()
{
    m_historyResume.reset();
    m_legacyHistoryVideoId.clear();
    m_refreshingOfflineHistory = false;
    m_apiClient->cancelSearch();
    m_apiClient->cancelDetail();
}

void MainWindow::onHistoryItemSelected(const QString& historyId)
{
    const auto* item = m_historyManager->findHistory(historyId);
    if (!item) return;
    const HistoryItem history = *item;
    cancelHistoryResume();
    hideHistoryDrawer();

    const auto source = history.getSource();
    const auto videoId = history.getVideoId();
    const int episode = history.getEpisodeIndex();
    if (m_videoPlayerPage->hasOfflineEpisode(source, videoId, episode)) {
        models::VideoItem video;
        video.setId(videoId);
        video.setTitle(history.getTitle());
        video.setSourceName(source);
        video.setCoverImageUrl(history.getImageUrl());
        video.setEpisodeUrls(QStringList(qMax(episode + 1, history.getTotalEpisodes())));
        playOffline(video, episode, static_cast<int>(history.getCurrentPosition() / 1000));
        return;
    }

    m_historyResume = history;
    if (videoId.isEmpty()) m_apiClient->searchVideosMultiSource(history.getTitle(), {source}, true);
    else m_apiClient->getVideoDetail(videoId, source);
}
