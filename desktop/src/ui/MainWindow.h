#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QListWidget>
#include <QStringList>
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QTimer>
#include <optional>
#include "../core/VideoManager.h"
#include "../data/HistoryManager.h"
#include "../core/ConfigManager.h"
#include "../core/SearchHistoryManager.h"
#include "HistorySidebar.h"
#include "SettingsSidebar.h"
#include "SearchResultsPage.h"
#include "VideoPlayerPage.h"
#include "../core/ApiClient.h"
#include "VideoDetailDialog.h"
#include "../models/DoubanItem.h"
#include "../core/DoubanManager.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
    
protected:
    bool eventFilter(QObject* obj, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private slots:
    // UI 交互槽函数
    void onSearchButtonClicked();
    void onHistoryButtonClicked();
    void onSettingsButtonClicked();
    void onHomeButtonClicked();
    void onClearSearchButtonClicked();
    void onRefreshButtonClicked();
    void onMovieButtonClicked();
    void onTvButtonClicked();
    void onTagClicked(const QString& tag, QPushButton* button);
    void onPlayVideo(const models::VideoItem& video);
    
    // 搜索历史相关
    void onSearchHistoryTagClicked(const QString& query);
    void onRemoveSearchHistoryItem(const QString& query);
    void onClearSearchHistory();
    
    // 设置面板按钮
    void onCloseSettingsClicked();
    void onCloseHistoryClicked();
    void onClearHistoryClicked();
    void onClearCacheClicked();
    void onExportConfigClicked();
    
    // 侧边栏动画和交互
    void toggleHistoryDrawer();
    void toggleSettingsDrawer();
    void showHistoryDrawer();
    void hideHistoryDrawer();
    void showSettingsDrawer();
    void hideSettingsDrawer();
    
    // 侧边栏信号处理
    void onHistoryItemSelected(const QString& historyId);
    void onClearHistoryRequested();
    void onSettingsChanged();
    void onImportConfigRequested();
    void onExportConfigRequested();
    
    // 新页面相关的槽函数
    void showHomePage();
    void showSearchResultsPage(const QString& query);
    void showVideoPlayerPage(const models::VideoItem& video);
    void onVideoSelectedFromSearch(const models::VideoItem& video);
    void onVideoCardDoubleClicked(const models::VideoItem& video);
    void onClearCacheRequested();
    
    // 数据接收槽函数
    void onPopularVideosReceived(const QList<models::VideoItem>& videos);
    void onSearchResultsReceived(const QList<models::VideoItem>& videos);
    void onErrorOccurred(const QString& error);
    
    // 豆瓣信号处理槽函数
    void onDoubanRecommendationsReceived(const QList<models::DoubanItem>& items);
    void onDoubanMovieTagsReceived(const QStringList& tags);
    void onDoubanTvTagsReceived(const QStringList& tags);
    void onDoubanErrorOccurred(const QString& error);
    void onDoubanLoadingStarted();
    void onDoubanLoadingFinished();

private:
    // UI 初始化
    void setupConnections();
    void setupHistoryResume();
    void setupDownloads();
    void setupDiscovery();
    void setupWindowControls();
    void positionWindowControls(int w);
    class QScrollArea* m_filters = nullptr;
    void layoutDiscovery(int w, int h);
    void refreshResume();
    QPushButton* m_downloadButton = nullptr;
    QPushButton* m_resume = nullptr;
    QLabel* m_resumeTitle = nullptr;
    QLabel* m_resumeMeta = nullptr;
    QLabel* m_resumeAction = nullptr;
    class QProgressBar* m_resumeProgress = nullptr;
    void openDownloads();
    void playOffline(const models::VideoItem& video, int index, int position);
    void cancelHistoryResume();
    void createDefaultTags();
    void renderTags(const QStringList& tags);
    
    // 视频显示
    void renderVideoGrid(const QList<models::VideoItem>& videos);
    QWidget* createVideoCard(const models::VideoItem& video);
    
    // 数据管理
    void loadPopularVideos();
    void loadDoubanRecommendations();
    
    // 豆瓣相关
    void setupDoubanArea();
    void setupDoubanTags();
    void renderDoubanTags();
    void renderDoubanCards(const QList<models::DoubanItem>& items);
    QWidget* createDoubanCard(const models::DoubanItem& item);
    
    // 搜索历史相关
    void renderSearchHistory();
    void showSearchHistory();
    void hideSearchHistory();
    
    // 搜索控制
    void cancelCurrentSearch();
    void resetSearchUI();
    
    // 控制按钮层级
    void raiseControlButtons();
    
    // 侧边栏控制
    void hideAllSidebars();
    
    // 成员变量
    Ui::MainWindow *ui;
    
    // 管理器
    VideoManager* m_videoManager;
    HistoryManager* m_historyManager;
    ConfigManager* m_configManager;
    DoubanManager* m_doubanManager;
    SearchHistoryManager* m_searchHistoryManager;
    ApiClient* m_apiClient;
    
    // 当前数据
    
    // 侧边栏
    HistorySidebar* m_historySidebar;
    SettingsSidebar* m_settingsSidebar;
    
    // 新页面
    SearchResultsPage* m_searchResultsPage;
    VideoPlayerPage* m_videoPlayerPage;
    VideoDetailDialog* m_videoDetailDialog;
    
    // 动画
    QPropertyAnimation* m_historyAnimation;
    QPropertyAnimation* m_settingsAnimation;
    
    // 状态
    bool m_isHistoryVisible;
    bool m_isSettingsVisible;
    bool m_isSearching;
    std::optional<HistoryItem> m_historyResume;
    QString m_legacyHistoryVideoId;
    bool m_refreshingOfflineHistory = false;
    bool m_returnToDownloads = false;
    std::optional<models::VideoItem> m_lastPlayedVideo;
    
    // 豆瓣相关
    QStringList mCurrentTags;
    QString mCurrentTag;
    int m_doubanPageStart = 0;
    
    // 自定义标题栏
    QPushButton* m_btnMinimize;
    QPushButton* m_btnMaximize;
    QPushButton* m_btnClose;
    QLabel* m_appIconLabel;
    bool m_dragging;
    QPoint m_dragPos;
};

#endif // MAINWINDOW_H
