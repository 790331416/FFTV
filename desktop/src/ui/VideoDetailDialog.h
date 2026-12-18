#ifndef VIDEODETAILDIALOG_H
#define VIDEODETAILDIALOG_H

#include <QDialog>
#include <QTimer>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include "ui_VideoDetailDialog.h"
#include "../core/VideoManager.h"
#include "../data/HistoryManager.h"
#include "../core/ApiClient.h"

class QGridLayout;
class QTabBar;

class VideoDetailDialog : public QDialog
{
    Q_OBJECT

public:
    explicit VideoDetailDialog(QWidget *parent = nullptr);
    ~VideoDetailDialog();

    void setVideoInfo(const models::VideoItem& video);

signals:
    void playRequested(const models::VideoItem& video);
    void copyLinkRequested(const QString& link);

private slots:
    void onCloseButtonClicked();
    void onSortButtonClicked();
    void onEpisodeButtonClicked();
    void onCopyLinkButtonClicked();
    
    // API响应处理
    void onDetailCompleted(const models::VideoItem& videoDetail);
    void onDetailFailed(const QString& error);

private:
    void setupConnections();
    void updateDetailUI(const models::VideoItem& videoDetail);
    void clearEpisodeButtons();
    void createEpisodeButtons(int count);
    void showEpisodePage(int page);
    void onEpisodeButtonClickedWithIndex(int index);
    void showLoading();
    void showContent();

private:
    Ui::VideoDetailDialog *ui;
    VideoManager* m_videoManager;
    HistoryManager* m_historyManager;
    ApiClient* m_apiClient;
    models::VideoItem m_currentVideo;
    QTimer* m_spinnerTimer;
    int m_spinnerFrame;
    QWidget* m_episodePanel = nullptr;
    QTabBar* m_episodeTabs = nullptr;
    QGridLayout* m_episodeGrid = nullptr;
    int m_episodeCount = 0;
    bool m_reversed = false;
};

#endif // VIDEODETAILDIALOG_H
