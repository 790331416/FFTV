#include "VideoPlayerPage.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QSlider>
#include <QStyle>
#include <QVBoxLayout>

namespace {
// 点击和拖动都先预览位置，松手后再向 mpv 发一次跳转请求。
class SeekBar final : public QSlider
{
public:
    explicit SeekBar(QWidget* parent) : QSlider(Qt::Horizontal, parent) {}

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) return;
        setSliderDown(true);
        mouseMoveEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!isSliderDown()) return;
        constexpr int radius = 6;
        setSliderPosition(QStyle::sliderValueFromPosition(0, maximum(),
                          qRound(event->position().x()) - radius, width() - 2 * radius));
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) return;
        mouseMoveEvent(event);
        setSliderDown(false);
    }
};
}

void VideoPlayerPage::setupPlaybackOverlay()
{
    m_playbackBar = new QWidget(this);
    m_playbackBar->setObjectName("playbackBar");
    m_playbackBar->hide();
    m_playbackBar->setStyleSheet(
        "#playbackBar { background: rgba(17,22,30,224); border-radius: 10px; }"
        "QLabel { color: #e4eaf2; font: 12px 'Segoe UI'; background: transparent; }"
        "QPushButton { color: white; border: none; background: transparent; border-radius: 15px;"
        " font: 16px 'Segoe MDL2 Assets'; }"
        "QPushButton:hover { background: #394654; } QPushButton:pressed { background: #176d92; }"
        "QPushButton:disabled { color: #667180; }"
        "QPushButton#play { background: #00c9fa; color: #062339; }"
        "QPushButton#play:hover { background: #65e3ff; }"
        "QSlider { background: transparent; }"
        "QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: #55606d; }"
        "QSlider::sub-page:horizontal { background: #00c9fa; border-radius: 2px; }"
        "QSlider::handle:horizontal { width: 12px; margin: -4px 0; border-radius: 6px; background: white; }");
    auto* layout = new QVBoxLayout(m_playbackBar);
    layout->setContentsMargins(8, 2, 8, 6);
    layout->setSpacing(0);
    m_overlaySeek = new SeekBar(m_playbackBar);
    m_overlaySeek->setAccessibleName(tr("播放进度"));
    m_overlaySeek->setFocusPolicy(Qt::NoFocus);
    m_overlaySeek->setFixedHeight(20);
    layout->addWidget(m_overlaySeek);
    connect(m_overlaySeek, &QSlider::sliderMoved, this, &VideoPlayerPage::updateOverlayTime);
    connect(m_overlaySeek, &QSlider::sliderReleased, this, [this] {
        if (m_mediaLoaded && m_totalSeconds > 0) onProgressSliderMoved(m_overlaySeek->sliderPosition());
    });

    auto* row = new QHBoxLayout;
    row->setSpacing(3);
    layout->addLayout(row);
    auto button = [this, row](const QString& icon, const QString& title, auto action) {
        auto* b = new QPushButton(icon, m_playbackBar);
        b->setToolTip(title);
        b->setAccessibleName(title);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(30, 30);
        b->setCursor(Qt::PointingHandCursor);
        row->addWidget(b);
        connect(b, &QPushButton::clicked, this, action);
        return b;
    };
    m_overlayPrevious = button("\uE892", tr("上一集"), &VideoPlayerPage::onPrevEpisodeButtonClicked);
    auto skip = [this, &button](int step, const QString& label) {
        auto* b = button(step < 0 ? "−10s" : "+10s", label, [this, step] {
            if (m_mediaLoaded && m_totalSeconds > 0)
                onProgressSliderMoved(qBound(0, m_currentSeconds + step, m_totalSeconds));
        });
        b->setFixedWidth(36);
        b->setStyleSheet("QPushButton { font: bold 12px 'Segoe UI'; }");
    };
    skip(-10, tr("快退 10 秒"));
    auto* play = button({}, {}, &VideoPlayerPage::onPlayPauseButtonClicked);
    play->setObjectName("play");
    auto setPlaying = [play](bool playing) {
        play->setText(playing ? "\uE769" : "\uE768");
        play->setAccessibleName(playing ? tr("暂停") : tr("播放"));
        play->setToolTip(play->accessibleName() + tr("（空格）"));
    };
    connect(this, &VideoPlayerPage::playStateChanged, play, setPlaying);
    setPlaying(m_isPlaying);
    skip(10, tr("快进 10 秒"));
    m_overlayNext = button("\uE893", tr("下一集"), &VideoPlayerPage::onNextEpisodeButtonClicked);
    m_overlayTime = new QLabel(m_playbackBar);
    row->addWidget(m_overlayTime);
    row->addStretch();
    m_overlayMute = button("\uE767", tr("静音"), [this] {
        if (m_volumeSlider->value()) {
            m_savedVolume = m_volumeSlider->value();
            m_volumeSlider->setValue(0);
        } else m_volumeSlider->setValue(m_savedVolume > 0 ? m_savedVolume : 100);
        m_volumeState = 0;
    });
    m_overlayVolume = new QSlider(Qt::Horizontal, m_playbackBar);
    m_overlayVolume->setAccessibleName(tr("音量"));
    m_overlayVolume->setRange(0, 100);
    m_overlayVolume->setValue(m_volumeSlider->value());
    m_overlayVolume->setFixedSize(80, 24);
    m_overlayVolume->setFocusPolicy(Qt::NoFocus);
    row->addWidget(m_overlayVolume);
    connect(m_overlayVolume, &QSlider::valueChanged, m_volumeSlider, &QSlider::setValue);
    connect(m_volumeSlider, &QSlider::valueChanged, this, [this](int volume) {
        m_overlayVolume->setValue(volume);
        m_overlayMute->setText(volume ? "\uE767" : "\uE74F");
        m_overlayMute->setAccessibleName(volume ? tr("静音") : tr("取消静音"));
        m_overlayMute->setToolTip(m_overlayMute->accessibleName());
    });
    m_overlayFullscreen = button("\uE740", tr("全屏"), &VideoPlayerPage::onFullscreenButtonClicked);
}

void VideoPlayerPage::positionPlaybackOverlay()
{
    const int w = qMin(width() - 16, 1000);
    m_overlayPrevious->setVisible(w >= 236);
    m_overlayNext->setVisible(w >= 236);
    m_overlayMute->setVisible(w >= 280);
    const int withTime = 280 + m_overlayTime->sizeHint().width();
    m_overlayTime->setVisible(w >= withTime);
    m_overlayVolume->setVisible(w >= withTime + 84);
    m_overlayFullscreen->setText(m_isFullscreen ? "\uE73F" : "\uE740");
    m_overlayFullscreen->setAccessibleName(m_isFullscreen ? tr("退出全屏") : tr("全屏"));
    m_overlayFullscreen->setToolTip(m_overlayFullscreen->accessibleName());
    m_playbackBar->setGeometry((width() - w) / 2, height() - 58 - (height() >= 420 ? 22 : 8), w, 58);
}

void VideoPlayerPage::updateOverlayTime(int seconds)
{
    m_overlayTime->setText(formatTime(seconds) + " / " + formatTime(m_totalSeconds));
}
