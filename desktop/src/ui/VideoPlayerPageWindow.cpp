#include "VideoPlayerPage.h"
#include "../player/MpvWidget.h"
#include <QCursor>
#include <QPainter>
#include <QPainterPath>
#include <utility>

namespace {
class PipToggle final : public QPushButton
{
public:
    enum Kind { Eye, Pin };
    PipToggle(Kind kind, QWidget* parent) : QPushButton(parent), m_kind(kind)
    {
        setFixedSize(32, 32);
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
    }

private:
    Kind m_kind;
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(16, 16);
        if (isDown()) painter.scale(0.93, 0.93);
        QLinearGradient bg(0, -16, 0, 16);
        if (isChecked()) {
            bg.setColorAt(0, QColor(underMouse() ? "#8cf2ff" : "#58e7ff"));
            bg.setColorAt(1, QColor("#00aff5"));
        } else {
            bg.setColorAt(0, QColor(31, 39, 50, 225));
            bg.setColorAt(1, QColor(9, 14, 23, 225));
        }
        painter.setBrush(bg);
        painter.setPen(QPen(QColor(underMouse() ? "#e1f9ff" : isChecked() ? "#69eaff" : "#667485"), 1));
        painter.drawEllipse(QPointF(), 15.5, 15.5);
        const QColor ink(isChecked() ? "#042841" : underMouse() ? "#ffffff" : "#c2cbd6");
        painter.setPen(QPen(ink, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        if (m_kind==Pin) {
            painter.rotate(35);
            painter.drawLine(-5,-7,5,-7);
            painter.drawPolyline(QPolygonF{{-3,-7},{-3,-1},{-6,2},{6,2},{3,-1},{3,-7}});
            painter.drawLine(0,2,0,9);
            return;
        }
        QPainterPath outline;
        outline.moveTo(-10, 0);
        outline.cubicTo(-5, -8.6, 5, -8.6, 10, 0);
        outline.cubicTo(5, 8.6, -5, 8.6, -10, 0);
        outline.closeSubpath();
        painter.drawPath(outline);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ink);
        painter.drawEllipse(QPointF(), 3.55, 3.55);
        painter.setBrush(isChecked() ? Qt::white : QColor("#1b2633"));
        painter.drawEllipse(QPointF(1.1, -1.15), 1.15, 1.15);
    }
};
}

void VideoPlayerPage::setupPipEye()
{
    m_pipPinButton = new PipToggle(PipToggle::Pin,this);
    m_pipPinButton->setAccessibleName(tr("小窗置顶"));
    connect(m_pipPinButton,&QPushButton::toggled,this,[this](bool pinned){
        m_pipPinButton->setToolTip(pinned ? tr("已置顶，点击取消") : tr("点击置顶"));
    });
    m_pipEyeButton = new PipToggle(PipToggle::Eye,this);
    m_pipEyeButton->setAccessibleName(tr("鼠标离开时暂停并隐藏小窗"));
    auto updateEye = [this](bool enabled) {
        m_pipEyeButton->setToolTip(enabled ? tr("已开启：移出暂停并隐藏，移回恢复")
                                           : tr("已关闭：点击开启移出暂停并隐藏"));
        if (!enabled) setPipConcealed(false);
    };
    connect(m_pipEyeButton, &QPushButton::toggled, this, updateEye);
    updateEye(false);
}

void VideoPlayerPage::positionPipButtons()
{
    m_pipPinButton->move(width() - 148, 4);
    m_pipEyeButton->move(width() - 186, 4);
    m_pipPinButton->raise();
    m_pipEyeButton->raise();
}

void VideoPlayerPage::layoutVideoTitle()
{
    const auto title = m_currentVideo.getTitle();
    const QString episode = m_currentVideo.getEpisodeUrls().size() > 1
        ? tr(" · 第 %1 集").arg(m_currentEpisodeIndex + 1) : QString{};
    if (m_pipWindow) m_pipWindow->setWindowTitle(tr("画中画 - ") + title + episode);
#ifdef Q_OS_MACOS
    const int left = m_isFullscreen ? 12 : 180;
#else
    const int left = m_isFullscreen ? 12 : 108;
#endif
    const int right = width() - (m_isFullscreen ? 154 : 194);
    const bool compact = right - left < 150;
    const int available = compact ? width() - 16 : right - left;
    const auto fm = m_videoTitle->fontMetrics();
    const QString text = fm.elidedText(title, Qt::ElideRight, qMax(0, available - 20 - fm.horizontalAdvance(episode))) + episode;
    const int w = qMin(available, fm.horizontalAdvance(text) + 20);
    const int x = compact ? (width() - w) / 2 : qBound(left, (width() - w) / 2, right - w);
    m_videoTitle->setGeometry(x, compact ? 37 : m_isFullscreen ? 16 : 4, w, 30);
    m_videoTitle->setText(text);
    m_videoTitle->raise();
}

void VideoPlayerPage::setPipConcealed(bool concealed)
{
    if (m_pipConcealed == concealed) return;
    m_pipConcealed = concealed;
    if (concealed) {
        // 用户可能刚按下暂停，mpv 的状态通知要到下一次事件轮询才送达。
        int paused = 1;
        if (auto* mpv = m_mpvWidget->getMpvHandle())
            mpv_get_property(mpv, "pause", MPV_FORMAT_FLAG, &paused);
        m_resumeOnReturn = !paused;
        if (m_resumeOnReturn) m_mpvWidget->pause();
        m_pipWindow->hide();
    } else {
        // 移回时只恢复小窗，不打断其他程序的键盘输入。
        m_pipWindow->setAttribute(Qt::WA_ShowWithoutActivating, true);
        m_pipWindow->show();
        m_pipWindow->setAttribute(Qt::WA_ShowWithoutActivating, false);
        if (std::exchange(m_resumeOnReturn, false)) m_mpvWidget->play();
    }
}

void VideoPlayerPage::onFullscreenButtonClicked()
{
    if (!m_mpvWidget) return;
    if (m_isFullscreen) exitVideoFullscreen();
    else enterVideoFullscreen();
    emit fullscreenRequested();
}

void VideoPlayerPage::enterVideoFullscreen()
{
    // 使用同一顶层窗口，避免置顶小窗盖住全屏，以及 mpv 原生窗口被重新挂载后丢失焦点。
    auto* top = window();
    setPipConcealed(false);
    m_restoreMaximized = !m_pipWindow && top->isMaximized();
    m_beforeFullscreen = top->isMaximized() ? top->normalGeometry() : top->geometry();
    m_isFullscreen = true;
    m_dragStartGeometry = {};
    m_mpvWidget->unsetCursor();
    updatePipControls(false);
    m_sidebar->hide();
    ui->headerWidget->hide();
    ui->controlsWidget->hide();
    if (!m_fullscreenExit) {
        m_fullscreenExit = new QPushButton(tr("退出全屏  Esc"), this);
        m_fullscreenExit->setFixedSize(122, 36);
        m_fullscreenExit->setStyleSheet(
            "QPushButton { color: white; background: rgba(18,22,30,205); border-radius: 7px; }"
            "QPushButton:hover { background: #087ba7; }");
        m_fullscreenExit->setFocusPolicy(Qt::NoFocus);
        connect(m_fullscreenExit, &QPushButton::clicked, this, &VideoPlayerPage::onFullscreenButtonClicked);
    }
    top->showFullScreen();
    setGeometry(top->rect());
    m_fullscreenExit->move(width() - m_fullscreenExit->width() - 18, 14);
    m_fullscreenExit->show();
    m_fullscreenExit->raise();
    positionPlaybackOverlay();
    m_pipStillTicks = 0;
    m_pipLastPointer = QCursor::pos();
    m_pipPointerTimer.start();
    setFocus();
}

void VideoPlayerPage::exitVideoFullscreen()
{
    auto* top = window();
    m_isFullscreen = false;
    m_fullscreenExit->hide();
    m_videoTitle->hide();
    m_playbackBar->hide();
    top->showNormal();
    if (m_restoreMaximized) top->showMaximized();
    else top->setGeometry(m_beforeFullscreen);
    if (m_pipWindow) {
        m_pipStillTicks = 0;
        trackPipPointer();
    } else {
        m_pipPointerTimer.stop();
        emit pipControlsVisible(true);
        m_sidebar->show();
        ui->headerWidget->show();
        ui->controlsWidget->show();
    }
    setGeometry(top->rect());
    setFocus();
}
