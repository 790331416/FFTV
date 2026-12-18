#include "VideoPlayerPage.h"
#include "../core/DownloadQueue.h"
#include "../player/MpvWidget.h"
#include "../player/PlaybackUrlResolver.h"

#include <QSettings>
#include <QApplication>
#include <QTabBar>
#include <QCursor>
#include <QMouseEvent>

namespace {
constexpr Qt::Edges pipEdges(int x, int y, int w, int h)
{
    constexpr int grip = 8;
    Qt::Edges edges;
    if (x < grip) edges |= Qt::LeftEdge;
    else if (x >= w - grip) edges |= Qt::RightEdge;
    if (y < grip) edges |= Qt::TopEdge;
    else if (y >= h - grip) edges |= Qt::BottomEdge;
    return edges;
}
static_assert(pipEdges(1, 1, 400, 225) == (Qt::LeftEdge | Qt::TopEdge));
static_assert(pipEdges(399, 224, 400, 225) == (Qt::RightEdge | Qt::BottomEdge));
static_assert(pipEdges(250, 100, 400, 225) == Qt::Edges{});
}

bool VideoPlayerPage::handleVideoMouse(QMouseEvent* event)
{
    if (event->type() != QEvent::MouseMove && event->button() != Qt::LeftButton) return false;
    if (event->type() == QEvent::MouseButtonDblClick) {
        m_videoClick.stop();
        m_clickCandidate = false;
        m_dragStartGeometry = {};
        if (m_pipWindow && !m_isFullscreen && m_pipWindow->isMaximized()) m_pipWindow->showNormal();
        else onFullscreenButtonClicked();
        return true;
    }
    const QPoint pos = event->globalPosition().toPoint();
    if (event->type() == QEvent::MouseButtonPress) {
        setFocus();
        m_dragStartPointer = pos;
        m_clickCandidate = !m_sidebarVisible;
        if (m_sidebarVisible) toggleSidebar();
    } else if ((pos - m_dragStartPointer).manhattanLength() >= QApplication::startDragDistance()) {
        m_clickCandidate = false;
    }
    if (event->type() == QEvent::MouseButtonRelease && m_clickCandidate) {
        m_clickCandidate = false;
        m_videoClick.start(QApplication::doubleClickInterval());
    }
    if (m_pipWindow && !m_isFullscreen) return handlePipDrag(event);
    return event->type() != QEvent::MouseMove;
}

bool VideoPlayerPage::handlePipDrag(QMouseEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        m_dragStartGeometry = {};
        return false;
    }
    if (m_pipWindow->isMaximized()) {
        m_mpvWidget->unsetCursor();
        return false;
    }
    const auto global = event->globalPosition().toPoint();
    const auto pos = m_pipWindow->mapFromGlobal(global);
    const auto edges = pipEdges(pos.x(), pos.y(), m_pipWindow->width(), m_pipWindow->height());
    if (event->type() == QEvent::MouseButtonPress) {
        m_dragStartGeometry = m_pipWindow->geometry();
        m_dragEdges = edges;
        if (edges) m_clickCandidate = false;
        return true;
    }
    if (event->buttons().testFlag(Qt::LeftButton) && m_dragStartGeometry.isValid()) {
        const QPoint delta = global - m_dragStartPointer;
        if (!m_dragEdges) {
            if (m_clickCandidate) return true;
            m_pipWindow->move(m_dragStartGeometry.topLeft() + delta);
            return true;
        }
        QRect frame = m_dragStartGeometry;
        const int minW = m_pipWindow->minimumWidth();
        const int minH = m_pipWindow->minimumHeight();
        if (m_dragEdges.testFlag(Qt::LeftEdge))
            frame.setLeft(qMin(frame.left() + delta.x(), frame.right() - minW + 1));
        if (m_dragEdges.testFlag(Qt::RightEdge))
            frame.setRight(qMax(frame.right() + delta.x(), frame.left() + minW - 1));
        if (m_dragEdges.testFlag(Qt::TopEdge))
            frame.setTop(qMin(frame.top() + delta.y(), frame.bottom() - minH + 1));
        if (m_dragEdges.testFlag(Qt::BottomEdge))
            frame.setBottom(qMax(frame.bottom() + delta.y(), frame.top() + minH - 1));
        m_pipWindow->setGeometry(frame);
        return true;
    }
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge))
        shape = Qt::SizeFDiagCursor;
    else if (edges == (Qt::TopEdge | Qt::RightEdge) || edges == (Qt::BottomEdge | Qt::LeftEdge))
        shape = Qt::SizeBDiagCursor;
    else if (edges & (Qt::LeftEdge | Qt::RightEdge)) shape = Qt::SizeHorCursor;
    else if (edges) shape = Qt::SizeVerCursor;
    if (m_mpvWidget->cursor().shape() != shape) m_mpvWidget->setCursor(shape);
    return false;
}

void VideoPlayerPage::trackPipPointer()
{
    // mpv 的原生子窗口会接收鼠标事件，父窗口可能收不到 Enter / Leave。
    const auto pos = QCursor::pos();
    const bool inside = window()->geometry().contains(pos);
    const bool interacting = m_overlaySeek->isSliderDown() || m_overlayVolume->isSliderDown();
    if (m_pipWindow && !m_isFullscreen && m_pipEyeButton->isChecked() && !m_pipWindow->isMinimized()) {
        const bool dragging = m_dragStartGeometry.isValid() || interacting;
        setPipConcealed(!inside && !dragging);
    }
    if (!inside || pos != m_pipLastPointer) m_pipStillTicks = 0;
    else if (m_pipStillTicks < 15) ++m_pipStillTicks;
    m_pipLastPointer = pos;
    const bool visible = interacting || (inside && (m_pipStillTicks < 15 || m_playbackBar->underMouse()
        || (!m_isFullscreen && (m_pipEyeButton->underMouse() || m_pipPinButton->underMouse()))));
    if (visible == m_playbackBar->isHidden()) {
        if (visible) {
            positionPlaybackOverlay();
            m_playbackBar->raise();
        }
        m_playbackBar->setVisible(visible);
    }
    if (visible == m_videoTitle->isHidden()) {
        if (visible) layoutVideoTitle();
        m_videoTitle->setVisible(visible);
    }
    if (m_isFullscreen) {
        m_fullscreenExit->setVisible(visible || (inside && m_fullscreenExit->underMouse()));
        return;
    }
    if (visible == m_pipPinButton->isHidden()) updatePipControls(visible);
}

void VideoPlayerPage::updatePipControls(bool visible)
{
    emit pipControlsVisible(visible);
    if (m_pipPinButton) {
        m_pipPinButton->setVisible(visible);
        m_pipEyeButton->setVisible(visible);
    }
    if (!visible) {
        m_volumePopup->hide();
        hideBufferingOverlay();
    }
}

void VideoPlayerPage::setupPlaybackTools()
{
    m_videoTitle = new QLabel(this);
    m_videoTitle->setTextFormat(Qt::PlainText);
    m_videoTitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_videoTitle->setAlignment(Qt::AlignCenter);
    m_videoTitle->setStyleSheet("color:white; background:rgba(10,14,22,190); border-radius:7px; font-size:14px; font-weight:600;");
    m_videoTitle->hide();
    m_videoClick.setSingleShot(true);
    connect(&m_videoClick, &QTimer::timeout, this, [this] {
        if (isVisible() && m_mediaLoaded && !m_pipConcealed) onPlayPauseButtonClicked();
    });
    m_pipPointerTimer.setInterval(100);
    connect(&m_pipPointerTimer, &QTimer::timeout, this, &VideoPlayerPage::trackPipPointer);
    m_urlResolver = new PlaybackUrlResolver(m_netManager, this);
    m_downloads = new DownloadQueue(this);
    m_cacheButton = new QPushButton(tr("缓存选集"), this);
    ui->settingsButton->setAccessibleName(tr("播放设置与下载"));
    ui->settingsButton->setToolTip(tr("播放设置与下载"));
    ui->pipButton->setToolTip(tr("画中画"));
    ui->fullscreenButton->setToolTip(tr("全屏（F）"));
    ui->sidebarToggleButton->setToolTip(tr("选集与缓存"));
    m_cacheButton->setStyleSheet("QPushButton { color: white; background: #087ba7; border-radius: 5px; padding: 6px; }");
    connect(m_cacheButton, &QPushButton::clicked, this, &VideoPlayerPage::showDownloadSelection);
    ui->autoplayCheckbox->setChecked(QSettings().value("Playback/autoplay", true).toBool());
    m_sleepTimer = new QTimer(this);
    m_sleepTimer->setSingleShot(true);
    connect(m_sleepTimer, &QTimer::timeout, this, [this] {
        m_resumeOnReturn = false;
        if (m_mediaLoaded) m_mpvWidget->pause();
        ui->playStatus->setText(tr("定时已暂停"));
    });
    connect(m_urlResolver, &PlaybackUrlResolver::resolved, this, [this](const QUrl& url) {
        m_onlineMediaUrl = url;
        loadEpisodeMedia(url);
    });
    connect(m_urlResolver, &PlaybackUrlResolver::failed, this, &VideoPlayerPage::playbackFailed);
    connect(m_downloads, &DownloadQueue::progress, this, [this](const QString& label) {
        ui->settingsButton->setToolTip(label);
        m_cacheButton->setText(label.section(" · ", -1));
    });
    connect(m_downloads, &DownloadQueue::changed, this, [this] {
        m_cacheButton->setText(m_downloads->paused() ? tr("下载已暂停") : tr("缓存选集"));
        ui->settingsButton->setToolTip(tr("播放设置"));
        if (m_episodeTabs && m_episodeTabs->currentIndex() >= 0)
            populateEpisodeGrid(m_episodeTabs->currentIndex());
    });
}

QString VideoPlayerPage::currentEpisodeKey() const
{
    const QString id = m_currentVideo.getId();
    return id.isEmpty() ? QString{} : DownloadQueue::key(m_currentVideo.getSourceName(), id, m_currentEpisodeIndex);
}

bool VideoPlayerPage::hasOfflineEpisode(const QString& source, const QString& id, int index) const
{
    return !id.isEmpty() && !m_downloads->localFile(DownloadQueue::key(source, id, index)).isEmpty();
}

void VideoPlayerPage::refreshOfflineEpisodes(const models::VideoItem& video)
{
    if (video.getId() != m_currentVideo.getId() || video.getSourceName() != m_currentVideo.getSourceName())
        return;
    const auto urls = video.getEpisodeUrls();
    if (urls.size() <= m_currentEpisodeIndex) return;
    m_currentVideo.setEpisodeUrls(urls);
    m_currentVideo.setRawPlayUrl(video.getRawPlayUrl());
    m_currentVideo.setPlayUrl(urls.at(m_currentEpisodeIndex));
    m_lastAutoAnchor = -1;
    updateEpisodeUI();
}

void VideoPlayerPage::resolvePlayUrl(const QString& pageUrl, bool preferOffline)
{
    m_urlResolver->cancel();
    m_onlineMediaUrl.clear();
    m_introSkipped = m_outroReached = false;
    m_triedLines.clear();
    m_retriedOnline = false;
    const QString file = preferOffline ? m_downloads->localFile(currentEpisodeKey()) : QString{};
    m_playingOffline = !file.isEmpty();
    if (m_playingOffline) {
        loadEpisodeMedia(QUrl::fromLocalFile(file));
    } else {
        ui->playStatus->setText(tr("正在解析播放地址…"));
        m_urlResolver->resolve(QUrl(pageUrl));
    }
}

void VideoPlayerPage::loadEpisodeMedia(const QUrl& url)
{
    m_videoClick.stop();
    ui->playStatus->setText(url.isLocalFile() ? tr("正在打开已缓存的视频") : tr("正在加载视频…"));
    m_mpvWidget->loadUrl(url.isLocalFile() ? url.toLocalFile() : url.toString(QUrl::FullyEncoded));
    if (m_pipConcealed) {
        m_mpvWidget->pause();
        m_resumeOnReturn = true;
    }
}

void VideoPlayerPage::applyPlaybackPreferences()
{
    QSettings prefs;
    const QString group = showSettingsGroup();
    m_playbackSpeed = prefs.value(group + "speed", prefs.value("Playback/speed", 1.0)).toDouble();
    m_introSeconds = prefs.value(group + "intro", prefs.value("Playback/intro", 0)).toInt();
    m_outroSeconds = prefs.value(group + "outro", prefs.value("Playback/outro", 0)).toInt();
    if (auto* mpv = m_mpvWidget->getMpvHandle()) {
        mpv_set_property(mpv, "speed", MPV_FORMAT_DOUBLE, &m_playbackSpeed);
        const bool sharpen = prefs.value("Playback/sharpen", true).toBool();
        mpv_set_property_string(mpv, "sharpen", sharpen ? "0.15" : "0");
        const QByteArray ratio = prefs.value(group + "aspect", prefs.value("Playback/aspect", "-1")).toByteArray();
        mpv_set_property_string(mpv, "video-aspect-override", ratio.constData());
    }
}

void VideoPlayerPage::handlePlaybackPosition(double position)
{
    if (m_resumePositionSec > 0 || m_totalSeconds <= 0) return;
    updateAutomaticDownloads();
    if (!m_introSkipped && m_introSeconds > 0 && m_introSeconds < m_totalSeconds) {
        m_introSkipped = true;
        if (position < m_introSeconds) m_mpvWidget->seek(m_introSeconds);
    }
    const int end = m_totalSeconds - m_outroSeconds;
    if (!m_outroReached && m_outroSeconds > 0 && end > m_introSeconds && position >= end) {
        m_outroReached = true;
        if (ui->autoplayCheckbox->isChecked() && episodeAvailable(m_currentEpisodeIndex + 1)) {
            QTimer::singleShot(0, this, [this, key = currentEpisodeKey()] {
                if (m_mediaLoaded && currentEpisodeKey() == key && m_outroReached)
                    advanceEpisode();
            });
        }
    }
}

