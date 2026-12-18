#include "SearchResultsPage.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QDebug>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QPixmap>
#include <QScrollBar>

SearchResultsPage::SearchResultsPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::SearchResultsPage)
    , m_videoManager(new VideoManager(this))
    , m_historyManager(nullptr)
{
    ui->setupUi(this);
    setupConnections();
    qDebug() << "SearchResultsPage created";
}

SearchResultsPage::~SearchResultsPage()
{
    delete ui;
}

void SearchResultsPage::setSearchQuery(const QString& query)
{
    m_currentQuery = query;
    ui->searchInput->setText(query);
    ui->resultsTitle->setText(QString("搜索结果: %1").arg(query));
}

void SearchResultsPage::loadSearchResults(const QList<models::VideoItem>& videos)
{
    if (videos.isEmpty()) return;
    // 搜索管理器追加新源的结果，已显示的卡片保留封面请求和滚动位置。
    const qsizetype start = m_currentVideos.size();
    m_currentVideos = videos;
    appendVideoCards(start);
    ui->resultsCount->setText(QString("%1 个结果").arg(videos.size()));
    ui->searchButton->setEnabled(true);
    ui->searchButton->setText("搜索");
}

void SearchResultsPage::setupConnections()
{
    connect(ui->homeButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onHomeButtonClicked);
    connect(ui->searchButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onSearchButtonClicked);
    connect(ui->clearSearchButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onClearSearchButtonClicked);
    connect(ui->settingsButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onSettingsButtonClicked);
    connect(ui->historyButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onHistoryButtonClicked);
    connect(ui->clearHistoryButton, &QPushButton::clicked, 
            this, &SearchResultsPage::onClearHistoryButtonClicked);
    connect(ui->recentTag1, &QPushButton::clicked, 
            this, &SearchResultsPage::onRecentTagClicked);
    connect(ui->recentTag2, &QPushButton::clicked, 
            this, &SearchResultsPage::onRecentTagClicked);
    
    // 连接本地 VideoManager 的搜索结果信号，使页面内搜索能刷新结果
    connect(m_videoManager, &VideoManager::searchResultsReady,
            this, &SearchResultsPage::loadSearchResults);
    connect(m_videoManager, &VideoManager::errorOccurred,
            this, &SearchResultsPage::showError);
    connect(m_videoManager, &VideoManager::searchFinished,
            this, &SearchResultsPage::finishSearch);
    connect(ui->searchInput, &QLineEdit::returnPressed,
            this, &SearchResultsPage::onSearchButtonClicked);
}

void SearchResultsPage::appendVideoCards(qsizetype start)
{
    const int maxColumns = 2;
    if (start > 0) delete ui->resultsGrid->takeAt(ui->resultsGrid->count() - 1);
    for (qsizetype i = start; i < m_currentVideos.size(); ++i) {
        auto* videoCard = createVideoCard(m_currentVideos.at(i));
        videoCard->setProperty("videoIndex", i);
        videoCard->installEventFilter(this);
        videoCard->setCursor(Qt::PointingHandCursor);
        ui->resultsGrid->addWidget(videoCard, i / maxColumns, i % maxColumns);
    }
    auto* spacer = new QSpacerItem(0, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
    ui->resultsGrid->addItem(spacer, (m_currentVideos.size() + maxColumns - 1) / maxColumns, 0, 1, maxColumns);
}

QWidget* SearchResultsPage::createVideoCard(const models::VideoItem& video)
{
    auto card = new QWidget();
    card->setStyleSheet(
        "QWidget { "
        "background: #0d1e31; "
        "border: 1px solid #182f49; "
        "border-radius: 8px; "
        "} "
        "QWidget:hover { "
        "border-color: #60ccff; "
        "background: #132840; "
        "}"
    );
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumHeight(180);
    card->setMaximumHeight(180);
    
    // 主布局：水平排列（图片在左，信息在右）
    auto mainLayout = new QHBoxLayout(card);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    
    // 封面图片（左侧）
    auto coverLabel = new QLabel();
    coverLabel->setFixedSize(120, 180);
    coverLabel->setScaledContents(false);
    coverLabel->setAlignment(Qt::AlignCenter);
    coverLabel->setStyleSheet(
        "QLabel { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:1, "
        "stop:0 #132840, stop:1 #223b57); "
        "border-radius: 8px 0 0 8px; "
        "color: #46637f; "
        "font-size: 12px; "
        "}"
    );
    coverLabel->setText("🎬");
    
    QString coverUrl = video.getCoverImageUrl();
    if (!coverUrl.isEmpty()) {
        QNetworkAccessManager* netManager = new QNetworkAccessManager(card);
        QNetworkRequest request(coverUrl);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setRawHeader("Referer", "https://movie.douban.com/");
        request.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
        
        QNetworkReply* reply = netManager->get(request);
        connect(reply, &QNetworkReply::finished, coverLabel, [coverLabel, reply]() {
            if (reply->error() == QNetworkReply::NoError) {
                QByteArray data = reply->readAll();
                QPixmap pixmap;
                if (pixmap.loadFromData(data)) {
                    QPixmap scaledPixmap = pixmap.scaled(120, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                    // 居中裁切
                    int x = (scaledPixmap.width() - 120) / 2;
                    int y = (scaledPixmap.height() - 180) / 2;
                    coverLabel->setPixmap(scaledPixmap.copy(qMax(0,x), qMax(0,y), 120, 180));
                    coverLabel->setText("");
                }
            }
            reply->deleteLater();
        });
    }
    
    mainLayout->addWidget(coverLabel);
    
    // 信息区域（右侧）
    auto infoWidget = new QWidget();
    infoWidget->setStyleSheet("QWidget { background: transparent; border: none; }");
    auto infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setSpacing(6);
    infoLayout->setContentsMargins(16, 14, 16, 14);
    
    // 标题
    auto titleLabel = new QLabel(video.getTitle());
    titleLabel->setStyleSheet(
        "QLabel { "
        "color: white; "
        "font-size: 15px; "
        "font-weight: bold; "
        "background: transparent; "
        "}"
    );
    titleLabel->setWordWrap(true);
    titleLabel->setMaximumHeight(44);
    infoLayout->addWidget(titleLabel);
    
    // 标签行：类型 + 年份
    auto tagsLayout = new QHBoxLayout();
    tagsLayout->setSpacing(8);
    
    QString typeText = !video.getTypeName().isEmpty() ? video.getTypeName() : video.getCategory();
    if (!typeText.isEmpty()) {
        auto typeLabel = new QLabel(typeText);
        typeLabel->setStyleSheet(
            "QLabel { "
            "background: rgba(59, 130, 246, 0.25); "
            "color: #60a5fa; "
            "border-radius: 4px; "
            "padding: 3px 10px; "
            "font-size: 12px; "
            "}"
        );
        tagsLayout->addWidget(typeLabel);
    }
    
    if (video.getYear() > 0) {
        auto yearLabel = new QLabel(QString::number(video.getYear()));
        yearLabel->setStyleSheet(
            "QLabel { "
            "background: rgba(168, 85, 247, 0.25); "
            "color: #a78bfa; "
            "border-radius: 4px; "
            "padding: 3px 10px; "
            "font-size: 12px; "
            "}"
        );
        tagsLayout->addWidget(yearLabel);
    }
    
    tagsLayout->addStretch();
    infoLayout->addLayout(tagsLayout);
    
    // 备注信息（如：HD、更新至xx集）
    if (!video.getRemarks().isEmpty()) {
        auto remarksLabel = new QLabel(video.getRemarks());
        remarksLabel->setStyleSheet(
            "QLabel { color: #a5bad1; font-size: 13px; background: transparent; }"
        );
        infoLayout->addWidget(remarksLabel);
    }
    
    infoLayout->addStretch();
    
    // 来源标签（底部）
    if (!video.getSourceName().isEmpty()) {
        auto sourceLabel = new QLabel(video.getSourceName());
        sourceLabel->setStyleSheet(
            "QLabel { "
            "background: rgba(0, 204, 255, 0.15); "
            "color: #60ccff; "
            "font-size: 11px; "
            "border-radius: 10px; "
            "padding: 3px 10px; "
            "}"
        );
        infoLayout->addWidget(sourceLabel);
    }
    
    mainLayout->addWidget(infoWidget);
    
    // 让所有子控件对鼠标事件透明
    for (auto* child : card->findChildren<QWidget*>()) {
        child->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
    
    return card;
}

void SearchResultsPage::showLoading()
{
    // 清除旧结果
    QLayoutItem* item;
    while ((item = ui->resultsGrid->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }
    m_currentVideos.clear();
    ui->resultsScrollArea->verticalScrollBar()->setValue(0);
    
    // 显示加载状态
    ui->searchButton->setEnabled(false);
    ui->searchButton->setText("搜索中...");
    ui->resultsCount->setText("正在搜索...");
}

void SearchResultsPage::showError(const QString& error)
{
    ui->searchButton->setEnabled(true);
    ui->searchButton->setText("搜索");
    ui->resultsCount->setText(error);
}

void SearchResultsPage::finishSearch()
{
    if (!ui->searchButton->isEnabled()) showError(tr("未找到相关视频"));
}

void SearchResultsPage::onHomeButtonClicked()
{
    // 取消搜索后返回
    m_videoManager->cancelSearch();
    ui->searchButton->setEnabled(true);
    ui->searchButton->setText("搜索");
    emit backButtonClicked();
}

void SearchResultsPage::onSearchButtonClicked()
{
    QString query = ui->searchInput->text().trimmed();
    if (!query.isEmpty()) {
        setSearchQuery(query);
        
        // 通知MainWindow取消其搜索
        emit searchInitiatedLocally();
        
        showLoading();
        m_videoManager->searchVideos(query);
    }
}

void SearchResultsPage::onClearSearchButtonClicked()
{
    ui->searchInput->clear();
    
    // 取消正在进行的搜索
    m_videoManager->cancelSearch();
    ui->searchButton->setEnabled(true);
    ui->searchButton->setText("搜索");
    if (m_currentVideos.isEmpty()) {
        ui->resultsCount->setText("搜索已取消");
    }
}

void SearchResultsPage::onSettingsButtonClicked()
{
    emit settingsRequested();
}

void SearchResultsPage::onHistoryButtonClicked()
{
    emit historyRequested();
}

void SearchResultsPage::onClearHistoryButtonClicked()
{
    // 清除搜索历史逻辑
    ui->recentTag1->setVisible(false);
    ui->recentTag2->setVisible(false);
}

void SearchResultsPage::onRecentTagClicked()
{
    QPushButton* button = qobject_cast<QPushButton*>(sender());
    if (button) {
        QString query = button->text().remove(" ×");
        ui->searchInput->setText(query);
        onSearchButtonClicked();
    }
}

bool SearchResultsPage::eventFilter(QObject* obj, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            // 获取视频索引
            QVariant indexVariant = obj->property("videoIndex");
            if (indexVariant.isValid()) {
                int index = indexVariant.toInt();
                if (index >= 0 && index < m_currentVideos.size()) {
                    qDebug() << "搜索结果卡片点击:" << m_currentVideos[index].getTitle();
                    emit videoSelected(m_currentVideos[index]);
                }
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}
