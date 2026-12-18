#include "VideoPlayerPage.h"
#include "../player/MpvWidget.h"
#include "../player/PlaybackUrlResolver.h"
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDebug>
#include <QNetworkReply>
#include <QUrl>
#include <QSlider>
#include <QScreen>
#include <QApplication>
#include <QElapsedTimer>
#include <QDateTime>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QFileDialog>
#include <QClipboard>
#include <QDir>
#include <QSettings>
#include <utility>

VideoPlayerPage::VideoPlayerPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::VideoPlayerPage)
    , m_mpvWidget(nullptr)
    , m_netManager(new QNetworkAccessManager(this))
    , m_historyManager(nullptr)
    , m_currentEpisodeIndex(0)
    , m_currentSeconds(0)
    , m_totalSeconds(0)
    , m_volumeSlider(nullptr)
    , m_volumePopup(nullptr)
    , m_volumeHideTimer(nullptr)
    , m_savedVolume(100)
    , m_volumeState(0)
    , m_isPlaying(false)
    , m_isFullscreen(false)
    , m_bufferingOverlay(nullptr)
    , m_bufferingLabel(nullptr)
    , m_spinnerLabel(nullptr)
    , m_bufferingTimer(nullptr)
    , m_spinnerAnim(nullptr)
    , m_bufferingStartTime(0)
    , m_seekPending(false)
    , m_seekTargetPos(0.0)
    , m_originalPlayerLayout(nullptr)
    , m_sidebar(nullptr)
    , m_sidebarAnim(nullptr)
    , m_sidebarVisible(false)
    , m_episodeGridContainer(nullptr)
    , m_episodesReversed(false)
    , m_currentSourceIndex(0)
    , m_pipWindow(nullptr)
    , m_pipPinButton(nullptr)
    , m_pipPinned(true)
    , m_rotationAngle(0)
    , m_playbackSpeed(1.0)
    , m_progressSaveTimer(nullptr)
    , m_resumePositionSec(0)
    , m_resumeEpisodeIndex(-1)
    , m_isMpvBuffering(false)
    , m_isMpvSeeking(false)
{
    qDebug() << "[VPP] setupUi...";
    ui->setupUi(this);
    setupPlaybackTools();
    
    // 进度保存定时器 - 每10秒自动保存播放进度
    m_progressSaveTimer = new QTimer(this);
    m_progressSaveTimer->setInterval(10000);
    connect(m_progressSaveTimer, &QTimer::timeout, this, &VideoPlayerPage::saveCurrentProgress);
    
    qDebug() << "[VPP] hide infoWidget...";
    // 隐藏 infoWidget（其中的控件会被移入侧边栏）
    ui->infoWidget->hide();
    
    // 延迟创建 MpvWidget，避免在隐藏状态下初始化 GPU 上下文导致崩溃
    // MpvWidget 会在 ensureMpvWidget() 中首次需要时创建
    m_originalPlayerLayout = qobject_cast<QVBoxLayout*>(ui->playerWidget->layout());
    qDebug() << "[VPP] deferred MpvWidget creation";
    
    // === UI优化：播放/暂停按钮加大加粗 ===
    ui->playPauseButton->setMinimumSize(44, 44);
    ui->playPauseButton->setMaximumSize(44, 44);
    ui->playPauseButton->setStyleSheet(
        "QPushButton { background: #00ccff; color: white; font-size: 20px; "
        "border: none; border-radius: 22px; } "
        "QPushButton:hover { background: #00ddff; }"
    );
    
    // 音量弹出面板（垂直滑块 + 数值，悬浮在音量按钮上方）
    m_volumePopup = new QWidget(this);
    m_volumePopup->setFixedSize(40, 140);
    m_volumePopup->setStyleSheet(
        "QWidget { background: rgba(20,20,20,0.95); border: 1px solid #333; border-radius: 8px; }"
    );
    m_volumePopup->hide();
    
    auto* popupLayout = new QVBoxLayout(m_volumePopup);
    popupLayout->setContentsMargins(6, 8, 6, 8);
    popupLayout->setSpacing(4);
    
    auto* volLabel = new QLabel("100", m_volumePopup);
    volLabel->setObjectName("volLabel");
    volLabel->setAlignment(Qt::AlignCenter);
    volLabel->setStyleSheet("QLabel { color: #00ccff; font-size: 11px; font-weight: bold; background: transparent; border: none; }");
    popupLayout->addWidget(volLabel);
    
    m_volumeSlider = new QSlider(Qt::Vertical, m_volumePopup);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(100);
    m_volumeSlider->setFixedHeight(100);
    m_volumeSlider->setStyleSheet(
        "QSlider::groove:vertical { background: #333; width: 4px; border-radius: 2px; }"
        "QSlider::handle:vertical { background: #00ccff; height: 12px; margin: 0 -4px; border-radius: 6px; }"
        "QSlider::handle:vertical:hover { background: #00ffff; }"
        "QSlider::sub-page:vertical { background: #333; border-radius: 2px; }"
        "QSlider::add-page:vertical { background: #00ccff; border-radius: 2px; }"
    );
    popupLayout->addWidget(m_volumeSlider, 0, Qt::AlignHCenter);
    
    // 音量数值跟随滑块更新
    connect(m_volumeSlider, &QSlider::valueChanged, this, [this, volLabel](int val) {
        volLabel->setText(QString::number(val));
        if (m_mpvWidget) {
            m_mpvWidget->setVolume(val);
            ui->volumeButton->setText(val == 0 ? "🔇" : "🔊");
            emit volumeChanged(val);
        }
    });
    
    // 音量弹出面板自动隐藏定时器
    m_volumeHideTimer = new QTimer(this);
    m_volumeHideTimer->setSingleShot(true);
    m_volumeHideTimer->setInterval(2000);
    connect(m_volumeHideTimer, &QTimer::timeout, this, [this]() {
        m_volumePopup->hide();
        m_volumeState = 0;
    });
    createSidebar();
    setupPlaybackOverlay();
    
    // === 创建缓冲加载覆盖层（parent 先设为 playerWidget，ensureMpvWidget 中再调整） ===
    m_bufferingOverlay = new QWidget(ui->playerWidget);
    m_bufferingOverlay->setStyleSheet("background: rgba(0, 0, 0, 0.75); border-radius: 12px;");
    m_bufferingOverlay->hide();
    
    auto* overlayLayout = new QVBoxLayout(m_bufferingOverlay);
    overlayLayout->setAlignment(Qt::AlignCenter);
    overlayLayout->setSpacing(10);
    
    // 旋转动画 spinner — 用 Unicode 字符 + 定时旋转
    m_spinnerLabel = new QLabel("⟳", m_bufferingOverlay);
    m_spinnerLabel->setFixedSize(56, 56);
    m_spinnerLabel->setAlignment(Qt::AlignCenter);
    m_spinnerLabel->setStyleSheet(
        "QLabel { color: #00ccff; font-size: 40px; background: transparent; }"
    );
    overlayLayout->addWidget(m_spinnerLabel, 0, Qt::AlignCenter);
    
    m_bufferingLabel = new QLabel("缓冲中...", m_bufferingOverlay);
    m_bufferingLabel->setStyleSheet("color: white; font-size: 14px; background: transparent;");
    m_bufferingLabel->setAlignment(Qt::AlignCenter);
    overlayLayout->addWidget(m_bufferingLabel, 0, Qt::AlignCenter);
    
    m_bufferingTimer = new QTimer(this);
    connect(m_bufferingTimer, &QTimer::timeout, this, &VideoPlayerPage::updateBufferingSpeed);
    
    // 进度条支持点击跳转
    ui->progressSlider->installEventFilter(this);
    
    // 接受键盘事件
    setFocusPolicy(Qt::StrongFocus);
    
    setupConnections();
    updateTimeDisplay();
    qDebug() << "VideoPlayerPage created (with mpv)";
}

VideoPlayerPage::~VideoPlayerPage()
{
    delete ui;
}

void VideoPlayerPage::ensureMpvWidget()
{
    if (m_mpvWidget) return; // 已创建
    
    qDebug() << "[VPP] creating MpvWidget (lazy)...";
    m_mpvWidget = new MpvWidget(this);
    m_mpvWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    
    if (m_originalPlayerLayout) {
        ui->videoPlayer->hide();
        m_originalPlayerLayout->insertWidget(0, m_mpvWidget, 1);
    }
    
    // 覆盖层保持在 playerWidget 上（不要挂到 OpenGL widget 上，否则不可见）
    if (m_bufferingOverlay) {
        m_bufferingOverlay->setParent(ui->playerWidget);
        m_bufferingOverlay->raise();
    }
    
    // 安装事件过滤器：双击全屏 + 滚轮音量
    m_mpvWidget->installEventFilter(this);
    
    // 连接 MpvWidget 信号
    connect(m_mpvWidget, &MpvWidget::durationChanged, this, [this](double dur) {
        m_totalSeconds = static_cast<int>(dur);
        ui->progressSlider->setMaximum(m_totalSeconds);
        updateTimeDisplay();
        
        // 恢复上次播放位置
        if (m_mediaLoaded && m_totalSeconds > 0 && m_resumePositionSec > 0) {
            const int resume = std::exchange(m_resumePositionSec, 0);
            if (resume < m_totalSeconds) m_mpvWidget->seek(resume);
        }
    });
    connect(m_mpvWidget, &MpvWidget::positionChanged, this, [this](double pos) {
        if (!m_mediaLoaded) return;
        if (!ui->progressSlider->isSliderDown()) {
            m_currentSeconds = static_cast<int>(pos);
            ui->progressSlider->setValue(m_currentSeconds);
            updateTimeDisplay();
        }
        if (m_seekPending && !m_isMpvBuffering && !m_isMpvSeeking) {
            qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_bufferingStartTime;
            if (elapsed > 800) {
                qDebug() << "[OVERLAY] positionChanged 隐藏: pos=" << pos << "target=" << m_seekTargetPos << "elapsed=" << elapsed;
                m_seekPending = false;
                hideBufferingOverlay();
            }
        }
        handlePlaybackPosition(pos);
    });
    connect(m_mpvWidget, &MpvWidget::playStateChanged, this, [this](bool playing) {
        m_isPlaying = playing;
        ui->playPauseButton->setText(playing ? "⏸" : "▶");
        if (m_mediaLoaded) ui->playStatus->setText(!playing ? tr("已暂停")
            : (m_playingOffline ? tr("本地缓存") : tr("正在播放")));
        if (playing) {
            m_progressSaveTimer->start();
        } else {
            m_progressSaveTimer->stop();
            saveCurrentProgress();  // 暂停时立即保存
        }
        emit playStateChanged(playing);
    });
    connect(m_mpvWidget, &MpvWidget::bufferingChanged, this, [this](bool buffering) {
        m_isMpvBuffering = buffering;
        qDebug() << "[VPP] bufferingChanged:" << buffering << "seeking=" << m_isMpvSeeking;
        if (buffering) {
            m_seekPending = true;
            showBufferingOverlay();
        } else if (!m_isMpvSeeking) {
            qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_bufferingStartTime;
            if (elapsed > 800) {
                qDebug() << "[OVERLAY] bufferingChanged(false) 隐藏, elapsed=" << elapsed;
                hideBufferingOverlay();
            }
        }
    });
    connect(m_mpvWidget, &MpvWidget::seekingChanged, this, [this](bool seeking) {
        m_isMpvSeeking = seeking;
        qDebug() << "[VPP] seekingChanged:" << seeking << "buffering=" << m_isMpvBuffering;
        if (seeking) {
            showBufferingOverlay();
        } else if (!m_isMpvBuffering) {
            // seeking结束且不在缓冲，延迟隐藏
            QTimer::singleShot(500, this, [this]() {
                if (!m_isMpvSeeking && !m_isMpvBuffering) {
                    m_seekPending = false;
                    hideBufferingOverlay();
                }
            });
        }
    });
    connect(m_mpvWidget, &MpvWidget::errorOccurred, this, &VideoPlayerPage::playbackFailed);
    connect(m_mpvWidget, &MpvWidget::mediaLoaded, this, [this]() {
        m_mediaLoaded = true;
        if (m_totalSeconds > 0 && m_resumePositionSec > 0) {
            const int resume = std::exchange(m_resumePositionSec, 0);
            if (resume < m_totalSeconds) m_mpvWidget->seek(resume);
        }
        applyPlaybackPreferences();
        ui->playStatus->setText(m_playingOffline ? tr("本地缓存") : tr("正在播放"));
        // mediaLoaded不应该在seek期间隐藏 overlay
        if (!m_seekPending && !m_isMpvBuffering) {
            hideBufferingOverlay();
        }
    });
    connect(m_mpvWidget, &MpvWidget::mediaEnded, this, &VideoPlayerPage::advanceEpisode);
    connect(m_mpvWidget, &MpvWidget::cacheSpeedChanged, this, [this](double bytesPerSec) {
        if (m_bufferingOverlay && m_bufferingOverlay->isVisible() && m_bufferingLabel) {
            QString speedStr;
            if (bytesPerSec >= 1024 * 1024) {
                speedStr = QString("%1 MB/s").arg(bytesPerSec / (1024 * 1024), 0, 'f', 1);
            } else if (bytesPerSec >= 1024) {
                speedStr = QString("%1 KB/s").arg(bytesPerSec / 1024, 0, 'f', 0);
            } else if (bytesPerSec > 0) {
                speedStr = QString("%1 B/s").arg(bytesPerSec, 0, 'f', 0);
            } else {
                speedStr = "等待数据...";
            }
            m_bufferingLabel->setText(QString("缓冲中... %1").arg(speedStr));
        }
    });
    
    qDebug() << "[VPP] MpvWidget created and connected";
}

void VideoPlayerPage::setHistoryManager(HistoryManager* manager)
{
    m_historyManager = manager;
}

void VideoPlayerPage::setVideoInfo(const models::VideoItem& video)
{
    ensureMpvWidget();
    m_currentVideo = video;
    m_autoCache = QSettings().value(showSettingsGroup() + "autoCache", false).toBool();
    m_lastAutoAnchor = -1;
    m_currentSourceIndex = 0;
    m_currentSeconds = m_totalSeconds = 0;
    ui->progressSlider->setMaximum(0);
    updateTimeDisplay();
    m_mediaLoaded = false;
    m_mpvWidget->stop();
    ui->pageTitle->setText(video.getTitle());
    
    // 确定当前集数索引
    QString playUrl = video.getPlayUrl();
    QStringList episodes = video.getEpisodeUrls();
    
    if (m_resumeEpisodeIndex >= 0 && m_resumeEpisodeIndex < episodes.size()) {
        // 从历史记录恢复时使用保存的集数索引
        m_currentEpisodeIndex = m_resumeEpisodeIndex;
        playUrl = episodes.at(m_currentEpisodeIndex);
    } else {
        m_resumePositionSec = 0;
        // 根据 playUrl 在 episodeUrls 中的位置确定
        m_currentEpisodeIndex = 0;
        for (int i = 0; i < episodes.size(); ++i) {
            if (episodes[i] == playUrl) {
                m_currentEpisodeIndex = i;
                break;
            }
        }
    }
    
    m_resumeEpisodeIndex = -1;
    m_currentVideo.setPlayUrl(playUrl);
    resolvePlayUrl(playUrl);
    
    // 更新集数信息和按钮状态
    updateEpisodeUI();
    
}

void VideoPlayerPage::saveCurrentProgress()
{
    if (!m_mediaLoaded || !m_historyManager || m_currentVideo.getTitle().isEmpty()) return;
    if (m_currentSeconds <= 0 || m_resumePositionSec > 0) return;
    
    QStringList episodes = m_currentVideo.getEpisodeUrls();
    m_historyManager->addHistory(
        m_currentVideo.getTitle(),
        QString("第%1集").arg(m_currentEpisodeIndex + 1),
        qMax(1, episodes.size()),
        static_cast<qint64>(m_currentSeconds) * 1000,  // 转换为毫秒
        static_cast<qint64>(m_totalSeconds) * 1000,     // 转换为毫秒
        m_currentVideo.getSourceName(),
        m_currentVideo.getCoverImageUrl(),
        m_currentEpisodeIndex,
        m_currentVideo.getId()
    );
    qDebug() << "[VPP] 保存播放进度:" << m_currentSeconds << "/" << m_totalSeconds;
}

void VideoPlayerPage::setResumePosition(int episodeIndex, int positionSec)
{
    m_resumeEpisodeIndex = episodeIndex;
    m_resumePositionSec = positionSec;
    qDebug() << "[VPP] 设置恢复位置: 第" << (episodeIndex + 1) << "集, 位置:" << positionSec << "秒";
}

void VideoPlayerPage::setCurrentTime(int seconds)
{
    m_currentSeconds = seconds;
    ui->progressSlider->setValue(seconds);
    updateTimeDisplay();
}

void VideoPlayerPage::setTotalTime(int seconds)
{
    m_totalSeconds = seconds;
    ui->progressSlider->setMaximum(seconds);
    updateTimeDisplay();
}

void VideoPlayerPage::setupConnections()
{
    connect(ui->backButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onBackButtonClicked);
    connect(ui->sidebarToggleButton, &QPushButton::clicked,
            this, &VideoPlayerPage::toggleSidebar);
    connect(ui->playPauseButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onPlayPauseButtonClicked);
    connect(ui->volumeButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onVolumeButtonClicked);
    connect(ui->fullscreenButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onFullscreenButtonClicked);
    connect(ui->nextEpisodeButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onNextEpisodeButtonClicked);
    connect(ui->prevEpisodeButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onPrevEpisodeButtonClicked);
    connect(ui->autoplayCheckbox, &QCheckBox::checkStateChanged,
            this, &VideoPlayerPage::onAutoplayChanged);
    connect(ui->switchResourceButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onSwitchResourceButtonClicked);
    connect(ui->reverseOrderButton, &QPushButton::clicked,
            this, &VideoPlayerPage::onReverseOrderClicked);
    connect(ui->shareButton, &QPushButton::clicked, 
            this, &VideoPlayerPage::onShareButtonClicked);
    connect(ui->progressSlider, &QSlider::sliderMoved, 
            this, &VideoPlayerPage::onProgressSliderMoved);
    connect(ui->screenshotButton, &QPushButton::clicked,
            this, &VideoPlayerPage::onScreenshotButtonClicked);
    connect(ui->pipButton, &QPushButton::clicked,
            this, &VideoPlayerPage::onPipButtonClicked);
    connect(ui->rotateButton, &QPushButton::clicked,
            this, &VideoPlayerPage::onRotateButtonClicked);
    connect(ui->settingsButton, &QPushButton::clicked,
            this, &VideoPlayerPage::onSettingsButtonClicked);
    
}

void VideoPlayerPage::updateTimeDisplay()
{
    ui->currentTime->setText(formatTime(m_currentSeconds));
    ui->totalTime->setText(formatTime(m_totalSeconds));
    if (!m_overlaySeek->isSliderDown()) {
        m_overlaySeek->setMaximum(m_totalSeconds);
        m_overlaySeek->setValue(m_currentSeconds);
        updateOverlayTime(m_currentSeconds);
    }
}

QString VideoPlayerPage::formatTime(int seconds)
{
    int hours = seconds / 3600;
    int minutes = (seconds % 3600) / 60;
    int secs = seconds % 60;
    
    if (hours > 0) {
        return QString("%1:%2:%3")
                .arg(hours, 2, 10, QChar('0'))
                .arg(minutes, 2, 10, QChar('0'))
                .arg(secs, 2, 10, QChar('0'));
    } else {
        return QString("%1:%2")
                .arg(minutes, 2, 10, QChar('0'))
                .arg(secs, 2, 10, QChar('0'));
    }
}

void VideoPlayerPage::onBackButtonClicked()
{
    // 保存播放进度后再停止
    saveCurrentProgress();
    m_mediaLoaded = false;
    m_urlResolver->cancel();
    m_sleepTimer->stop();
    if (m_mpvWidget) {
        m_mpvWidget->stop();
    }
    // 如果是全屏状态先退出全屏
    if (m_isFullscreen) {
        onFullscreenButtonClicked();
    }
    emit backButtonClicked();
}

void VideoPlayerPage::onPlayPauseButtonClicked()
{
    if (m_mediaLoaded) m_mpvWidget->togglePause();
    else if (m_mpvWidget) playEpisode(m_currentEpisodeIndex);
}

void VideoPlayerPage::onVolumeButtonClicked()
{
    if (!m_mpvWidget) return;
    
    switch (m_volumeState) {
    case 0: {
        // 显示音量弹出面板
        // 定位到音量按钮上方
        QPoint btnPos = ui->volumeButton->mapTo(this, QPoint(0, 0));
        int popupX = btnPos.x() + (ui->volumeButton->width() - m_volumePopup->width()) / 2;
        int popupY = btnPos.y() - m_volumePopup->height() - 4;
        m_volumePopup->move(popupX, popupY);
        m_volumePopup->show();
        m_volumePopup->raise();
        m_volumeState = 1;
        m_volumeHideTimer->start();
        break;
    }
    case 1: {
        // 静音
        m_savedVolume = m_mpvWidget->volume();
        if (m_savedVolume == 0) m_savedVolume = 100;
        m_mpvWidget->setVolume(0);
        m_volumeSlider->setValue(0);
        ui->volumeButton->setText("🔇");
        m_volumeState = 2;
        m_volumeHideTimer->stop();
        break;
    }
    case 2: {
        // 取消静音并关闭面板
        int restoreVol = (m_savedVolume > 0) ? m_savedVolume : 100;
        m_mpvWidget->setVolume(restoreVol);
        m_volumeSlider->setValue(restoreVol);
        ui->volumeButton->setText("🔊");
        m_volumePopup->hide();
        m_volumeState = 0;
        m_volumeHideTimer->stop();
        break;
    }
    }
    emit volumeChanged(m_mpvWidget->volume());
}


void VideoPlayerPage::onNextEpisodeButtonClicked()
{
    QStringList episodes = m_currentVideo.getEpisodeUrls();
    if (m_currentEpisodeIndex < episodes.size() - 1) {
        playEpisode(m_currentEpisodeIndex + 1);
    }
}

void VideoPlayerPage::onPrevEpisodeButtonClicked()
{
    if (m_currentEpisodeIndex > 0) {
        playEpisode(m_currentEpisodeIndex - 1);
    }
}

void VideoPlayerPage::onAutoplayChanged()
{
    QSettings().setValue("Playback/autoplay", ui->autoplayCheckbox->isChecked());
}

// 从URL推断源名称的辅助函数
static QString guessSourceName(const QString& url) {
    if (url.isEmpty()) return QString();
    QUrl qurl(url);
    QString host = qurl.host();
    if (host.contains("kuaikan")) return "快看资源";
    if (host.contains("1080") || host.contains("wujin")) return "无尽资源";
    if (host.contains("ffzy")) return "非凡资源";
    if (host.contains("bfzy") || host.contains("baofeng")) return "暴风资源";
    if (host.contains("fsou") || host.contains("fangso")) return "方搜资源";
    if (host.contains("wolongzy") || host.contains("wolong")) return "卧龙资源";
    if (host.contains("tianya") || host.contains("tyziy")) return "天涯资源";
    if (host.contains("ruyi") || host.contains("ryziy")) return "如意资源";
    if (host.contains("xmcat") || host.contains("xiaomao")) return "小猫咪资源";
    if (host.contains("360") || host.contains("sanliuling")) return "360资源";
    if (host.contains("iqiyi")) return "iqiyi资源";
    if (host.contains("dytt") || host.contains("dianying")) return "电影天堂资源";
    if (host.contains("heimuer") || host.contains("hmr")) return "黑木耳";
    if (host.contains("douban")) return "豆瓣资源";
    QString body = host.section('.', -2, -2);
    return body.isEmpty() ? QString() : body;
}

void VideoPlayerPage::onSwitchResourceButtonClicked()
{
    // 如果弹窗已打开，关闭它
    if (m_sourcePopup) {
        m_sourcePopup->close();
        m_sourcePopup->deleteLater();
        m_sourcePopup = nullptr;
        return;
    }
    
    QString rawUrl = m_currentVideo.getRawPlayUrl();
    if (rawUrl.isEmpty()) {
        qDebug() << "无原始播放URL，无法切换源";
        return;
    }
    
    QStringList sources = rawUrl.split("$$$");
    if (sources.size() <= 1) {
        ui->switchResourceButton->setText("仅1个源");
        QTimer::singleShot(1500, this, [this]() {
            ui->switchResourceButton->setText("切换资源");
        });
        return;
    }
    
    // 收集源信息
    struct SourceInfo {
        int index;
        QString name;
        int epCount;
        QString firstUrl;
    };
    QList<SourceInfo> sourceInfos;
    
    for (int i = 0; i < sources.size(); ++i) {
        QStringList episodes = sources[i].split("#");
        int epCount = 0;
        QString firstUrl;
        for (const QString& ep : episodes) {
            if (ep.contains("$")) {
                QStringList parts = ep.split("$");
                epCount++;
                if (firstUrl.isEmpty() && parts.size() >= 2)
                    firstUrl = parts[1].trimmed();
            }
        }
        QString sourceName = guessSourceName(firstUrl);
        if (sourceName.isEmpty()) sourceName = QString("源%1").arg(i + 1);
        sourceInfos.append({i, sourceName, epCount, firstUrl});
    }
    
    // 创建自定义弹窗
    m_sourcePopup = new QWidget(this);
    m_sourcePopup->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    m_sourcePopup->setAttribute(Qt::WA_DeleteOnClose);
    m_sourcePopup->setStyleSheet(
        "QWidget#sourcePopup { background: #1a1a1a; border: 1px solid #333; border-radius: 8px; }"
    );
    m_sourcePopup->setObjectName("sourcePopup");
    connect(m_sourcePopup, &QWidget::destroyed, this, [this]() { m_sourcePopup = nullptr; });
    
    auto* popupLayout = new QVBoxLayout(m_sourcePopup);
    popupLayout->setContentsMargins(8, 8, 8, 8);
    popupLayout->setSpacing(0);
    
    // 标题
    auto* titleLabel = new QLabel("选择播放源");
    titleLabel->setStyleSheet("QLabel { color: #888; font-size: 11px; padding: 4px 8px 6px; border: none; background: transparent; }");
    popupLayout->addWidget(titleLabel);
    
    // 存储每行的速度标签，方便后续更新
    QList<QLabel*> speedLabels;
    
    for (const auto& info : sourceInfos) {
        bool isCurrent = (info.index == m_currentSourceIndex);
        
        auto* row = new QPushButton(m_sourcePopup);
        row->setCursor(Qt::PointingHandCursor);
        row->setFixedHeight(48);
        
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 0, 12, 0);
        rowLayout->setSpacing(8);
        
        // 当前源标记
        auto* marker = new QLabel(isCurrent ? "▶" : "  ");
        marker->setFixedWidth(18);
        marker->setStyleSheet(QString("QLabel { color: %1; font-size: 12px; border: none; background: transparent; }")
            .arg(isCurrent ? "#00ccff" : "transparent"));
        rowLayout->addWidget(marker);
        
        // 源名称
        auto* nameLabel = new QLabel(info.name);
        nameLabel->setStyleSheet(QString("QLabel { color: %1; font-size: 13px; font-weight: %2; border: none; background: transparent; }")
            .arg(isCurrent ? "#00ccff" : "#e0e0e0")
            .arg(isCurrent ? "bold" : "normal"));
        rowLayout->addWidget(nameLabel);
        
        // 集数
        auto* epLabel = new QLabel(QString("%1集").arg(info.epCount));
        epLabel->setStyleSheet("QLabel { color: #666; font-size: 11px; border: none; background: transparent; }");
        rowLayout->addWidget(epLabel);
        
        rowLayout->addStretch();
        
        // 速度标签（初始显示测速中...）
        auto* speedLabel = new QLabel("测速中...");
        speedLabel->setObjectName(QString("speed_%1").arg(info.index));
        speedLabel->setStyleSheet("QLabel { color: #888; font-size: 11px; border: none; background: transparent; }");
        speedLabel->setMinimumWidth(70);
        speedLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rowLayout->addWidget(speedLabel);
        speedLabels.append(speedLabel);
        
        // 行按钮样式
        row->setStyleSheet(
            QString("QPushButton { background: %1; border: none; border-bottom: 1px solid #252525; border-radius: 0; text-align: left; }"
                    "QPushButton:hover { background: #252525; }")
            .arg(isCurrent ? "#1c2a30" : "transparent"));
        
        int idx = info.index;
        connect(row, &QPushButton::clicked, this, [this, idx]() {
            if (m_sourcePopup) {
                m_sourcePopup->close();
            }
            switchToSource(idx);
        });
        
        popupLayout->addWidget(row);
    }
    
    m_sourcePopup->setFixedWidth(320);
    m_sourcePopup->adjustSize();
    QPoint btnPos = ui->switchResourceButton->mapToGlobal(QPoint(0, 0));
    int popupH = m_sourcePopup->sizeHint().height();
    const QRect area = window()->screen()->availableGeometry();
    int y = btnPos.y() - popupH - 4;
    if (y < area.top()) y = btnPos.y() + ui->switchResourceButton->height() + 4;
    m_sourcePopup->move(qBound(area.left(), btnPos.x(), area.right() - 319),
                        qBound(area.top(), y, qMax(area.top(), area.bottom() - popupH + 1)));
    m_sourcePopup->show();
    
    // 立即开始测速
    for (int i = 0; i < sourceInfos.size(); ++i) {
        const auto& info = sourceInfos[i];
        if (info.firstUrl.isEmpty()) {
            if (i < speedLabels.size()) {
                speedLabels[i]->setText("无URL");
                speedLabels[i]->setStyleSheet("QLabel { color: #555; font-size: 11px; border: none; background: transparent; }");
            }
            continue;
        }
        
        QNetworkRequest req(QUrl(info.firstUrl));
        req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        qint64 startMs = QDateTime::currentMSecsSinceEpoch();
        QNetworkReply* reply = m_netManager->get(req);
        
        QLabel* label = speedLabels[i];
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        connect(reply, &QNetworkReply::finished, label, [reply, startMs, label]() {
            qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - startMs;
            if (reply->error() != QNetworkReply::NoError) {
                label->setText("❌ 超时");
                label->setStyleSheet("QLabel { color: #ff4444; font-size: 11px; border: none; background: transparent; }");
            } else if (elapsed < 300) {
                label->setText(QString("⚡ %1ms").arg(elapsed));
                label->setStyleSheet("QLabel { color: #00ff88; font-size: 11px; font-weight: bold; border: none; background: transparent; }");
            } else if (elapsed < 800) {
                label->setText(QString("✓ %1ms").arg(elapsed));
                label->setStyleSheet("QLabel { color: #00ccff; font-size: 11px; border: none; background: transparent; }");
            } else if (elapsed < 2000) {
                label->setText(QString("● %1ms").arg(elapsed));
                label->setStyleSheet("QLabel { color: #ffaa00; font-size: 11px; border: none; background: transparent; }");
            } else {
                label->setText(QString("▲ %1ms").arg(elapsed));
                label->setStyleSheet("QLabel { color: #ff6644; font-size: 11px; border: none; background: transparent; }");
            }
        });
        // 5秒超时
        QTimer::singleShot(5000, reply, [reply]() {
            if (reply->isRunning()) reply->abort();
        });
    }
}

void VideoPlayerPage::onShareButtonClicked()
{
    // 复制当前播放URL到剪贴板
    QString url = m_currentVideo.getPlayUrl();
    if (!url.isEmpty()) {
        QApplication::clipboard()->setText(url);
        ui->shareButton->setText("✓");
        QTimer::singleShot(1500, this, [this]() {
            ui->shareButton->setText("🔗");
        });
    }
}


void VideoPlayerPage::onScreenshotButtonClicked()
{
    if (!m_mediaLoaded || !m_mpvWidget->getMpvHandle()) return;
    
    // 使用 mpv 的 screenshot 命令截图
    QString savePath = QFileDialog::getSaveFileName(this, "保存截图",
        QDir::homePath() + "/screenshot.png", "图片 (*.png *.jpg)");
    if (savePath.isEmpty()) return;
    
    // mpv screenshot-to-file 命令
    QByteArray pathBytes = savePath.toUtf8();
    const char *cmd[] = {"screenshot-to-file", pathBytes.constData(), "video", nullptr};
    if (mpv_command(m_mpvWidget->getMpvHandle(), cmd) < 0) {
        ui->playStatus->setText(tr("截图失败，文件未保存"));
        return;
    }
    
    ui->screenshotButton->setText("✓");
    QTimer::singleShot(1500, this, [this]() {
        ui->screenshotButton->setText("📷");
    });
}

void VideoPlayerPage::exitPipMode()
{
    QWidget* topLevel = window();
    if (!topLevel || !m_pipWindow) return;
    
    m_pipPointerTimer.stop();
    m_pipEyeButton->setChecked(false);
    m_pipEyeButton->hide();
    m_videoTitle->hide();
    m_playbackBar->hide();
    m_dragStartGeometry = {};
    m_mpvWidget->setMouseTracking(false);
    m_mpvWidget->unsetCursor();
    topLevel->removeEventFilter(this);
    
    topLevel->setWindowState(Qt::WindowNoState);
    topLevel->setWindowFlags(m_pipSavedFlags);
    topLevel->setWindowTitle(m_pipSavedTitle);
    topLevel->setMinimumSize(m_pipSavedMinSize);
    topLevel->resize(m_pipSavedGeometry.size());
    topLevel->move(m_pipSavedGeometry.topLeft());
    if (m_wasMaximized) topLevel->showMaximized();
    else topLevel->showNormal();
    
    m_pipWindow = nullptr;
    emit pipControlsVisible(true);
    m_pipPinButton->hide();
    ui->pipButton->setText("⧉");
    m_sidebar->show();
    if (auto* mpv = m_mpvWidget->getMpvHandle()) mpv_set_property_string(mpv, "osd-level", "1");
    ui->headerWidget->show();
    ui->controlsWidget->show();
    
    this->setGeometry(0, 0, topLevel->width(), topLevel->height());
}

void VideoPlayerPage::onPipButtonClicked()
{
    QWidget* topLevel = window();
    if (m_pipWindow) {
        exitPipMode();
    } else {
        QScreen* screen = topLevel->screen();
        m_wasMaximized = topLevel->isMaximized();
        m_pipSavedGeometry = m_wasMaximized ? topLevel->normalGeometry() : topLevel->geometry();
        if (m_wasMaximized) topLevel->showNormal();
        m_pipSavedFlags = topLevel->windowFlags();
        m_pipSavedMinSize = topLevel->minimumSize();
        m_pipSavedTitle = topLevel->windowTitle();
        m_pipWindow = topLevel;
        m_pipPinned = true;
        if (m_sidebarVisible) toggleSidebar();
        m_sidebar->hide();
        m_volumePopup->hide();
        if (auto* mpv = m_mpvWidget->getMpvHandle()) mpv_set_property_string(mpv, "osd-level", "0");
        
        ui->headerWidget->hide();
        ui->controlsWidget->hide();
        
        m_mpvWidget->setMouseTracking(true);
        topLevel->setMinimumSize(200, 120);
        topLevel->setWindowFlags(Qt::Window | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
        topLevel->setWindowTitle("画中画 - " + m_currentVideo.getTitle());
        topLevel->resize(400, 225);
        
        topLevel->installEventFilter(this);
        
        if (screen) {
            topLevel->setScreen(screen);
            QRect screenGeo = screen->availableGeometry();
            topLevel->move(screenGeo.right() - 420, screenGeo.bottom() - 245);
        }
        topLevel->show();
        
        this->setGeometry(0, 0, topLevel->width(), topLevel->height());
        
        if (!m_pipPinButton) {
            setupPipEye();
            m_pipPinButton = new QPushButton(this);
            m_pipPinButton->setFixedSize(32, 32);
            connect(m_pipPinButton, &QPushButton::clicked, this, [this]() {
                QWidget* top = window();
                if (!top || !m_pipWindow) return;
                m_pipPinned = !m_pipPinned;
                // 保存当前位置和大小
                QRect savedGeo = top->geometry();
                if (m_pipPinned) {
                    top->setWindowFlags(top->windowFlags() | Qt::WindowStaysOnTopHint);
                    m_pipPinButton->setText("📌");
                    m_pipPinButton->setStyleSheet(
                        "QPushButton { background: rgba(0,0,0,0.6); color: #00ccff; "
                        "border: 1px solid #00ccff; border-radius: 16px; font-size: 16px; }"
                        "QPushButton:hover { background: rgba(0,204,255,0.3); }"
                    );
                    m_pipPinButton->setToolTip("已置顶（点击取消）");
                } else {
                    top->setWindowFlags(top->windowFlags() & ~Qt::WindowStaysOnTopHint);
                    m_pipPinButton->setText("◇");
                    m_pipPinButton->setStyleSheet(
                        "QPushButton { background: rgba(0,0,0,0.6); color: #666; "
                        "border: 1px solid #666; border-radius: 16px; font-size: 16px; }"
                        "QPushButton:hover { background: rgba(100,100,100,0.3); }"
                    );
                    m_pipPinButton->setToolTip("未置顶（点击置顶）");
                }
                // 恢复位置和大小后再show
                top->setGeometry(savedGeo);
                top->show();
                // 确保 VideoPlayerPage 和 pin 按钮仍然可见
                this->setGeometry(0, 0, top->width(), top->height());
                positionPipButtons();
                m_pipPinButton->show();
            });
        }
        m_pipPinButton->setText("📌");
        m_pipPinButton->setStyleSheet(
            "QPushButton { background: rgba(0,0,0,0.6); color: #00ccff; "
            "border: 1px solid #00ccff; border-radius: 16px; font-size: 16px; }"
            "QPushButton:hover { background: rgba(0,204,255,0.3); }"
        );
        m_pipPinButton->setToolTip("已置顶（点击取消）");
        positionPipButtons();
        m_pipStillTicks = 0;
        updatePipControls(false);
        m_pipPointerTimer.start();
        ui->pipButton->setText("⊠");
    }
}

void VideoPlayerPage::onRotateButtonClicked()
{
    if (!m_mpvWidget) return;
    
    m_rotationAngle = (m_rotationAngle + 90) % 360;
    QByteArray angleStr = QString::number(m_rotationAngle).toUtf8();
    mpv_set_property_string(m_mpvWidget->getMpvHandle(), "video-rotate", angleStr.constData());
    qDebug() << "旋转角度:" << m_rotationAngle;
}

void VideoPlayerPage::onProgressSliderMoved(int value)
{
    m_currentSeconds = value;
    updateTimeDisplay();
    if (m_mpvWidget) {
        m_seekPending = true;
        m_seekTargetPos = static_cast<double>(value);
        m_mpvWidget->seek(m_seekTargetPos);
        showBufferingOverlay();
    }
}

void VideoPlayerPage::playEpisode(int index, bool preferOffline)
{
    QStringList episodes = m_currentVideo.getEpisodeUrls();
    if (index < 0 || index >= episodes.size()) return;
    
    saveCurrentProgress();
    if (index != m_currentEpisodeIndex) m_resumePositionSec = 0;
    m_mediaLoaded = false;
    m_currentEpisodeIndex = index;
    QString episodeUrl = episodes[index];
    
    // 停止当前播放
    if (m_mpvWidget) {
        m_mpvWidget->stop();
    }
    
    // 重置进度
    m_currentSeconds = 0;
    m_totalSeconds = 0;
    ui->progressSlider->setValue(0);
    ui->progressSlider->setMaximum(0);
    updateTimeDisplay();
    
    // 更新 UI
    updateEpisodeUI();
    ui->playStatus->setText("正在解析播放地址...");
    
    // 更新当前视频的 playUrl
    m_currentVideo.setPlayUrl(episodeUrl);
    
    // 解析并播放
    resolvePlayUrl(episodeUrl, preferOffline);
}

// === 缓冲加载覆盖层 ===
void VideoPlayerPage::showBufferingOverlay()
{
    if (!m_bufferingOverlay || !m_mpvWidget || m_pipWindow) return;
    // 覆盖层居中显示在视频区域（overlay挂在playerWidget/fullscreenWindow上，不在mpvWidget上）
    int overlayW = 220, overlayH = 120;
    QPoint mpvPos = m_mpvWidget->mapTo(m_bufferingOverlay->parentWidget(), QPoint(0, 0));
    int x = mpvPos.x() + (m_mpvWidget->width() - overlayW) / 2;
    int y = mpvPos.y() + (m_mpvWidget->height() - overlayH) / 2;
    m_bufferingOverlay->setGeometry(x, y, overlayW, overlayH);
    m_bufferingOverlay->raise();
    m_bufferingOverlay->show();
    
    m_bufferingLabel->setText("加载中...");
    m_bufferingStartTime = QDateTime::currentMSecsSinceEpoch();
    
    // 启动定时器：旋转动画 + 缓冲信息更新
    if (!m_bufferingTimer->isActive()) {
        m_bufferingTimer->start(200); // 200ms 更新一次旋转
    }
}

void VideoPlayerPage::hideBufferingOverlay()
{
    if (!m_bufferingOverlay) return;
    m_bufferingOverlay->hide();
    m_seekPending = false;
    if (m_bufferingTimer && m_bufferingTimer->isActive()) {
        m_bufferingTimer->stop();
    }
}

void VideoPlayerPage::updateBufferingSpeed()
{
    if (!m_mpvWidget || !m_bufferingOverlay || !m_bufferingOverlay->isVisible()) {
        return;
    }
    
    // 旋转 spinner 动画（用不同的 Unicode 旋转符号循环）
    static int spinFrame = 0;
    static const QString spinChars[] = {"◐", "◓", "◑", "◒"};
    if (m_spinnerLabel) {
        m_spinnerLabel->setText(spinChars[spinFrame % 4]);
        spinFrame++;
    }
    
    // 更新居中位置（视频区域可能 resize）
    int overlayW = 220, overlayH = 120;
    QPoint mpvPos = m_mpvWidget->mapTo(m_bufferingOverlay->parentWidget(), QPoint(0, 0));
    int x = mpvPos.x() + (m_mpvWidget->width() - overlayW) / 2;
    int y = mpvPos.y() + (m_mpvWidget->height() - overlayH) / 2;
    m_bufferingOverlay->setGeometry(x, y, overlayW, overlayH);
    
    // 显示已等待时长
    qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_bufferingStartTime;
    double elapsedSec = elapsed / 1000.0;
    
    // 只在没有网速数据时显示等待时长（cacheSpeedChanged 设置的文本包含 B/s）
    QString curText = m_bufferingLabel->text();
    if (!curText.contains("B/s")) {
        m_bufferingLabel->setText(QString("加载中... %1s").arg(elapsedSec, 0, 'f', 1));
    }
    
    // 只有当不再 seek pending 且 mpv 不在缓冲/seeking，且已超过最小显示时间时才隐藏
    if (!m_seekPending && !m_isMpvBuffering && !m_isMpvSeeking && elapsed > 800) {
        hideBufferingOverlay();
        return;
    }
    
    // 超时60秒自动隐藏
    if (elapsed > 60000) {
        hideBufferingOverlay();
    }
}

// === 键盘快捷键 ===
void VideoPlayerPage::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Escape:
        if (m_isFullscreen) onFullscreenButtonClicked();
        else if (m_pipWindow && m_pipWindow->isMaximized()) m_pipWindow->showNormal();
        else if (m_pipWindow) exitPipMode();
        break;
    case Qt::Key_Space:
        // 空格 播放/暂停
        onPlayPauseButtonClicked();
        break;
    case Qt::Key_F:
        // F 键切换全屏
        onFullscreenButtonClicked();
        break;
    case Qt::Key_Left:
        // 左箭头 快退5秒
        if (m_mpvWidget) {
            double step = (event->modifiers() & Qt::ControlModifier) ? 30.0 : 5.0;
            m_seekPending = true;
            m_seekTargetPos = qMax(0.0, m_mpvWidget->position() - step);
            m_mpvWidget->seekRelative(-step);
            showBufferingOverlay();
        }
        break;
    case Qt::Key_Right:
        // 右箭头 快进5秒，Ctrl+右箭头 快进30秒
        if (m_mpvWidget) {
            double step = (event->modifiers() & Qt::ControlModifier) ? 30.0 : 5.0;
            m_seekPending = true;
            m_seekTargetPos = m_mpvWidget->position() + step;
            m_mpvWidget->seekRelative(step);
            showBufferingOverlay();
        }
        break;
    case Qt::Key_Up:
        // 上箭头 音量+10
        if (m_mpvWidget && m_volumeSlider) {
            int newVol = qMin(100, m_volumeSlider->value() + 10);
            m_volumeSlider->setValue(newVol);
        }
        break;
    case Qt::Key_Down:
        // 下箭头 音量-10
        if (m_mpvWidget && m_volumeSlider) {
            int newVol = qMax(0, m_volumeSlider->value() - 10);
            m_volumeSlider->setValue(newVol);
        }
        break;
    case Qt::Key_M:
        if (m_pipWindow || m_isFullscreen) m_overlayMute->click();
        else onVolumeButtonClicked();
        break;
    default:
        QWidget::keyPressEvent(event);
        break;
    }
}

bool VideoPlayerPage::eventFilter(QObject *obj, QEvent *event)
{
    // 进度条点击跳转
    if (obj == ui->progressSlider && event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            int max = ui->progressSlider->maximum();
            int min = ui->progressSlider->minimum();
            int sliderWidth = ui->progressSlider->width();
            if (sliderWidth > 0 && max > min) {
                int clickPos = mouseEvent->pos().x();
                int value = min + (max - min) * clickPos / sliderWidth;
                value = qBound(min, value, max);
                ui->progressSlider->setValue(value);
                onProgressSliderMoved(value);
            }
            return true;
        }
    }
    
    if (m_mpvWidget && obj == m_mpvWidget &&
        (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress ||
         event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick))
        return handleVideoMouse(static_cast<QMouseEvent*>(event));
    if (m_pipWindow && obj == m_pipWindow) {
        if (event->type() == QEvent::Close) {
            event->ignore();
            if (m_isFullscreen) onFullscreenButtonClicked();
            else exitPipMode();
            return true;
        }
    }
    
    // 鼠标滚轮调节音量
    if (m_mpvWidget && obj == m_mpvWidget && event->type() == QEvent::Wheel) {
        QWheelEvent *wheelEvent = static_cast<QWheelEvent*>(event);
        int delta = wheelEvent->angleDelta().y();
        if (m_volumeSlider) {
            int newVol = qBound(0, m_volumeSlider->value() + (delta > 0 ? 5 : -5), 100);
            m_volumeSlider->setValue(newVol);
            if (m_pipWindow || m_isFullscreen) {
                m_pipStillTicks = 0;
                return true;
            }
            if (!m_volumePopup->isVisible()) {
                QPoint btnPos = ui->volumeButton->mapTo(this, QPoint(0, 0));
                int popupX = btnPos.x() + (ui->volumeButton->width() - m_volumePopup->width()) / 2;
                int popupY = btnPos.y() - m_volumePopup->height() - 4;
                m_volumePopup->move(popupX, popupY);
                m_volumePopup->show();
                m_volumePopup->raise();
                m_volumeState = 1;
            }
            m_volumeHideTimer->start(); // 重置自动隐藏
        }
        return true;
    }
    
    return QWidget::eventFilter(obj, event);
}

void VideoPlayerPage::createSidebar()
{
    // 创建侧边栏容器（覆盖在主界面左侧）
    m_sidebar = new QWidget(this);
    m_sidebar->setFixedWidth(300);
    m_sidebar->setStyleSheet(
        "QWidget#episodeSidebar { background: #1a1a1a; border-right: 1px solid #333; }"
    );
    m_sidebar->setObjectName("episodeSidebar");
    
    auto* sidebarLayout = new QVBoxLayout(m_sidebar);
    sidebarLayout->setContentsMargins(12, 12, 12, 12);
    sidebarLayout->setSpacing(8);
    
    // 侧边栏标题
    auto* titleLabel = new QLabel("选集 / 资源", m_sidebar);
    titleLabel->setStyleSheet("color: white; font-size: 16px; font-weight: bold; background: transparent;");
    sidebarLayout->addWidget(titleLabel);
    
    // 分隔线
    auto* sep1 = new QWidget(m_sidebar);
    sep1->setFixedHeight(1);
    sep1->setStyleSheet("background: #333;");
    sidebarLayout->addWidget(sep1);
    
    // 资源信息
    ui->resourceLabel->setParent(m_sidebar);
    ui->resourceLabel->setStyleSheet(
        "QLabel { background: #222; color: #8599b2; padding: 6px 10px; border-radius: 6px; font-size: 12px; }"
    );
    sidebarLayout->addWidget(ui->resourceLabel);
    
    // 切换资源按钮
    ui->switchResourceButton->setParent(m_sidebar);
    ui->switchResourceButton->setStyleSheet(
        "QPushButton { background: #ff6b35; color: white; border: none; border-radius: 6px; "
        "padding: 6px; font-size: 12px; font-weight: bold; }"
        "QPushButton:hover { background: #ff7b45; }"
    );
    ui->switchResourceButton->setFixedHeight(32);
    sidebarLayout->addWidget(ui->switchResourceButton);
    
    // 分隔线
    auto* sep2 = new QWidget(m_sidebar);
    sep2->setFixedHeight(1);
    sep2->setStyleSheet("background: #333;");
    sidebarLayout->addWidget(sep2);
    
    // 集数信息 + 上一集/下一集
    ui->episodeInfo->setParent(m_sidebar);
    ui->episodeInfo->setStyleSheet("color: white; font-size: 14px; font-weight: bold; background: transparent;");
    ui->episodeInfo->setAlignment(Qt::AlignCenter);
    sidebarLayout->addWidget(ui->episodeInfo);
    
    auto* episodeBtnLayout = new QHBoxLayout();
    episodeBtnLayout->setSpacing(6);
    
    ui->prevEpisodeButton->setParent(m_sidebar);
    ui->prevEpisodeButton->setStyleSheet(
        "QPushButton { background: #222; color: #8599b2; border: 1px solid #333; border-radius: 6px; font-size: 12px; padding: 4px; }"
        "QPushButton:hover { background: #333; color: white; border-color: white; }"
        "QPushButton:disabled { color: #444; border-color: #222; }"
    );
    ui->prevEpisodeButton->setFixedHeight(30);
    episodeBtnLayout->addWidget(ui->prevEpisodeButton);
    
    ui->nextEpisodeButton->setParent(m_sidebar);
    ui->nextEpisodeButton->setStyleSheet(
        "QPushButton { background: #222; color: #8599b2; border: 1px solid #333; border-radius: 6px; font-size: 12px; padding: 4px; }"
        "QPushButton:hover { background: #333; color: white; border-color: white; }"
        "QPushButton:disabled { color: #444; border-color: #222; }"
    );
    ui->nextEpisodeButton->setFixedHeight(30);
    episodeBtnLayout->addWidget(ui->nextEpisodeButton);
    
    sidebarLayout->addLayout(episodeBtnLayout);
    
    setupEpisodeGrid(sidebarLayout);
    
    // 隐藏 episodeNumberButton（不再需要单个按钮）
    ui->episodeNumberButton->hide();
    
    // 分隔线
    auto* sep3 = new QWidget(m_sidebar);
    sep3->setFixedHeight(1);
    sep3->setStyleSheet("background: #333;");
    sidebarLayout->addWidget(sep3);
    
    // 自动连播 + 倒序 一行
    auto* optionsLayout = new QHBoxLayout();
    optionsLayout->setSpacing(6);
    
    ui->autoplayCheckbox->setParent(m_sidebar);
    ui->autoplayCheckbox->setStyleSheet(
        "QCheckBox { color: white; font-size: 12px; spacing: 4px; background: transparent; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #8797aa; border-radius: 3px; background: #454e5a; }"
        "QCheckBox::indicator:checked { background: #00ccff; border-color: #00ccff; }"
    );
    optionsLayout->addWidget(ui->autoplayCheckbox);
    
    ui->reverseOrderButton->setParent(m_sidebar);
    ui->reverseOrderButton->setStyleSheet(
        "QPushButton { background: #222; color: white; border: 1px solid #333; border-radius: 4px; "
        "padding: 4px 8px; font-size: 11px; }"
        "QPushButton:hover { background: #333; border-color: #00ccff; }"
    );
    ui->reverseOrderButton->setFixedHeight(28);
    optionsLayout->addWidget(ui->reverseOrderButton);
    
    sidebarLayout->addLayout(optionsLayout);
    
    // 分享和锁定按钮行
    auto* miscBtnLayout = new QHBoxLayout();
    miscBtnLayout->setSpacing(6);
    
    ui->shareButton->setParent(m_sidebar);
    ui->shareButton->setStyleSheet(
        "QPushButton { background: #222; color: white; border: 1px solid #333; border-radius: 14px; font-size: 12px; }"
        "QPushButton:hover { background: #333; border-color: white; }"
    );
    ui->shareButton->setFixedSize(28, 28);
    miscBtnLayout->addWidget(ui->shareButton);
    
    ui->lockButton->hide(); // PC端不需要锁定按钮
    ui->shareButton->setToolTip("复制播放链接");
    
    miscBtnLayout->addWidget(m_cacheButton, 1);
    sidebarLayout->addLayout(miscBtnLayout);
    
    // 初始位置：隐藏在左侧外面
    m_sidebar->setGeometry(-300, 50, 300, this->height() - 130);
    m_sidebar->show();
    m_sidebar->raise();
    
    // 创建滑动动画
    m_sidebarAnim = new QPropertyAnimation(m_sidebar, "geometry", this);
    m_sidebarAnim->setDuration(250);
    m_sidebarAnim->setEasingCurve(QEasingCurve::OutCubic);
}

void VideoPlayerPage::toggleSidebar()
{
    if (!m_sidebar || !m_sidebarAnim) return;
    
    int sidebarH = this->height() - 130; // header(50) + controls(80)
    
    if (m_sidebarVisible) {
        // 收起
        m_sidebarAnim->setStartValue(QRect(0, 50, 300, sidebarH));
        m_sidebarAnim->setEndValue(QRect(-300, 50, 300, sidebarH));
        m_sidebarVisible = false;
        ui->sidebarToggleButton->setText("☰");
        setFocus(); // 关闭侧边栏后抢回焦点，确保左右键快进快退
    } else {
        // 展开
        m_sidebarAnim->setStartValue(QRect(-300, 50, 300, sidebarH));
        m_sidebarAnim->setEndValue(QRect(0, 50, 300, sidebarH));
        m_sidebarVisible = true;
        m_sidebar->raise();
        ui->sidebarToggleButton->setText("✕");
    }
    m_sidebarAnim->start();
}

void VideoPlayerPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_playbackBar) positionPlaybackOverlay();
    if (m_videoTitle) layoutVideoTitle();
    if (m_fullscreenExit) m_fullscreenExit->move(width() - m_fullscreenExit->width() - 18, 14);
    
    if (m_pipWindow && m_pipPinButton) positionPipButtons();
    if (m_sidebar) {
        int sidebarH = this->height() - 130;
        if (m_sidebarVisible) {
            m_sidebar->setGeometry(0, 50, 300, sidebarH);
        } else {
            m_sidebar->setGeometry(-300, 50, 300, sidebarH);
        }
    }
}
