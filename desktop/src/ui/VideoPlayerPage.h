#ifndef VIDEOPLAYERPAGE_H
#define VIDEOPLAYERPAGE_H

#include <QWidget>
#include <QNetworkAccessManager>
#include <QKeyEvent>
#include <QLabel>
#include <QTimer>
#include <QSet>
#include <QPropertyAnimation>

class QSlider;
class QVBoxLayout;
class QScrollArea;
class QTabBar;
#include "ui_VideoPlayerPage.h"
#include "../data/VideoItem.h"
#include "../data/HistoryManager.h"

class MpvWidget;
class PlaybackUrlResolver;
class DownloadQueue;

class VideoPlayerPage : public QWidget
{
    Q_OBJECT

public:
    explicit VideoPlayerPage(QWidget *parent = nullptr);
    ~VideoPlayerPage();

    void setHistoryManager(HistoryManager* manager);
    void setVideoInfo(const models::VideoItem& video);
    void setCurrentTime(int seconds);
    void setTotalTime(int seconds);
    void saveCurrentProgress();
    void setResumePosition(int episodeIndex, int positionSec);
    bool hasOfflineEpisode(const QString& source, const QString& id, int index) const;
    void refreshOfflineEpisodes(const models::VideoItem& video);
    DownloadQueue* downloads() const { return m_downloads; }

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

signals:
    void backButtonClicked();
    void playStateChanged(bool isPlaying);
    void volumeChanged(int volume);
    void fullscreenRequested();
    void nextEpisodeRequested();
    void prevEpisodeRequested();
    void downloadsRequested();
    void pipControlsVisible(bool visible);

private slots:
    void onBackButtonClicked();
    void onPlayPauseButtonClicked();
    void onVolumeButtonClicked();
    void onFullscreenButtonClicked();
    void onNextEpisodeButtonClicked();
    void onPrevEpisodeButtonClicked();
    void onAutoplayChanged();
    void onSwitchResourceButtonClicked();
    void onShareButtonClicked();
    void onProgressSliderMoved(int value);
    void onScreenshotButtonClicked();
    void onPipButtonClicked();
    void exitPipMode();
    void onRotateButtonClicked();
    void onSettingsButtonClicked();
    void onReverseOrderClicked();

private:
    void setupConnections();
    void updateTimeDisplay();
    QString formatTime(int seconds);
    void resolvePlayUrl(const QString& pageUrl, bool preferOffline = true);
    void playEpisode(int index, bool preferOffline = true);
    void updateEpisodeUI();
    void enterVideoFullscreen();
    void exitVideoFullscreen();
    void showBufferingOverlay();
    void hideBufferingOverlay();
    void updateBufferingSpeed();
    void createSidebar();
    void toggleSidebar();
    void setupEpisodeGrid(QVBoxLayout* sidebarLayout);
    void populateEpisodeGrid(int page = -1);
    void switchToSource(int sourceIndex);
    void resizeEvent(QResizeEvent *event) override;
    void ensureMpvWidget();
    void setupPlaybackTools();
    QString currentEpisodeKey() const;
    void loadEpisodeMedia(const QUrl& url);
    void applyPlaybackPreferences();
    void handlePlaybackPosition(double position);
    void playbackFailed(const QString& reason);
    void showDownloadSelection();
    void updateAutomaticDownloads();
    QString showSettingsGroup() const;
    bool episodeAvailable(int index) const;
    void advanceEpisode();
    void updatePipControls(bool visible);
    void setupPipEye();
    void positionPipButtons();
    void setPipConcealed(bool concealed);
    void trackPipPointer();
    void layoutVideoTitle();
    bool handleVideoMouse(QMouseEvent* event);
    bool handlePipDrag(QMouseEvent* event);
    void setupPlaybackOverlay();
    void positionPlaybackOverlay();
    void updateOverlayTime(int seconds);

private:
    Ui::VideoPlayerPage *ui;
    MpvWidget* m_mpvWidget;
    QNetworkAccessManager* m_netManager;
    HistoryManager* m_historyManager;
    models::VideoItem m_currentVideo;
    int m_currentEpisodeIndex;
    int m_currentSeconds;
    int m_totalSeconds;
    QSlider* m_volumeSlider;
    QWidget* m_volumePopup;
    QTimer* m_volumeHideTimer;
    int m_savedVolume;
    int m_volumeState; // 0=hidden, 1=slider visible, 2=muted
    bool m_isPlaying;
    bool m_isFullscreen;
    // 缓冲加载覆盖层
    QWidget* m_bufferingOverlay;
    QLabel* m_bufferingLabel;
    QLabel* m_spinnerLabel;
    QTimer* m_bufferingTimer;
    QPropertyAnimation* m_spinnerAnim;
    qint64 m_bufferingStartTime;
    bool m_seekPending;  // seek后等待恢复播放
    double m_seekTargetPos;
    // 全屏相关
    QPushButton* m_fullscreenExit = nullptr;
    QLabel* m_videoTitle = nullptr;
    QTimer m_videoClick;
    bool m_clickCandidate = false;
    QWidget* m_playbackBar = nullptr;
    QSlider* m_overlaySeek = nullptr;
    QLabel* m_overlayTime = nullptr;
    QPushButton* m_overlayPrevious = nullptr;
    QPushButton* m_overlayNext = nullptr;
    QPushButton* m_overlayMute = nullptr;
    QSlider* m_overlayVolume = nullptr;
    QPushButton* m_overlayFullscreen = nullptr;
    QRect m_beforeFullscreen;
    bool m_restoreMaximized = false;
    QVBoxLayout* m_originalPlayerLayout;
    // 侧边栏
    QWidget* m_sidebar;
    QPropertyAnimation* m_sidebarAnim;
    bool m_sidebarVisible;
    QWidget* m_episodeGridContainer;
    QTabBar* m_episodeTabs = nullptr;
    bool m_episodesReversed;
    int m_currentSourceIndex;
    // 画中画 & 旋转
    QWidget* m_pipWindow;
    QRect m_pipSavedGeometry;
    bool m_wasMaximized = false;
    QRect m_dragStartGeometry;
    QPoint m_dragStartPointer;
    Qt::Edges m_dragEdges;
    Qt::WindowFlags m_pipSavedFlags;
    QSize m_pipSavedMinSize;
    QString m_pipSavedTitle;
    QPushButton* m_pipPinButton;
    QPushButton* m_pipEyeButton = nullptr;
    bool m_pipConcealed = false;
    bool m_resumeOnReturn = false;
    bool m_pipPinned; // 是否置顶
    QTimer m_pipPointerTimer;
    QPoint m_pipLastPointer;
    int m_pipStillTicks = 0;
    int m_rotationAngle;
    // 倍速
    double m_playbackSpeed;
    // 进度保存定时器
    QTimer* m_progressSaveTimer;
    // 恢复播放位置
    int m_resumePositionSec;
    int m_resumeEpisodeIndex;
    // mpv实际缓冲/seeking状态
    bool m_isMpvBuffering;
    bool m_isMpvSeeking;
    PlaybackUrlResolver* m_urlResolver = nullptr;
    DownloadQueue* m_downloads = nullptr;
    QPushButton* m_cacheButton = nullptr;
    int m_lastAutoAnchor = -1;
    bool m_playingOffline = false;
    bool m_retriedOnline = false;
    bool m_autoCache = false;
    QSet<int> m_triedLines;
    QTimer* m_sleepTimer = nullptr;
    QUrl m_onlineMediaUrl;
    bool m_mediaLoaded = false;
    bool m_introSkipped = false;
    bool m_outroReached = false;
    int m_introSeconds = 0;
    int m_outroSeconds = 0;
    // 源选择弹窗
    QWidget* m_sourcePopup = nullptr;
};

#endif // VIDEOPLAYERPAGE_H
