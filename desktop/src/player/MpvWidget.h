#ifndef MPVWIDGET_H
#define MPVWIDGET_H

#include <QWidget>
#include <mpv/client.h>
#ifdef Q_OS_MACOS
#include <QImage>
#include <mpv/render.h>
#endif

class MpvWidget : public QWidget
{
    Q_OBJECT

public:
    explicit MpvWidget(QWidget *parent = nullptr);
    ~MpvWidget();

    void loadUrl(const QString& url);
    void play();
    void pause();
    void stop();
    void togglePause();
    void seek(double seconds);
    void seekRelative(double seconds);
    void setVolume(int volume);

    bool isPlaying() const;
    double duration() const;
    double position() const;
    int volume() const;
    mpv_handle* getMpvHandle() const { return m_mpv; }

signals:
    void durationChanged(double duration);
    void positionChanged(double position);
    void playStateChanged(bool playing);
    void mediaLoaded();
    void mediaEnded();
    void bufferingChanged(bool buffering);
    void seekingChanged(bool seeking);
    void cacheSpeedChanged(double bytesPerSec);
    void errorOccurred(const QString& error);

protected:
    void timerEvent(QTimerEvent *event) override;
#ifdef Q_OS_MACOS
    void paintEvent(QPaintEvent*) override;
#endif

private:
    void initMpv();
    void processEvents();
    void handleMpvEvent(mpv_event *event);
    void setMpvOption(const QString& name, const QString& value);
    void setMpvProperty(const QString& name, const QString& value);

    mpv_handle *m_mpv;
#ifdef Q_OS_MACOS
    mpv_render_context* renderer = nullptr;
    QImage frame;
#endif
    int m_timerId;
    bool m_isPlaying;
    double m_duration;
    double m_position;
    int m_volume;
};

#endif // MPVWIDGET_H
