#include "MainWindow.h"
#include "DownloadsDialog.h"
#include "ui_MainWindow.h"
#include <QScreen>

void MainWindow::setupDownloads()
{
    m_downloadButton = new QPushButton(tr("我的下载"), ui->centralwidget);
    connect(m_downloadButton, &QPushButton::clicked, this, &MainWindow::openDownloads);
    connect(m_videoPlayerPage, &VideoPlayerPage::downloadsRequested, this, &MainWindow::openDownloads);
    connect(m_videoPlayerPage->downloads(), &DownloadQueue::progress, m_downloadButton, &QPushButton::setToolTip);
}

void MainWindow::openDownloads()
{
    auto* dialog = new DownloadsDialog(m_videoPlayerPage->downloads(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setScreen(screen());
    auto bounds = dialog->geometry();
    bounds.moveCenter(frameGeometry().center());
    dialog->move(bounds.topLeft());
    connect(dialog, &DownloadsDialog::playRequested, this, [this](const OfflineEpisode& job) {
        int position = 0;
        for (const auto& history : m_historyManager->getAllHistory()) {
            if (history.getSource() == job.source && history.getVideoId() == job.videoId
                && history.getEpisodeIndex() == job.episode) {
                position = history.getCurrentPosition() / 1000;
                break;
            }
        }
        models::VideoItem video;
        video.setSourceName(job.source);
        video.setId(job.videoId);
        video.setTitle(job.title);
        video.setEpisodeUrls(QStringList(job.total));
        m_returnToDownloads = true;
        playOffline(video, job.episode, position);
    });
    dialog->open();
}

void MainWindow::playOffline(const models::VideoItem& video, int index, int position)
{
    m_videoPlayerPage->setResumePosition(index, position);
    showVideoPlayerPage(video);
    m_refreshingOfflineHistory = true;
    m_apiClient->getVideoDetail(video.getId(), video.getSourceName());
}
