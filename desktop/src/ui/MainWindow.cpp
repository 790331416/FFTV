#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "HistorySidebar.h"
#include "SettingsSidebar.h"
#include "SearchResultsPage.h"
#include "VideoDetailDialog.h"
#include "VideoPlayerPage.h"
#include <QDebug>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QMessageBox>
#include <QApplication>
#include <QClipboard>
#include <QNetworkReply>
#include <QResizeEvent>
#include <QMouseEvent>
#include <QFileDialog>
#include <algorithm>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "../core/VideoManager.h"
#include "../core/ConfigManager.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_videoManager(nullptr)
    , m_historyManager(nullptr)
    , m_configManager(nullptr)
    , m_btnMinimize(nullptr)
    , m_btnMaximize(nullptr)
    , m_btnClose(nullptr)
    , m_dragging(false)
{
    ui->setupUi(this);
    
    // 无边框窗口
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setAttribute(Qt::WA_TranslucentBackground, false);
    
    // 自定义窗口控制按钮（右上角）
    QString btnStyle = 
        "QPushButton { background: transparent; color: #8599b2; font-size: 16px; "
        "border: none; width: 36px; height: 28px; }"
        "QPushButton:hover { background: rgba(255,255,255,0.1); color: white; }";
    QString closeBtnStyle = 
        "QPushButton { background: transparent; color: #8599b2; font-size: 16px; "
        "border: none; width: 36px; height: 28px; }"
        "QPushButton:hover { background: #e81123; color: white; }";
    
    m_btnMinimize = new QPushButton("—", this);
    m_btnMinimize->setStyleSheet(btnStyle);
    m_btnMinimize->setFixedSize(36, 28);
    m_btnMinimize->setCursor(Qt::ArrowCursor);
    connect(m_btnMinimize, &QPushButton::clicked, this, &QMainWindow::showMinimized);
    
    m_btnMaximize = new QPushButton("☐", this);
    m_btnMaximize->setStyleSheet(btnStyle);
    m_btnMaximize->setFixedSize(36, 28);
    m_btnMaximize->setCursor(Qt::ArrowCursor);
    connect(m_btnMaximize, &QPushButton::clicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
            m_btnMaximize->setText("☐");
        } else {
            showMaximized();
            m_btnMaximize->setText("❐");
        }
    });
    
    m_btnClose = new QPushButton("✕", this);
    m_btnClose->setStyleSheet(closeBtnStyle);
    m_btnClose->setFixedSize(36, 28);
    m_btnClose->setCursor(Qt::ArrowCursor);
    connect(m_btnClose, &QPushButton::clicked, this, &QMainWindow::close);
    
    // 左上角应用图标+名称组合
    m_appIconLabel = new QLabel(this);  // 用作容器的占位，实际内容由子控件显示
    m_appIconLabel->setFixedSize(95, 28);
    m_appIconLabel->setStyleSheet("QLabel { background: transparent; border: none; }");
    
    auto* iconLayout = new QHBoxLayout(m_appIconLabel);
    iconLayout->setContentsMargins(2, 0, 2, 0);
    iconLayout->setSpacing(4);
    
    auto* iconImg = new QLabel(m_appIconLabel);
    QPixmap iconPix(":/favicon_64.ico");
    iconImg->setPixmap(iconPix.scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    iconImg->setFixedSize(20, 20);
    iconImg->setStyleSheet("QLabel { background: transparent; border: none; }");
    
    auto* iconText = new QLabel("FFTV", m_appIconLabel);
    iconText->setStyleSheet("QLabel { background: transparent; border: none; color: #00ccff; font-size: 14px; font-weight: bold; }");
    iconText->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    
    iconLayout->addWidget(iconImg);
    iconLayout->addWidget(iconText);
    iconLayout->setAlignment(Qt::AlignVCenter);
    
    qDebug() << "=== MainWindow 构造函数开始 ===";
    
    // 初始化管理器
    m_videoManager = new VideoManager(this);
    m_historyManager = new HistoryManager(this);
    m_configManager = new ConfigManager(this);
    m_doubanManager = new DoubanManager(this);
    m_searchHistoryManager = new SearchHistoryManager(this);
    m_apiClient = new ApiClient(this);
    
    setupHistoryResume();

    // 初始化侧边栏
    qDebug() << "[INIT] 创建 HistorySidebar...";
    m_historySidebar = new HistorySidebar(this);
    m_historySidebar->setHistoryManager(m_historyManager);
    qDebug() << "[INIT] 创建 SettingsSidebar...";
    m_settingsSidebar = new SettingsSidebar(this);
    
    // 初始化新页面
    qDebug() << "[INIT] 创建 SearchResultsPage...";
    m_searchResultsPage = new SearchResultsPage(this);
    m_videoPlayerPage = new VideoPlayerPage(this);
    m_videoPlayerPage->setHistoryManager(m_historyManager);
    for (QWidget* control : QList<QWidget*>{m_appIconLabel, m_btnClose, m_btnMaximize, m_btnMinimize})
        connect(m_videoPlayerPage, &VideoPlayerPage::pipControlsVisible, control, &QWidget::setVisible);
    setupDownloads();
    m_videoDetailDialog = nullptr;
    
    // 隐藏新页面
    m_searchResultsPage->hide();
    m_videoPlayerPage->hide();
    
    // 初始化动画
    qDebug() << "[INIT] 初始化动画...";
    m_historyAnimation = new QPropertyAnimation(m_historySidebar, "pos");
    m_settingsAnimation = new QPropertyAnimation(m_settingsSidebar, "pos");
    
    // 不使用共享的动画组，每个侧边栏独立控制
    connect(m_historyAnimation, &QPropertyAnimation::finished, this, [this]() {
        if (!m_isHistoryVisible) {
            m_historySidebar->hide();
        }
    });
    
    connect(m_settingsAnimation, &QPropertyAnimation::finished, this, [this]() {
        if (!m_isSettingsVisible) {
            m_settingsSidebar->hide();
        }
    });
    
    // 初始化状态
    m_isHistoryVisible = false;
    m_isSettingsVisible = false;
    m_isSearching = false;
    
    // 隐藏侧边栏
    m_historySidebar->hide();
    m_settingsSidebar->hide();
    
    // 隐藏旧的UI面板（已由 m_settingsSidebar/m_historySidebar 替代）
    ui->settingsPanel->hide();
    ui->historyPanel->hide();
    
    // 连接侧边栏信号
    connect(m_historySidebar, &HistorySidebar::historyItemSelected,
            this, &MainWindow::onHistoryItemSelected);
    connect(m_historySidebar, &HistorySidebar::clearHistoryRequested,
            this, &MainWindow::onClearHistoryRequested);
    connect(m_settingsSidebar, &SettingsSidebar::settingsChanged,
            this, &MainWindow::onSettingsChanged);
    connect(m_settingsSidebar, &SettingsSidebar::importConfigRequested,
            this, &MainWindow::onImportConfigRequested);
    connect(m_settingsSidebar, &SettingsSidebar::exportConfigRequested,
            this, &MainWindow::onExportConfigRequested);
    
    // 连接新页面信号
    connect(m_searchResultsPage, &SearchResultsPage::backButtonClicked,
            this, &MainWindow::showHomePage);
    connect(m_searchResultsPage, &SearchResultsPage::settingsRequested,
            this, &MainWindow::onSettingsButtonClicked);
    connect(m_searchResultsPage, &SearchResultsPage::historyRequested,
            this, &MainWindow::onHistoryButtonClicked);
    connect(m_searchResultsPage, &SearchResultsPage::videoSelected,
            this, &MainWindow::onVideoSelectedFromSearch);
    connect(m_searchResultsPage, &SearchResultsPage::searchInitiatedLocally,
            this, [this]() {
        cancelHistoryResume();
        qDebug() << "SRP发起本地搜索，取消MainWindow搜索";
        if (m_isSearching) {
            m_isSearching = false;
            m_videoManager->cancelSearch();
            resetSearchUI();
        }
    });
    
    connect(m_videoPlayerPage, &VideoPlayerPage::backButtonClicked,
            this, [this]() {
        if (m_returnToDownloads) {
            m_returnToDownloads = false;
            showHomePage();
            openDownloads();
            return;
        }
        if (m_searchResultsPage && !m_searchResultsPage->searchQuery().isEmpty()) {
            m_videoPlayerPage->hide();
            m_searchResultsPage->setGeometry(0, 0, this->width(), this->height());
            m_searchResultsPage->show();
            m_searchResultsPage->raise();
            
            // 重新弹出之前的详情弹窗
            if (m_lastPlayedVideo.has_value()) {
                // 模拟用户点击搜索结果中的视频卡片
                onVideoSelectedFromSearch(m_lastPlayedVideo.value());
            }
        } else {
            // 没有搜索结果页，回首页
            showHomePage();
        }
    });
    
    // 设置窗口属性
    this->setWindowTitle("FFTV - 自由观影");
    this->setWindowIcon(QIcon(":/favicon_64.ico"));
    this->resize(1400, 900);
    
    qDebug() << "[INIT] 开始 setupConnections...";
    // 初始化 UI
    setupConnections();
    qDebug() << "[INIT] 开始 setupDoubanArea...";
    setupDoubanArea();
    qDebug() << "[INIT] 开始 setupDoubanTags...";
    setupDoubanTags();
    // loadPopularVideos() 已移除，豆瓣推荐作为首页内容
    qDebug() << "[INIT] 开始 loadDoubanRecommendations...";
    loadDoubanRecommendations();
    
    qDebug() << "=== MainWindow 构造函数完成 ===";
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupConnections()
{
    qDebug() << "设置信号连接...";
    
    // 连接管理器信号
    connect(m_videoManager, &VideoManager::popularVideosReady, 
            this, &MainWindow::onPopularVideosReceived);
    connect(m_videoManager, &VideoManager::searchResultsReady, 
            this, &MainWindow::onSearchResultsReceived);
    connect(m_videoManager, &VideoManager::errorOccurred, 
            this, &MainWindow::onErrorOccurred);
    connect(m_videoManager, &VideoManager::searchFinished, this, [this] {
        if (!m_isSearching) return;
        m_isSearching = false;
        resetSearchUI();
        m_searchResultsPage->finishSearch();
    });
    
    // 连接豆瓣管理器信号
    connect(m_doubanManager, &DoubanManager::recommendationsReady,
            this, &MainWindow::onDoubanRecommendationsReceived);
    connect(m_doubanManager, &DoubanManager::movieTagsReady,
            this, &MainWindow::onDoubanMovieTagsReceived);
    connect(m_doubanManager, &DoubanManager::tvTagsReady,
            this, &MainWindow::onDoubanTvTagsReceived);
    connect(m_doubanManager, &DoubanManager::errorOccurred,
            this, &MainWindow::onDoubanErrorOccurred);
    connect(m_doubanManager, &DoubanManager::loadingStarted,
            this, &MainWindow::onDoubanLoadingStarted);
    connect(m_doubanManager, &DoubanManager::loadingFinished,
            this, &MainWindow::onDoubanLoadingFinished);
    
    // 连接搜索历史管理器信号
    connect(m_searchHistoryManager, &SearchHistoryManager::historyChanged,
            this, &MainWindow::renderSearchHistory);
    
    // 连接 UI 按钮信号
    connect(ui->btnHistory, &QPushButton::clicked, 
            this, &MainWindow::onHistoryButtonClicked);
    connect(ui->btnSettings, &QPushButton::clicked, 
            this, &MainWindow::onSettingsButtonClicked);
    connect(ui->searchButton, &QPushButton::clicked, 
            this, &MainWindow::onSearchButtonClicked);
    connect(ui->homeButton, &QPushButton::clicked, 
            this, &MainWindow::onHomeButtonClicked);
    connect(ui->clearSearchButton, &QPushButton::clicked, 
            this, &MainWindow::onClearSearchButtonClicked);
    connect(ui->refreshButton, &QPushButton::clicked, 
            this, &MainWindow::onRefreshButtonClicked);
    connect(ui->movieButton, &QPushButton::clicked, 
            this, &MainWindow::onMovieButtonClicked);
    connect(ui->tvButton, &QPushButton::clicked, 
            this, &MainWindow::onTvButtonClicked);
    
    // 侧边栏控制按钮
    connect(ui->closeSettingsButton, &QPushButton::clicked, 
            this, &MainWindow::onCloseSettingsClicked);
    connect(ui->closeHistoryButton, &QPushButton::clicked, 
            this, &MainWindow::onCloseHistoryClicked);
    connect(ui->clearHistoryButton, &QPushButton::clicked, 
            this, &MainWindow::onClearHistoryClicked);
    connect(ui->clearCacheButton, &QPushButton::clicked, 
            this, &MainWindow::onClearCacheClicked);
    connect(ui->exportConfigButton, &QPushButton::clicked, 
            this, &MainWindow::onExportConfigClicked);
    
    // 连接搜索输入
    connect(ui->searchInput, &QLineEdit::returnPressed, 
            this, &MainWindow::onSearchButtonClicked);
    
    // 初始化搜索历史显示
    renderSearchHistory();
}

void MainWindow::setupDoubanArea()
{
    qDebug() << "设置豆瓣区域...";
    // 简化实现，暂时不处理标签滚动
}

void MainWindow::setupDoubanTags()
{
    qDebug() << "设置豆瓣标签...";
    
    // 渲染初始标签（电影模式）
    renderDoubanTags();
}

void MainWindow::createDefaultTags()
{
    // 简化实现
}

void MainWindow::renderTags(const QStringList& tags)
{
    // 简化实现，暂不处理动态标签
}

void MainWindow::loadPopularVideos()
{
    qDebug() << "加载热门视频...";
    m_videoManager->fetchPopularVideos();
}

void MainWindow::onPopularVideosReceived(const QList<models::VideoItem>& videos)
{
    qDebug() << "收到热门视频数据:" << videos.size() << "个";
    renderVideoGrid(videos);
}

void MainWindow::renderVideoGrid(const QList<models::VideoItem>& videos)
{
    auto videoContainer = ui->videoContainer;
    auto gridLayout = qobject_cast<QGridLayout*>(videoContainer->layout());
    
    // 如果没有布局，创建一个
    if (!gridLayout) {
        gridLayout = new QGridLayout(videoContainer);
        gridLayout->setSpacing(15);
        gridLayout->setContentsMargins(0, 0, 0, 0);
        videoContainer->setLayout(gridLayout);
    }
    
    // 清除现有项目
    QLayoutItem* item;
    while ((item = gridLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }
    
    // 计算列数（根据窗口宽度）
    int columns = 6;  // 默认6列
    int row = 0, col = 0;
    
    // 添加视频卡片
    for (int i = 0; i < videos.size() && i < 18; ++i) {  // 最多显示18个
        const auto& video = videos[i];
        auto videoCard = createVideoCard(video);
        gridLayout->addWidget(videoCard, row, col);
        
        col++;
        if (col >= columns) {
            col = 0;
            row++;
        }
    }
}

QWidget* MainWindow::createVideoCard(const models::VideoItem& video)
{
    auto card = new QWidget();
    card->setStyleSheet(
        "QWidget { "
        "background: #111111; "
        "border: 1px solid #333333; "
        "border-radius: 8px; "
        "} "
        "QWidget:hover { "
        "border-color: #ff3c78; "
        "}"
    );
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumSize(200, 280);
    card->setMaximumSize(200, 280);
    
    auto layout = new QVBoxLayout(card);
    layout->setSpacing(8);
    layout->setContentsMargins(10, 10, 10, 10);
    
    // 封面
    auto coverLabel = new QLabel("[封面]");
    coverLabel->setStyleSheet(
        "QLabel { "
        "background: #222222; "
        "color: #8599b2; "
        "border-radius: 4px; "
        "qproperty-alignment: AlignCenter; "
        "font-size: 14px; "
        "}"
    );
    coverLabel->setFixedSize(180, 120);
    layout->addWidget(coverLabel);
    
    // 标题
    auto titleLabel = new QLabel(video.getTitle());
    titleLabel->setStyleSheet(
        "QLabel { "
        "color: white; "
        "font-size: 14px; "
        "font-weight: bold; "
        "}"
    );
    titleLabel->setWordWrap(true);
    titleLabel->setMaximumHeight(40);
    layout->addWidget(titleLabel);
    
    // 评分和年份
    auto infoLayout = new QHBoxLayout();
    
    // 正确的评分格式化
    QString ratingText;
    if (video.getRating() > 0) {
        ratingText = QString("★ %1").arg(video.getRating(), 0, 'f', 1);
    } else {
        ratingText = "暂无评分";
    }
    
    auto ratingLabel = new QLabel(ratingText);
    ratingLabel->setStyleSheet(
        "QLabel { "
        "color: #FFD700; "
        "font-size: 12px; "
        "font-weight: bold; "
        "}"
    );
    
    auto yearLabel = new QLabel(QString("%1年").arg(video.getYear()));
    yearLabel->setStyleSheet(
        "QLabel { "
        "color: #8599b2; "
        "font-size: 12px; "
        "}"
    );
    
    infoLayout->addWidget(ratingLabel);
    infoLayout->addWidget(yearLabel);
    infoLayout->addStretch();
    layout->addLayout(infoLayout);
    
    // 类型标签
    auto categoryLabel = new QLabel(video.getCategory());
    categoryLabel->setStyleSheet(
        "QLabel { "
        "color: #00ccff; "
        "background: rgba(0, 204, 255, 30); "
        "padding: 2px 8px; "
        "border-radius: 10px; "
        "font-size: 11px; "
        "}"
    );
    layout->addWidget(categoryLabel);
    
    // 播放按钮
    auto playButton = new QPushButton("▶ 播放");
    playButton->setStyleSheet(
        "QPushButton { "
        "background: #ff3c78; "
        "color: white; "
        "border: none; "
        "border-radius: 15px; "
        "padding: 6px; "
        "font-size: 12px; "
        "font-weight: bold; "
        "} "
        "QPushButton:hover { "
        "background: #ff5c98; "
        "}"
    );
    connect(playButton, &QPushButton::clicked, this, [this, video]() {
        onPlayVideo(video);
    });
    layout->addWidget(playButton);
    
    // 让除播放按钮外的子控件对鼠标事件透明，确保卡片点击能被 eventFilter 捕获
    for (auto* child : card->findChildren<QWidget*>()) {
        if (child != playButton) {
            child->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        }
    }
    
    // 点击卡片事件（使用事件过滤器替代直接连接）
    card->installEventFilter(this);
    card->setProperty("videoData", QVariant::fromValue(video));
    
    return card;
}

void MainWindow::onSearchResultsReceived(const QList<models::VideoItem>& videos)
{
    if (m_isSearching && !videos.isEmpty()) m_searchResultsPage->loadSearchResults(videos);
}

void MainWindow::onErrorOccurred(const QString& error)
{
    if (m_isSearching) m_searchResultsPage->showError(error);
}

void MainWindow::onSettingsButtonClicked()
{
    qDebug() << "设置按钮被点击";
    
    if (m_isHistoryVisible) {
        // 如果历史面板打开，先关闭它
        toggleHistoryDrawer();
    }
    
    toggleSettingsDrawer();
}

void MainWindow::onHistoryButtonClicked()
{
    qDebug() << "历史按钮被点击";
    
    if (m_isSettingsVisible) {
        // 如果设置面板打开，先关闭它
        toggleSettingsDrawer();
    }
    
    toggleHistoryDrawer();
}

void MainWindow::onSearchButtonClicked()
{
    QString keyword = ui->searchInput->text().trimmed();
    if (!keyword.isEmpty()) {
        cancelHistoryResume();
        qDebug() << "搜索关键词:" << keyword;
        
        // 取消之前的搜索
        cancelCurrentSearch();
        
        // 搜索按钮loading状态
        ui->searchButton->setEnabled(false);
        ui->searchButton->setText("搜索中...");
        m_isSearching = true;
        
        // 保存到搜索历史
        m_searchHistoryManager->addSearch(keyword);
        
        // 显示搜索结果页面
        showSearchResultsPage(keyword);
        
        // 执行搜索
        m_videoManager->searchVideos(keyword);
    }
}

void MainWindow::onHomeButtonClicked()
{
    qDebug() << "首页按钮被点击（无操作）";
    // 在首页上点击首页按钮不做任何操作
}

void MainWindow::onClearSearchButtonClicked()
{
    ui->searchInput->clear();
    
    // 取消正在进行的搜索
    if (m_isSearching) {
        cancelCurrentSearch();
    }
}

void MainWindow::onRefreshButtonClicked()
{
    qDebug() << "换一批按钮被点击";
    
    // 防抖：点击后暂时禁用按钮1.5秒
    ui->refreshButton->setEnabled(false);
    QTimer::singleShot(1500, this, [this]() {
        ui->refreshButton->setEnabled(true);
    });
    
    // 获取当前标签和下一页起始位置
    QString currentTag = m_doubanManager->getCurrentTag();
    
    // 计算下一页的起始位置（每次16个）
    m_doubanPageStart += 16;
    if (m_doubanPageStart > 144) {  // 最多10页
        m_doubanPageStart = 0;  // 循环回第一页
    }
    
    qDebug() << "加载下一批数据，起始位置:" << m_doubanPageStart << "标签:" << currentTag;
    
    // 重新获取推荐数据（这会触发 onDoubanLoadingStarted 显示加载提示）
    m_doubanManager->fetchRecommendations(currentTag, 16, m_doubanPageStart);
}

void MainWindow::onMovieButtonClicked()
{
    qDebug() << "切换到电影模式";
    
    // 切换豆瓣管理器模式
    m_doubanManager->setMovieMode(true);
    m_doubanManager->setCurrentTag("热门");
    m_doubanPageStart = 0;
    
    // 更新按钮样式
    ui->movieButton->setStyleSheet(
        "QPushButton { "
        "background-color: #ff3c78; "
        "color: white; "
        "border: none; "
        "border-radius: 15px; "
        "padding: 6px 18px; "
        "font-size: 13px; "
        "font-weight: bold; "
        "}"
    );
    
    ui->tvButton->setStyleSheet(
        "QPushButton { "
        "background-color: transparent; "
        "color: #8599b2; "
        "border: 1px solid #333333; "
        "border-radius: 15px; "
        "padding: 6px 18px; "
        "font-size: 13px; "
        "} "
        "QPushButton:hover { "
        "background-color: #222222; "
        "color: white; "
        "}"
    );
    
    // 重新渲染标签
    renderDoubanTags();
    
    // 重新加载推荐
    m_doubanManager->fetchRecommendations("热门", 16, 0);
}

void MainWindow::onTvButtonClicked()
{
    qDebug() << "切换到电视剧模式";
    
    // 切换豆瓣管理器模式
    m_doubanManager->setMovieMode(false);
    m_doubanManager->setCurrentTag("热门");
    m_doubanPageStart = 0;
    
    // 更新按钮样式
    ui->tvButton->setStyleSheet(
        "QPushButton { "
        "background-color: #ff3c78; "
        "color: white; "
        "border: none; "
        "border-radius: 15px; "
        "padding: 6px 18px; "
        "font-size: 13px; "
        "font-weight: bold; "
        "}"
    );
    
    ui->movieButton->setStyleSheet(
        "QPushButton { "
        "background-color: transparent; "
        "color: #8599b2; "
        "border: 1px solid #333333; "
        "border-radius: 15px; "
        "padding: 6px 18px; "
        "font-size: 13px; "
        "} "
        "QPushButton:hover { "
        "background-color: #222222; "
        "color: white; "
        "}"
    );
    
    // 重新渲染标签
    renderDoubanTags();
    
    // 重新加载推荐
    m_doubanManager->fetchRecommendations("热门", 16, 0);
}

void MainWindow::onTagClicked(const QString& tag, QPushButton* button)
{
    qDebug() << "标签被点击:" << tag;
    
    // 更新豆瓣管理器的当前标签
    m_doubanManager->setCurrentTag(tag);
    mCurrentTag = tag;
    
    // 重新渲染标签（更新选中状态）
    renderDoubanTags();
    
    // 重新获取推荐数据
    m_doubanManager->fetchRecommendations(tag, 16, 0);
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    
    int w = this->width();
    int h = this->height();
    
    qDebug() << "[RESIZE]" << event->oldSize() << "->" << event->size() 
             << "maximized:" << isMaximized()
             << "centralVisible:" << (ui->centralwidget ? ui->centralwidget->isVisible() : false);
    
    // 如果子页面可见，更新其大小匹配窗口
    if (m_searchResultsPage && m_searchResultsPage->isVisible()) {
        m_searchResultsPage->setGeometry(0, 0, w, h);
    }
    if (m_videoPlayerPage && m_videoPlayerPage->isVisible()) {
        m_videoPlayerPage->setGeometry(0, 0, w, h);
    }
    
    // 重新定位首页绝对布局元素
    if (ui->centralwidget) {
        m_btnClose->move(w - 36, 0);
        m_btnMaximize->move(w - 72, 0);
        m_btnMinimize->move(w - 108, 0);
        m_appIconLabel->move(10, 3);
        m_appIconLabel->setFixedWidth(w >= 295 ? 95 : w >= 224 ? 24 : 0);
        m_btnClose->raise();
        m_btnMaximize->raise();
        m_btnMinimize->raise();
        m_appIconLabel->raise();
        
        // 历史按钮（左上角，避开窗口边缘）
        ui->btnHistory->setGeometry(16, 40, 44, 44);
        // 设置按钮（右上角，与控制按钮保持距离）
        ui->btnSettings->setGeometry(w - 56, 40, 44, 44);
        
        // Logo区域（居中）
        int logoAreaW = w;
        ui->logoArea->setGeometry(0, 60, logoAreaW, 100);
        // Logo文字居中
        int logoW = 300;
        ui->logoLabel->setGeometry((logoAreaW - logoW) / 2, 10, logoW, 45);
        ui->logoLabel->setAlignment(Qt::AlignCenter);
        // 副标题居中
        int sloganW = 300;
        ui->sloganLabel->setGeometry((logoAreaW - sloganW) / 2, 55, sloganW, 25);
        ui->sloganLabel->setAlignment(Qt::AlignCenter);
        
        // 搜索区域（居中，宽度自适应）
        int searchW = qMin(1000, w - 200);
        int searchX = (w - searchW) / 2;
        ui->searchArea->setGeometry(searchX, 170, searchW, 60);
        // 搜索区域内部元素
        ui->homeButton->setGeometry(0, 0, 80, 50);
        int inputW = searchW - 80 - 40 - 120;
        ui->searchInput->setGeometry(80, 0, inputW, 50);
        ui->clearSearchButton->setGeometry(80 + inputW, 0, 40, 50);
        ui->searchButton->setGeometry(80 + inputW + 40, 0, 120, 50);
        
        // 搜索历史区域
        ui->searchHistoryArea->setGeometry(searchX, 235, searchW, ui->searchHistoryArea->height());
        
        // 豆瓣区域（自适应宽度和高度，防止负值）
        int doubanX = 50;
        int doubanY = 290;
        int doubanW = qMax(200, w - 100);
        int doubanH = qMax(100, h - doubanY - 10);
        ui->doubanArea->setGeometry(doubanX, doubanY, doubanW, doubanH);
        // 豆瓣头部
        ui->doubanHeader->setGeometry(0, 0, doubanW, 90);
        ui->doubanTitle->setGeometry(0, 10, 120, 30);
        ui->typeSwitch->setGeometry(130, 10, 160, 30);
        ui->refreshButton->setGeometry(doubanW - 120, 10, 120, 30);
        ui->tagContainer->setGeometry(0, 48, qMax(100, doubanW - 140), 34);
        // 视频滚动区域
        ui->videoScrollArea->setGeometry(0, 95, doubanW, qMax(50, doubanH - 95));
    }
    
    // 确保控制按钮始终在最上层
    raiseControlButtons();
    
    // 强制刷新，防止resize后黑屏
    update();
}

bool MainWindow::eventFilter(QObject* obj, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        // 检查是否是视频卡片
        QVariant videoData = obj->property("videoData");
        if (videoData.isValid()) {
            models::VideoItem video = videoData.value<models::VideoItem>();
            onVideoCardDoubleClicked(video);
            return true; // 事件已处理
        }
        
        // 检查是否是豆瓣推荐卡片
        QVariant doubanTitle = obj->property("doubanTitle");
        if (doubanTitle.isValid()) {
            QString title = doubanTitle.toString();
            qDebug() << "豆瓣卡片点击搜索:" << title;
            ui->searchInput->setText(title);
            onSearchButtonClicked();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::onPlayVideo(const models::VideoItem& video)
{
    qDebug() << "播放视频:" << video.getTitle();
    onVideoSelectedFromSearch(video);
}

void MainWindow::onExportConfigClicked()
{
    // 导出配置到JSON文件
    QString filePath = QFileDialog::getSaveFileName(this, "导出配置", 
        "FFTV-Settings.json", "JSON文件 (*.json)");
    if (filePath.isEmpty()) return;
    
    QJsonObject config;
    config["name"] = "FFTV-Settings";
    config["time"] = QString::number(QDateTime::currentMSecsSinceEpoch());
    config["cfgVer"] = "1.0.0";
    
    QJsonObject data;
    data["enabledApis"] = QJsonArray::fromStringList(m_configManager->getEnabledApis());
    data["contentFilterEnabled"] = m_configManager->isContentFilterEnabled();
    data["adFilterEnabled"] = m_configManager->isAdFilterEnabled();
    data["doubanEnabled"] = m_configManager->isDoubanRecommendationEnabled();
    
    // 导出搜索历史
    QJsonArray searchHistory;
    for (const auto& item : m_searchHistoryManager->getHistory()) {
        searchHistory.append(item.text);
    }
    data["searchHistory"] = searchHistory;
    
    config["data"] = data;
    
    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(config).toJson());
        file.close();
        QMessageBox::information(this, "成功", "配置已导出到:\n" + filePath);
    } else {
        QMessageBox::warning(this, "失败", "无法写入文件");
    }
}

// 侧边栏按钮槽函数
void MainWindow::onCloseSettingsClicked()
{
    hideSettingsDrawer();
}

void MainWindow::onCloseHistoryClicked()
{
    hideHistoryDrawer();
}

void MainWindow::onClearHistoryClicked()
{
    int ret = QMessageBox::question(this, "确认", "确定要清空所有观看历史吗？",
                                   QMessageBox::Yes | QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        m_historyManager->clearHistory();
        // 刷新历史列表UI
        ui->historyList->clear();
        QMessageBox::information(this, "提示", "历史记录已清空");
    }
}

void MainWindow::onClearCacheClicked()
{
    openDownloads();
}

// 侧边栏动画和交互逻辑
void MainWindow::toggleHistoryDrawer()
{
    if (m_isHistoryVisible) {
        hideHistoryDrawer();
    } else {
        showHistoryDrawer();
    }
}

void MainWindow::toggleSettingsDrawer()
{
    if (m_isSettingsVisible) {
        hideSettingsDrawer();
    } else {
        showSettingsDrawer();
    }
}

void MainWindow::showHistoryDrawer()
{
    if (m_isHistoryVisible) return;
    if (m_historyAnimation->state() == QAbstractAnimation::Running)
        m_historyAnimation->stop();
    
    m_historySidebar->show();
    m_historySidebar->raise();
    
    QPoint startPos(-m_historySidebar->width(), 0);
    QPoint endPos(0, 0);
    
    m_historySidebar->move(startPos);
    
    // 每次显示时重新加载历史数据
    m_historySidebar->updateHistoryList();
    
    m_historyAnimation->setDuration(300);
    m_historyAnimation->setStartValue(startPos);
    m_historyAnimation->setEndValue(endPos);
    m_historyAnimation->setEasingCurve(QEasingCurve::OutCubic);
    
    m_historyAnimation->start();
    m_isHistoryVisible = true;
}

void MainWindow::hideHistoryDrawer()
{
    if (!m_isHistoryVisible) return;
    if (m_historyAnimation->state() == QAbstractAnimation::Running)
        m_historyAnimation->stop();
    
    QPoint startPos(0, 0);
    QPoint endPos(-m_historySidebar->width(), 0);
    
    m_historyAnimation->setDuration(300);
    m_historyAnimation->setStartValue(startPos);
    m_historyAnimation->setEndValue(endPos);
    m_historyAnimation->setEasingCurve(QEasingCurve::InCubic);
    
    m_isHistoryVisible = false;
    m_historyAnimation->start();
}

void MainWindow::showSettingsDrawer()
{
    qDebug() << "=== 显示设置抽屉 ===";
    qDebug() << "窗口宽度:" << this->width();
    qDebug() << "侧边栏宽度:" << m_settingsSidebar->width();
    
    if (m_isSettingsVisible) return;
    if (m_settingsAnimation->state() == QAbstractAnimation::Running)
        m_settingsAnimation->stop();
    
    m_settingsSidebar->show();
    m_settingsSidebar->raise();
    
    QPoint startPos(this->width(), 0);
    QPoint endPos(this->width() - m_settingsSidebar->width(), 0);
    
    qDebug() << "起始位置:" << startPos;
    qDebug() << "结束位置:" << endPos;
    
    m_settingsSidebar->move(startPos);
    
    m_settingsAnimation->setDuration(300);
    m_settingsAnimation->setStartValue(startPos);
    m_settingsAnimation->setEndValue(endPos);
    m_settingsAnimation->setEasingCurve(QEasingCurve::OutCubic);
    
    m_settingsAnimation->start();
    m_isSettingsVisible = true;
}

void MainWindow::hideSettingsDrawer()
{
    if (!m_isSettingsVisible) return;
    if (m_settingsAnimation->state() == QAbstractAnimation::Running)
        m_settingsAnimation->stop();
    
    QPoint startPos(this->width() - m_settingsSidebar->width(), 0);
    QPoint endPos(this->width(), 0);
    
    m_settingsAnimation->setDuration(300);
    m_settingsAnimation->setStartValue(startPos);
    m_settingsAnimation->setEndValue(endPos);
    m_settingsAnimation->setEasingCurve(QEasingCurve::InCubic);
    
    m_isSettingsVisible = false;
    m_settingsAnimation->start();
}

// 侧边栏信号处理
void MainWindow::onClearHistoryRequested()
{
    int ret = QMessageBox::question(this, "确认", "确定要清空所有观看历史吗？",
                                   QMessageBox::Yes | QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        m_historySidebar->clearHistory();
        QMessageBox::information(this, "提示", "历史记录已清空");
    }
}

void MainWindow::onSettingsChanged()
{
    qDebug() << "设置已更改";
    // 可以在这里重新加载配置或更新UI
}

void MainWindow::onImportConfigRequested()
{
    QString filePath = QFileDialog::getOpenFileName(this, "导入配置",
        QString(), "JSON文件 (*.json)");
    if (filePath.isEmpty()) return;
    
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "失败", "无法读取文件");
        return;
    }
    
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    
    if (doc.isNull() || !doc.isObject()) {
        QMessageBox::warning(this, "失败", "配置文件格式不正确");
        return;
    }
    
    QJsonObject config = doc.object();
    if (config["name"].toString() != "FFTV-Settings" && config["name"].toString() != "LibreTV-Settings") {
        QMessageBox::warning(this, "失败", "不是有效的FFTV配置文件");
        return;
    }
    
    QJsonObject data = config["data"].toObject();
    
    // 恢复API选择
    QJsonArray apis = data["enabledApis"].toArray();
    QStringList enabledApis;
    for (const QJsonValue& v : apis) {
        enabledApis.append(v.toString());
    }
    m_configManager->setEnabledApis(enabledApis);
    
    // 恢复功能开关
    if (data.contains("contentFilterEnabled"))
        m_configManager->setContentFilterEnabled(data["contentFilterEnabled"].toBool());
    if (data.contains("adFilterEnabled"))
        m_configManager->setAdFilterEnabled(data["adFilterEnabled"].toBool());
    if (data.contains("doubanEnabled"))
        m_configManager->setDoubanRecommendationEnabled(data["doubanEnabled"].toBool());
    
    // 恢复搜索历史
    if (data.contains("searchHistory")) {
        QJsonArray history = data["searchHistory"].toArray();
        for (const QJsonValue& v : history) {
            m_searchHistoryManager->addSearch(v.toString());
        }
    }
    
    QMessageBox::information(this, "成功", "配置已导入，部分设置可能需要重启生效");
}

void MainWindow::onExportConfigRequested()
{
    onExportConfigClicked();
}

void MainWindow::onClearCacheRequested()
{
    openDownloads();
}

// 新页面跳转方法
void MainWindow::showHomePage()
{
    cancelHistoryResume();
    qDebug() << "显示主页";
    
    // 隐藏侧边栏
    hideAllSidebars();
    
    // 取消正在进行的搜索
    cancelCurrentSearch();
    
    // 隐藏其他页面
    m_searchResultsPage->hide();
    m_videoPlayerPage->hide();
    if (m_videoDetailDialog) {
        m_videoDetailDialog->reject();
        m_videoDetailDialog = nullptr;
    }
    
    // 显示主页（通过显示原始的centralwidget）
    ui->centralwidget->show();
    
    // 确保控制按钮始终在最上层
    raiseControlButtons();
    qDebug() << "主页已显示";
}

void MainWindow::raiseControlButtons()
{
    ui->btnHistory->raise();
    ui->btnSettings->raise();
    m_appIconLabel->raise();
    m_btnMinimize->raise();
    m_btnMaximize->raise();
    m_btnClose->raise();
}

void MainWindow::showSearchResultsPage(const QString& query)
{
    qDebug() << "显示搜索结果页面:" << query;
    
    // 隐藏侧边栏
    hideAllSidebars();
    
    // 隐藏其他页面
    ui->centralwidget->hide();  // 隐藏主页
    m_videoPlayerPage->hide();
    if (m_videoDetailDialog) {
        m_videoDetailDialog->reject();
        m_videoDetailDialog = nullptr;
    }
    
    // 设置搜索查询并显示加载状态
    m_searchResultsPage->setSearchQuery(query);
    m_searchResultsPage->showLoading();
    
    // 动态匹配窗口大小并显示搜索结果页面
    m_searchResultsPage->setGeometry(0, 0, this->width(), this->height());
    m_searchResultsPage->show();
    m_searchResultsPage->raise();
    
    // 确保控制按钮始终在最上层
    raiseControlButtons();
    
    qDebug() << "SearchResultsPage 已显示，大小:" << m_searchResultsPage->size();
}

void MainWindow::showVideoPlayerPage(const models::VideoItem& video)
{
    cancelHistoryResume();
    if (m_videoPlayerPage->isVisible()) m_videoPlayerPage->saveCurrentProgress();
    hideAllSidebars();
    m_lastPlayedVideo = video;
    ui->centralwidget->hide();  // 隐藏主页
    m_searchResultsPage->hide();
    
    // 动态匹配窗口大小并显示播放页面
    m_videoPlayerPage->setGeometry(0, 0, this->width(), this->height());
    m_videoPlayerPage->setVideoInfo(video);
    m_videoPlayerPage->show();
    m_videoPlayerPage->raise();
    
    // 确保控制按钮始终在最上层
    raiseControlButtons();
}

void MainWindow::onVideoSelectedFromSearch(const models::VideoItem& video)
{
    cancelHistoryResume();
    qDebug() << "从搜索结果选择视频:" << video.getTitle();
    
    // 创建并显示详情对话框
    if (m_videoDetailDialog) {
        m_videoDetailDialog->close();
        m_videoDetailDialog->deleteLater();
        m_videoDetailDialog = nullptr;
    }
    m_videoDetailDialog = new VideoDetailDialog(this);
    
    // 设置对话框大小并居中
    int dlgW = qMin(750, this->width() - 40);
    int dlgH = qMin(550, this->height() - 40);
    m_videoDetailDialog->setFixedSize(dlgW, dlgH);
    m_videoDetailDialog->move(
        this->x() + (this->width() - dlgW) / 2,
        this->y() + (this->height() - dlgH) / 2
    );
    
    m_videoDetailDialog->setVideoInfo(video);
    
    // 连接对话框信号
    connect(m_videoDetailDialog, &VideoDetailDialog::playRequested,
            this, &MainWindow::showVideoPlayerPage);
    connect(m_videoDetailDialog, &VideoDetailDialog::copyLinkRequested,
            [](const QString& link) {
                qDebug() << "复制链接:" << link;
                QApplication::clipboard()->setText(link);
            });
    // 对话框关闭时自动清理（加 nullptr 保护防止重复触发）
    connect(m_videoDetailDialog, &QDialog::finished, this, [this]() {
        qDebug() << "详情对话框已关闭";
        if (m_videoDetailDialog) {
            m_videoDetailDialog->deleteLater();
            m_videoDetailDialog = nullptr;
        }
    });
    
    // 使用 open() 而非 exec()，避免嵌套事件循环导致卡死
    m_videoDetailDialog->open();
}

void MainWindow::onVideoCardDoubleClicked(const models::VideoItem& video)
{
    qDebug() << "双击视频卡片:" << video.getTitle();
    
    // 直接跳转到播放页面
    showVideoPlayerPage(video);
}

// 豆瓣推荐相关方法
void MainWindow::loadDoubanRecommendations()
{
    qDebug() << "加载豆瓣推荐...";
    m_doubanManager->fetchRecommendations();
}

QWidget* MainWindow::createDoubanCard(const models::DoubanItem& item)
{
    // 创建豆瓣推荐卡片
    auto card = new QWidget();
    card->setStyleSheet(
        "QWidget { "
        "background: #111111; "
        "border: 1px solid #333333; "
        "border-radius: 8px; "
        "} "
        "QWidget:hover { "
        "background: #222222; "
        "border-color: #555555; "
        "}"
    );
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumSize(160, 280);
    card->setMaximumSize(160, 280);
    
    auto layout = new QVBoxLayout(card);
    layout->setSpacing(8);
    layout->setContentsMargins(0, 0, 0, 0);
    
    // 封面容器（用于显示图片和评分）
    auto coverContainer = new QWidget();
    coverContainer->setFixedSize(160, 240);
    auto coverLayout = new QVBoxLayout(coverContainer);
    coverLayout->setContentsMargins(0, 0, 0, 0);
    coverLayout->setSpacing(0);
    
    // 封面图片
    auto coverLabel = new QLabel();
    coverLabel->setFixedSize(160, 240);
    coverLabel->setScaledContents(true);
    coverLabel->setStyleSheet(
        "QLabel { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:1, "
        "stop:0 #1a1a1a, stop:1 #2a2a2a); "
        "border-radius: 8px 8px 0 0; "
        "}"
    );
    
    // 下载并显示封面图片
    QString coverUrl = item.getCoverUrl().toString();
    if (!coverUrl.isEmpty()) {
        QNetworkRequest request(coverUrl);
        request.setRawHeader("Referer", "https://movie.douban.com/");
        request.setRawHeader("User-Agent", "Mozilla/5.0");
        
        QNetworkReply* reply = m_doubanManager->networkManager()->get(request);
        connect(reply, &QNetworkReply::finished, [coverLabel, reply]() {
            if (reply->error() == QNetworkReply::NoError) {
                QByteArray data = reply->readAll();
                QPixmap pixmap;
                pixmap.loadFromData(data);
                if (!pixmap.isNull()) {
                    coverLabel->setPixmap(pixmap);
                }
            }
            reply->deleteLater();
        });
    } else {
        // 如果没有封面URL，显示默认文字
        coverLabel->setText("豆瓣推荐");
        coverLabel->setAlignment(Qt::AlignCenter);
        coverLabel->setStyleSheet(
            coverLabel->styleSheet() + 
            "color: #FFD700; font-size: 14px; font-weight: bold;"
        );
    }
    
    // 评分标签（覆盖在封面左下角）
    auto ratingOverlay = new QLabel(coverLabel);
    ratingOverlay->setGeometry(5, 215, 60, 20);
    
    QString ratingText;
    if (item.getRating() > 0) {
        ratingText = QString("★ %1").arg(item.getRating(), 0, 'f', 1);
    } else {
        ratingText = "暂无评分";
    }
    
    ratingOverlay->setText(ratingText);
    ratingOverlay->setStyleSheet(
        "QLabel { "
        "background: rgba(0, 0, 0, 0.7); "
        "color: #FFD700; "
        "font-size: 11px; "
        "font-weight: bold; "
        "padding: 2px 4px; "
        "border-radius: 3px; "
        "}"
    );
    
    coverLayout->addWidget(coverLabel);
    layout->addWidget(coverContainer);
    
    // 标题按钮（点击可搜索）
    auto titleButton = new QPushButton(item.getTitle());
    titleButton->setStyleSheet(
        "QPushButton { "
        "background: transparent; "
        "color: white; "
        "font-size: 12px; "
        "font-weight: bold; "
        "border: none; "
        "padding: 4px 8px; "
        "text-align: center; "
        "} "
        "QPushButton:hover { "
        "color: #ff3c78; "
        "}"
    );
    titleButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    
    // 使用省略号处理过长标题
    QFontMetrics metrics(titleButton->font());
    QString elidedText = metrics.elidedText(item.getTitle(), Qt::ElideRight, 150);
    titleButton->setText(elidedText);
    titleButton->setToolTip(item.getTitle());
    
    // 连接按钮点击事件：填充搜索框并执行搜索
    connect(titleButton, &QPushButton::clicked, this, [this, item]() {
        QString title = item.getTitle();
        qDebug() << "豆瓣卡片点击搜索:" << title;
        ui->searchInput->setText(title);
        onSearchButtonClicked();
    });
    
    layout->addWidget(titleButton);
    
    // 让整个卡片可点击：存储标题用于事件过滤
    card->setProperty("doubanTitle", item.getTitle());
    card->installEventFilter(this);
    
    // 让封面和评分等子控件对鼠标事件透明（标题按钮除外），点击穿透到卡片
    coverContainer->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    coverLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    ratingOverlay->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    
    return card;
}

// 豆瓣信号处理槽函数
void MainWindow::onDoubanRecommendationsReceived(const QList<models::DoubanItem>& items)
{
    qDebug() << "收到豆瓣推荐数据:" << items.size() << "个";
    
    if (items.isEmpty()) {
        qDebug() << "警告：豆瓣推荐数据为空";
        return;
    }
    
    renderDoubanCards(items);
}

void MainWindow::onDoubanMovieTagsReceived(const QStringList& tags)
{
    qDebug() << "收到豆瓣电影标签:" << tags;
    // 更新电影标签显示
}

void MainWindow::onDoubanTvTagsReceived(const QStringList& tags)
{
    qDebug() << "收到豆瓣电视剧标签:" << tags;
    // 更新电视剧标签显示
}

void MainWindow::onDoubanErrorOccurred(const QString& error)
{
    qDebug() << "豆瓣错误:" << error;
    // 静默处理豆瓣错误，不弹窗打扰用户
}

void MainWindow::onDoubanLoadingStarted()
{
    qDebug() << "豆瓣加载开始";
    
    // 显示加载提示
    
    // 清空当前显示，显示加载提示
    renderDoubanCards(QList<models::DoubanItem>());  // 传入空列表显示"正在加载..."
}

void MainWindow::onDoubanLoadingFinished()
{
    qDebug() << "豆瓣加载完成";
    // 可以隐藏加载指示器
}

void MainWindow::renderDoubanTags()
{
    qDebug() << "渲染豆瓣标签...";
    
    auto tagContainer = ui->tagContainer;
    if (!tagContainer) {
        qDebug() << "tagContainer 未找到！";
        return;
    }
    
    // 获取或创建水平布局
    QHBoxLayout* tagLayout = qobject_cast<QHBoxLayout*>(tagContainer->layout());
    if (!tagLayout) {
        tagLayout = new QHBoxLayout(tagContainer);
        tagLayout->setSpacing(8);
        tagLayout->setContentsMargins(0, 0, 0, 0);
        tagContainer->setLayout(tagLayout);
    }
    
    // 清空现有标签
    QLayoutItem* item;
    while ((item = tagLayout->takeAt(0)) != nullptr) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }
    
    // 获取当前模式的标签列表
    QStringList tags;
    if (m_doubanManager->isMovieMode()) {
        // 电影标签
        tags << "热门" << "最新" << "经典" << "豆瓣高分" << "冷门佳片" 
             << "华语" << "欧美" << "韩国" << "日本" 
             << "动作" << "喜剧" << "爱情" << "科幻" << "悬疑" << "恐怖" << "治愈";
    } else {
        // 电视剧标签
        tags << "热门" << "美剧" << "英剧" << "韩剧" << "日剧" 
             << "国产剧" << "港剧" << "日本动画" << "综艺" << "纪录片";
    }
    
    QString currentTag = m_doubanManager->getCurrentTag();
    
    // 添加标签按钮
    for (const QString& tag : tags) {
        auto tagButton = new QPushButton(tag);
        tagButton->setCursor(Qt::PointingHandCursor);
        tagButton->setMinimumHeight(26);
        
        // 根据是否选中设置样式
        if (tag == currentTag) {
            // 选中样式
            tagButton->setStyleSheet(
                "QPushButton { "
                "background: #ff3c78; "
                "color: white; "
                "font-size: 12px; "
                "font-weight: bold; "
                "border: 1px solid white; "
                "border-radius: 13px; "
                "padding: 4px 12px; "
                "} "
                "QPushButton:hover { "
                "background: #ff5c98; "
                "}"
            );
        } else {
            // 未选中样式
            tagButton->setStyleSheet(
                "QPushButton { "
                "background: #1a1a1a; "
                "color: #8599b2; "
                "font-size: 12px; "
                "border: 1px solid #333333; "
                "border-radius: 13px; "
                "padding: 4px 12px; "
                "} "
                "QPushButton:hover { "
                "background: #ff3c78; "
                "color: white; "
                "border-color: white; "
                "}"
            );
        }
        
        // 连接点击事件
        connect(tagButton, &QPushButton::clicked, this, [this, tag, tagButton]() {
            onTagClicked(tag, tagButton);
        });
        
        tagLayout->addWidget(tagButton);
    }
    
    // 添加弹性空间，把标签推到左侧
    tagLayout->addStretch();
    
    qDebug() << "成功渲染" << tags.size() << "个标签，当前选中:" << currentTag;
}

void MainWindow::renderDoubanCards(const QList<models::DoubanItem>& items)
{
    qDebug() << "渲染豆瓣卡片:" << items.size() << "个";
    
    // 获取豆瓣视频容器（这里假设我们使用videoContainer来显示）
    auto videoContainer = ui->videoContainer;
    if (!videoContainer) {
        qDebug() << "videoContainer not found!";
        return;
    }
    
    auto gridLayout = qobject_cast<QGridLayout*>(videoContainer->layout());
    
    // 如果没有布局，创建一个
    if (!gridLayout) {
        gridLayout = new QGridLayout(videoContainer);
        gridLayout->setSpacing(15);
        gridLayout->setContentsMargins(0, 0, 0, 0);
        videoContainer->setLayout(gridLayout);
    }
    
    // 清除现有项目
    QLayoutItem* item;
    while ((item = gridLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }
    
    // 如果数据为空，显示加载提示
    if (items.isEmpty()) {
        auto loadingLabel = new QLabel("正在加载豆瓣推荐...");
        loadingLabel->setStyleSheet(
            "QLabel { "
            "color: #8599b2; "
            "font-size: 16px; "
            "padding: 40px; "
            "}"
        );
        loadingLabel->setAlignment(Qt::AlignCenter);
        gridLayout->addWidget(loadingLabel, 0, 0, 1, 6);
        qDebug() << "显示加载提示";
        return;
    }
    
    // 简化日志
    qDebug() << "豆瓣推荐" << items.size() << "项";
    
    // 计算列数（根据窗口宽度）
    int columns = 6;  // 默认6列
    int row = 0, col = 0;
    
    // 添加豆瓣卡片
    for (int i = 0; i < items.size() && i < 18; ++i) {  // 最多显示18个
        const auto& doubanItem = items[i];
        auto doubanCard = createDoubanCard(doubanItem);
        gridLayout->addWidget(doubanCard, row, col);
        
        col++;
        if (col >= columns) {
            col = 0;
            row++;
        }
    }
    
    qDebug() << "成功渲染" << qMin(items.size(), 18) << "个豆瓣推荐卡片";
}

// ==================== 搜索历史相关功能 ====================

void MainWindow::renderSearchHistory()
{
    qDebug() << "渲染搜索历史...";
    
    auto historyArea = ui->searchHistoryArea;
    if (!historyArea) {
        qDebug() << "searchHistoryArea 未找到！";
        return;
    }
    
    // 获取搜索历史
    auto history = m_searchHistoryManager->getHistory();
    
    if (history.isEmpty()) {
        // 如果没有历史，隐藏区域
        historyArea->setFixedHeight(0);
        historyArea->hide();
        return;
    }
    
    // 显示历史区域
    historyArea->show();
    
    // 获取或创建布局
    QVBoxLayout* mainLayout = qobject_cast<QVBoxLayout*>(historyArea->layout());
    if (!mainLayout) {
        mainLayout = new QVBoxLayout(historyArea);
        mainLayout->setSpacing(8);
        mainLayout->setContentsMargins(0, 0, 0, 0);
        historyArea->setLayout(mainLayout);
    }
    
    // 清空现有内容
    QLayoutItem* item;
    while ((item = mainLayout->takeAt(0)) != nullptr) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }
    
    // 创建标题和清除按钮容器
    auto headerContainer = new QWidget();
    auto headerLayout = new QHBoxLayout(headerContainer);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(10);
    
    // 添加"最近搜索:"标签
    auto titleLabel = new QLabel("最近搜索:");
    titleLabel->setStyleSheet(
        "QLabel { "
        "color: #8599b2; "
        "font-size: 14px; "
        "}"
    );
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    
    // 添加清除历史按钮
    auto clearButton = new QPushButton("清除搜索历史");
    clearButton->setStyleSheet(
        "QPushButton { "
        "background: transparent; "
        "color: #8599b2; "
        "font-size: 12px; "
        "border: none; "
        "padding: 2px 8px; "
        "} "
        "QPushButton:hover { "
        "color: white; "
        "}"
    );
    connect(clearButton, &QPushButton::clicked, this, &MainWindow::onClearSearchHistory);
    headerLayout->addWidget(clearButton);
    
    mainLayout->addWidget(headerContainer);
    
    // 创建标签容器
    auto tagsContainer = new QWidget();
    auto tagsLayout = new QHBoxLayout(tagsContainer);
    tagsLayout->setContentsMargins(0, 0, 0, 0);
    tagsLayout->setSpacing(8);
    
    // 添加历史标签
    for (const auto& historyItem : history) {
        // 创建标签容器
        auto tagWidget = new QWidget();
        tagWidget->setStyleSheet(
            "QWidget { "
            "background: #1a1a1a; "
            "border: 1px solid #333333; "
            "border-radius: 15px; "
            "} "
            "QWidget:hover { "
            "background: #222222; "
            "border-color: #ffffff; "
            "}"
        );
        
        auto tagLayout = new QHBoxLayout(tagWidget);
        tagLayout->setContentsMargins(10, 4, 10, 4);
        tagLayout->setSpacing(8);
        
        // 文字按钮（点击搜索）
        auto textButton = new QPushButton(historyItem.text);
        textButton->setStyleSheet(
            "QPushButton { "
            "background: transparent; "
            "color: #8599b2; "
            "font-size: 12px; "
            "border: none; "
            "padding: 0px; "
            "} "
            "QPushButton:hover { "
            "color: white; "
            "}"
        );
        textButton->setCursor(Qt::PointingHandCursor);
        
        QString query = historyItem.text;
        connect(textButton, &QPushButton::clicked, this, [this, query]() {
            onSearchHistoryTagClicked(query);
        });
        
        tagLayout->addWidget(textButton);
        
        // 删除按钮
        auto deleteButton = new QPushButton("✕");
        deleteButton->setStyleSheet(
            "QPushButton { "
            "background: transparent; "
            "color: #666666; "
            "font-size: 14px; "
            "border: none; "
            "padding: 0px; "
            "min-width: 16px; "
            "max-width: 16px; "
            "} "
            "QPushButton:hover { "
            "color: #ff3c78; "
            "}"
        );
        deleteButton->setCursor(Qt::PointingHandCursor);
        connect(deleteButton, &QPushButton::clicked, this, [this, query]() {
            onRemoveSearchHistoryItem(query);
        });
        
        tagLayout->addWidget(deleteButton);
        
        tagsLayout->addWidget(tagWidget);
    }
    
    tagsLayout->addStretch();
    mainLayout->addWidget(tagsContainer);
    
    // 调整高度
    int totalHeight = 60; // 标题 + 标签 + 间距
    historyArea->setFixedHeight(totalHeight);
    
    qDebug() << "渲染搜索历史完成，共" << history.size() << "条";
}

void MainWindow::showSearchHistory()
{
    auto historyArea = ui->searchHistoryArea;
    if (historyArea && !m_searchHistoryManager->getHistory().isEmpty()) {
        historyArea->show();
    }
}

void MainWindow::hideSearchHistory()
{
    auto historyArea = ui->searchHistoryArea;
    if (historyArea) {
        historyArea->hide();
    }
}

void MainWindow::onSearchHistoryTagClicked(const QString& query)
{
    qDebug() << "搜索历史标签点击:" << query;
    
    // 填充搜索框
    ui->searchInput->setText(query);
    
    // 执行搜索
    onSearchButtonClicked();
}

void MainWindow::onRemoveSearchHistoryItem(const QString& query)
{
    qDebug() << "删除搜索历史:" << query;
    m_searchHistoryManager->removeSingleHistory(query);
}

void MainWindow::onClearSearchHistory()
{
    qDebug() << "清空搜索历史";
    
    int ret = QMessageBox::question(this, "确认", "确定要清空所有搜索历史吗？",
                                   QMessageBox::Yes | QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        m_searchHistoryManager->clearHistory();
        QMessageBox::information(this, "提示", "搜索历史已清空");
    }
}

// ==================== 侧边栏控制 ====================

void MainWindow::hideAllSidebars()
{
    if (m_isHistoryVisible) hideHistoryDrawer();
    if (m_isSettingsVisible) hideSettingsDrawer();
}

void MainWindow::mousePressEvent(QMouseEvent* event)
{
    // 点击侧边栏以外的区域时自动隐藏侧边栏
    if (m_isHistoryVisible) {
        QRect historyRect = m_historySidebar->geometry();
        if (!historyRect.contains(event->pos())) {
            hideHistoryDrawer();
        }
    }
    if (m_isSettingsVisible) {
        QRect settingsRect = m_settingsSidebar->geometry();
        if (!settingsRect.contains(event->pos())) {
            hideSettingsDrawer();
        }
    }
    
    // 无边框窗口拖拽：顶部40px区域可拖动，但排除控制按钮区域
    if (event->button() == Qt::LeftButton && event->pos().y() <= 40) {
        // 排除右上角窗口控制按钮区域（最右108px）
        if (event->pos().x() < width() - 110) {
            m_dragging = true;
            m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
            event->accept();
            return;
        }
    }
    QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        if (isMaximized()) {
            // 从最大化状态拖出：还原窗口并调整位置
            QSize normalSize = this->normalGeometry().size();
            if (normalSize.width() <= 0) normalSize = QSize(1400, 900);
            double ratio = (double)event->pos().x() / width();
            showNormal();
            m_btnMaximize->setText("☐");
            // 使用还原后的实际宽度计算位置
            int restoredW = this->width();
            QPoint newPos = event->globalPosition().toPoint();
            newPos.setX(newPos.x() - restoredW * ratio);
            newPos.setY(newPos.y() - 20);
            move(newPos);
            m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
            qDebug() << "[DRAG] 从最大化还原, 新尺寸:" << this->size() << "新位置:" << newPos;
        } else {
            move(event->globalPosition().toPoint() - m_dragPos);
        }
        event->accept();
        return;
    }
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent* event)
{
    m_dragging = false;
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent* event)
{
    // 拖动中不处理双击，防止快速拖动触发最大化
    if (m_dragging) {
        event->ignore();
        return;
    }
    // 双击顶部区域切换最大化，排除控制按钮区域
    if (event->pos().y() <= 40 && event->pos().x() < width() - 110) {
        if (isMaximized()) {
            showNormal();
            m_btnMaximize->setText("☐");
        } else {
            showMaximized();
            m_btnMaximize->setText("❐");
        }
        event->accept();
        return;
    }
    QMainWindow::mouseDoubleClickEvent(event);
}

// ==================== 搜索控制 ====================

void MainWindow::cancelCurrentSearch()
{
    if (m_isSearching) {
        qDebug() << "取消当前搜索";
        m_isSearching = false;
        m_videoManager->cancelSearch();
        resetSearchUI();
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (isFullScreen() && m_videoPlayerPage->isVisible()) {
        event->ignore();
        QMetaObject::invokeMethod(m_videoPlayerPage, "onFullscreenButtonClicked");
        return;
    }
    if (m_videoPlayerPage) {
        m_videoPlayerPage->saveCurrentProgress();
    }
    QMainWindow::closeEvent(event);
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        
        switch (msg->message) {
        case WM_NCCALCSIZE: {
            // 无边框窗口仍需支持 Aero Snap。
            if (msg->wParam == TRUE) {
                NCCALCSIZE_PARAMS* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                // 最大化时需要减去边框宽度，否则会超出屏幕
                if (isMaximized()) {
                    HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi;
                    mi.cbSize = sizeof(mi);
                    GetMonitorInfo(monitor, &mi);
                    params->rgrc[0] = mi.rcWork;
                }
                *result = 0;
                return true;
            }
            break;
        }
        case WM_GETMINMAXINFO: {
            if (isFullScreen()) break;
            MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(msg->lParam);
            HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi;
            mi.cbSize = sizeof(mi);
            GetMonitorInfo(monitor, &mi);
            mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
            mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
            mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
            mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            *result = 0;
            return true;
        }
        case WM_SIZE: {
            // 检测Windows Snap导致的最大化/还原，同步按钮状态
            if (msg->wParam == SIZE_MAXIMIZED) {
                m_btnMaximize->setText("❐");
            } else if (msg->wParam == SIZE_RESTORED) {
                m_btnMaximize->setText("☐");
            }
            QTimer::singleShot(0, this, [this]() {
                update();
                if (ui->centralwidget && ui->centralwidget->isVisible()) {
                    ui->centralwidget->update();
                }
            });
            break;
        }
        case WM_NCHITTEST: {
            if (!isMaximized() && !isFullScreen()) {
                const int borderWidth = qRound(7 * devicePixelRatioF());
                RECT winRect;
                GetWindowRect(msg->hwnd, &winRect);
                long x = (long)(short)LOWORD(msg->lParam);
                long y = (long)(short)HIWORD(msg->lParam);
                bool left = x >= winRect.left && x < winRect.left + borderWidth;
                bool right = x < winRect.right && x >= winRect.right - borderWidth;
                bool top = y >= winRect.top && y < winRect.top + borderWidth;
                bool bottom = y < winRect.bottom && y >= winRect.bottom - borderWidth;
                if (top && left) { *result = HTTOPLEFT; return true; }
                if (top && right) { *result = HTTOPRIGHT; return true; }
                if (bottom && left) { *result = HTBOTTOMLEFT; return true; }
                if (bottom && right) { *result = HTBOTTOMRIGHT; return true; }
                if (left) { *result = HTLEFT; return true; }
                if (right) { *result = HTRIGHT; return true; }
                if (top) { *result = HTTOP; return true; }
                if (bottom) { *result = HTBOTTOM; return true; }
            }
            break;
        }
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::resetSearchUI()
{
    // 恢复首页搜索按钮
    ui->searchButton->setEnabled(true);
    ui->searchButton->setText("搜索");
}
