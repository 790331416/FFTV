#include "VideoPlayerPage.h"
#include "../core/DownloadQueue.h"
#include "../player/MpvWidget.h"
#include "../player/PlaybackUrlResolver.h"
#include <QCryptographicHash>

QString VideoPlayerPage::showSettingsGroup() const
{
    const auto name = m_currentVideo.getSourceName() + "|" + m_currentVideo.getId();
    return "Playback/shows/" + QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex() + "/";
}

bool VideoPlayerPage::episodeAvailable(int index) const
{
    const auto urls = m_currentVideo.getEpisodeUrls();
    return index >= 0 && index < urls.size() && (!urls.at(index).isEmpty()
        || hasOfflineEpisode(m_currentVideo.getSourceName(), m_currentVideo.getId(), index));
}

void VideoPlayerPage::advanceEpisode()
{
    if (!m_mediaLoaded) return;
    if (ui->autoplayCheckbox->isChecked() && episodeAvailable(m_currentEpisodeIndex + 1)) {
        playEpisode(m_currentEpisodeIndex + 1);
        return;
    }
    saveCurrentProgress();
    ui->playStatus->setText(tr("本集播放结束"));
    ui->playPauseButton->setText("▶");
    m_mediaLoaded = false;
}

void VideoPlayerPage::playbackFailed(const QString& reason)
{
    if (m_currentVideo.getTitle().isEmpty() || !m_mpvWidget) return;
    saveCurrentProgress();
    m_mediaLoaded = false;
    m_progressSaveTimer->stop();
    hideBufferingOverlay();
    if (m_currentSeconds > 0) m_resumePositionSec = m_currentSeconds;
    const auto original = m_currentVideo.getPlayUrl();
    if (m_playingOffline && !original.isEmpty()) {
        m_playingOffline = false;
        ui->playStatus->setText(tr("本地文件无法打开，正在尝试在线播放"));
        m_urlResolver->resolve(QUrl(original));
        return;
    }
    if (!m_retriedOnline && !original.isEmpty() && !reason.contains("HTTP 4")
        && m_mpvWidget->getMpvHandle()) {
        m_retriedOnline = true;
        ui->playStatus->setText(tr("正在重试本集…"));
        m_urlResolver->resolve(QUrl(original));
        return;
    }
    m_triedLines.insert(m_currentSourceIndex);
    const auto sources = m_currentVideo.getRawPlayUrl().split("$$$");
    for (int i = 0; i < sources.size(); ++i) {
        if (m_triedLines.contains(i)) continue;
        const auto urls = episodeUrlsForLine(sources.at(i));
        const QString nextUrl = urls.value(m_currentEpisodeIndex);
        if (nextUrl.isEmpty() || nextUrl == original) continue;
        m_currentSourceIndex = i;
        m_currentVideo.setEpisodeUrls(urls);
        m_currentVideo.setPlayUrl(nextUrl);
        updateEpisodeUI();
        ui->playStatus->setText(tr("尝试线路 %1").arg(i + 1));
        m_urlResolver->resolve(QUrl(nextUrl));
        return;
    }
    ui->playStatus->setText(reason + tr("，点击播放重试"));
    ui->playPauseButton->setText("▶");
}

void VideoPlayerPage::updateAutomaticDownloads()
{
    if (!m_autoCache || m_currentVideo.getRawPlayUrl().isEmpty()) return;
    const auto anchor = DownloadQueue::windowAnchor(m_currentEpisodeIndex, m_currentSeconds, m_totalSeconds);
    if (anchor <= m_lastAutoAnchor) return;
    m_lastAutoAnchor = anchor;
    m_downloads->updateWindow(m_currentVideo, m_currentSourceIndex, anchor, true);
}
