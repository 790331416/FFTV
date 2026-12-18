#include "MpvWidget.h"
#include <QDebug>
#include <QTimerEvent>
#include <QPainter>
#include <stdexcept>

MpvWidget::MpvWidget(QWidget *parent)
    : QWidget(parent)
    , m_mpv(nullptr)
    , m_timerId(0)
    , m_isPlaying(false)
    , m_duration(0.0)
    , m_position(0.0)
    , m_volume(100)
{
#ifndef Q_OS_MACOS
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAttribute(Qt::WA_NativeWindow);
#endif
    setStyleSheet("background: black;");

    initMpv();
}

MpvWidget::~MpvWidget()
{
    if (m_timerId) {
        killTimer(m_timerId);
    }
#ifdef Q_OS_MACOS
    if (renderer) {
        mpv_render_context_set_update_callback(renderer, nullptr, nullptr);
        mpv_render_context_free(renderer);
    }
#endif
    if (m_mpv) {
        mpv_terminate_destroy(m_mpv);
    }
}

void MpvWidget::initMpv()
{
    m_mpv = mpv_create();
    if (!m_mpv) {
        qDebug() << "mpv_create() 失败";
        return;
    }

#ifdef Q_OS_MACOS
    mpv_set_option_string(m_mpv, "vo", "libmpv");
    mpv_set_option_string(m_mpv, "hwdec", "auto-copy");
#else
    int64_t wid = static_cast<int64_t>(this->winId());
    mpv_set_option(m_mpv, "wid", MPV_FORMAT_INT64, &wid);

    // 基本选项
    mpv_set_option_string(m_mpv, "vo", "gpu");
    mpv_set_option_string(m_mpv, "hwdec", "auto");
#endif
    // 用独立的亮度、色度缩放器保留全屏放大时的边缘细节，缩小时抑制锯齿。
    setMpvOption("scale", "ewa_lanczossharp");
    setMpvOption("cscale", "spline36");
    setMpvOption("dscale", "mitchell");
    setMpvOption("correct-downscaling", "yes");
    // 连播由 END_FILE 驱动，保持末帧会让 mpv 在结尾暂停而不发出 EOF。
    mpv_set_option_string(m_mpv, "keep-open", "no");
    mpv_set_option_string(m_mpv, "idle", "yes");
    mpv_set_option_string(m_mpv, "network-timeout", "12");

    // 网络相关选项
    mpv_set_option_string(m_mpv, "user-agent",
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    mpv_set_option_string(m_mpv, "referrer", "https://www.google.com/");

    // 监听属性变化
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "seeking", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "cache-speed", MPV_FORMAT_DOUBLE);

    mpv_set_option_string(m_mpv, "osd-level", "1");
    mpv_set_option_string(m_mpv, "osd-on-seek", "msg-bar");

    int err = mpv_initialize(m_mpv);
    if (err < 0) {
        qDebug() << "mpv_initialize() 失败:" << mpv_error_string(err);
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        return;
    }

#ifdef Q_OS_MACOS
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_SW)}, {}
    };
    if (mpv_render_context_create(&renderer, m_mpv, params) < 0) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        return;
    }
    mpv_render_context_set_update_callback(renderer, [](void* opaque) {
        QMetaObject::invokeMethod(static_cast<MpvWidget*>(opaque), "update", Qt::QueuedConnection);
    }, this);
#endif
    qDebug() << "mpv 初始化成功";

    // 启动定时器轮询 mpv 事件
    m_timerId = startTimer(50);
}

#ifdef Q_OS_MACOS
void MpvWidget::paintEvent(QPaintEvent*)
{
    if (!renderer || size().isEmpty()) return;
    const auto pixels = size() * devicePixelRatioF();
    const bool resized = frame.size() != pixels;
    if (resized) frame = QImage(pixels, QImage::Format_RGB32);
    if ((mpv_render_context_update(renderer) & MPV_RENDER_UPDATE_FRAME) || resized) {
        int dimensions[] = {pixels.width(), pixels.height()};
        size_t stride = static_cast<size_t>(frame.bytesPerLine());
        mpv_render_param args[] = {
            {MPV_RENDER_PARAM_SW_SIZE, dimensions},
            {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char*>("bgr0")},
            {MPV_RENDER_PARAM_SW_STRIDE, &stride},
            {MPV_RENDER_PARAM_SW_POINTER, frame.bits()}, {}
        };
        if (mpv_render_context_render(renderer, args) < 0) frame.fill(Qt::black);
    }
    QPainter(this).drawImage(rect(), frame);
}
#endif

void MpvWidget::loadUrl(const QString& url)
{
    if (!m_mpv) {
        emit errorOccurred("mpv 未初始化");
        return;
    }

    QByteArray urlBytes = url.toUtf8();
    const char *cmd[] = {"loadfile", urlBytes.constData(), nullptr};
    int err = mpv_command(m_mpv, cmd);
    if (err >= 0) play();
    if (err < 0) {
        qDebug() << "mpv loadfile 失败:" << mpv_error_string(err);
        emit errorOccurred(QString("加载视频失败: %1").arg(mpv_error_string(err)));
    }
}

void MpvWidget::play()
{
    if (!m_mpv) return;
    int flag = 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvWidget::pause()
{
    if (!m_mpv) return;
    int flag = 1;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvWidget::stop()
{
    if (!m_mpv) return;
    const char *cmd[] = {"stop", nullptr};
    mpv_command(m_mpv, cmd);
    m_isPlaying = false;
    m_position = 0;
    m_duration = 0;
}

void MpvWidget::togglePause()
{
    if (!m_mpv) return;
    const char *cmd[] = {"cycle", "pause", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvWidget::seek(double seconds)
{
    if (!m_mpv) return;
    QByteArray timeStr = QString::number(seconds, 'f', 1).toUtf8();
    const char *cmd[] = {"seek", timeStr.constData(), "absolute", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvWidget::seekRelative(double seconds)
{
    if (!m_mpv) return;
    QByteArray timeStr = QString::number(seconds, 'f', 1).toUtf8();
    const char *cmd[] = {"seek", timeStr.constData(), "relative", nullptr};
    mpv_command(m_mpv, cmd);
}

void MpvWidget::setVolume(int volume)
{
    if (!m_mpv) return;
    m_volume = qBound(0, volume, 100);
    double vol = m_volume;
    mpv_set_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
}

bool MpvWidget::isPlaying() const { return m_isPlaying; }
double MpvWidget::duration() const { return m_duration; }
double MpvWidget::position() const { return m_position; }
int MpvWidget::volume() const { return m_volume; }

void MpvWidget::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_timerId) {
        processEvents();
    }
}

void MpvWidget::processEvents()
{
    if (!m_mpv) return;

    while (true) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (event->event_id == MPV_EVENT_NONE) break;
        handleMpvEvent(event);
    }
}

void MpvWidget::handleMpvEvent(mpv_event *event)
{
    switch (event->event_id) {
    case MPV_EVENT_PROPERTY_CHANGE: {
        mpv_event_property *prop = static_cast<mpv_event_property*>(event->data);
        if (strcmp(prop->name, "duration") == 0 && prop->format == MPV_FORMAT_DOUBLE) {
            m_duration = *static_cast<double*>(prop->data);
            emit durationChanged(m_duration);
        } else if (strcmp(prop->name, "time-pos") == 0 && prop->format == MPV_FORMAT_DOUBLE) {
            m_position = *static_cast<double*>(prop->data);
            emit positionChanged(m_position);
        } else if (strcmp(prop->name, "pause") == 0 && prop->format == MPV_FORMAT_FLAG) {
            bool paused = *static_cast<int*>(prop->data);
            m_isPlaying = !paused;
            emit playStateChanged(m_isPlaying);
        } else if (strcmp(prop->name, "paused-for-cache") == 0 && prop->format == MPV_FORMAT_FLAG) {
            bool buffering = *static_cast<int*>(prop->data);
            emit bufferingChanged(buffering);
        } else if (strcmp(prop->name, "seeking") == 0 && prop->format == MPV_FORMAT_FLAG) {
            bool seeking = *static_cast<int*>(prop->data);
            emit seekingChanged(seeking);
        } else if (strcmp(prop->name, "cache-speed") == 0 && prop->format == MPV_FORMAT_DOUBLE) {
            double speed = *static_cast<double*>(prop->data);
            emit cacheSpeedChanged(speed);
        }
        break;
    }
    case MPV_EVENT_FILE_LOADED:
        qDebug() << "mpv: 文件已加载";
        emit mediaLoaded();
        break;
    case MPV_EVENT_END_FILE: {
        mpv_event_end_file *ef = static_cast<mpv_event_end_file*>(event->data);
        if (ef->reason == MPV_END_FILE_REASON_EOF) {
            qDebug() << "mpv: 播放结束";
            emit mediaEnded();
        } else if (ef->reason == MPV_END_FILE_REASON_ERROR) {
            qDebug() << "mpv: 播放错误:" << mpv_error_string(ef->error);
            emit errorOccurred(QString("播放错误: %1").arg(mpv_error_string(ef->error)));
        }
        break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
        mpv_event_log_message *msg = static_cast<mpv_event_log_message*>(event->data);
        qDebug() << "mpv log:" << msg->prefix << msg->text;
        break;
    }
    default:
        break;
    }
}

void MpvWidget::setMpvOption(const QString& name, const QString& value)
{
    if (!m_mpv) return;
    const int result = mpv_set_option_string(m_mpv, name.toUtf8().constData(), value.toUtf8().constData());
    if (result < 0) qWarning() << "mpv option rejected" << name << mpv_error_string(result);
}

void MpvWidget::setMpvProperty(const QString& name, const QString& value)
{
    if (!m_mpv) return;
    mpv_set_property_string(m_mpv, name.toUtf8().constData(), value.toUtf8().constData());
}
