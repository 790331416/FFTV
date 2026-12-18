#include "HistorySidebar.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QDebug>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPixmap>
#include <QMouseEvent>

HistorySidebar::HistorySidebar(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::HistorySidebar)
    , m_historyManager(nullptr)
{
    ui->setupUi(this);
    
    // 隐藏硬编码的历史项
    ui->historyItem1->hide();
    ui->historyItem2->hide();
    
    setupConnections();
    loadHistoryItems();
}

HistorySidebar::~HistorySidebar()
{
    delete ui;
}

void HistorySidebar::setupConnections()
{
    connect(ui->closeButton, &QPushButton::clicked, 
            this, &HistorySidebar::onCloseButtonClicked);
    connect(ui->clearButton, &QPushButton::clicked, 
            this, &HistorySidebar::onClearHistoryClicked);
}

void HistorySidebar::setHistoryManager(HistoryManager* manager)
{
    m_historyManager = manager;
    loadHistoryItems();
}

void HistorySidebar::loadHistoryItems()
{
    if (!m_historyManager) return;
    QList<HistoryItem> historyItems = m_historyManager->getAllHistory();
    
    // 获取historyGroup的布局
    QVBoxLayout* groupLayout = qobject_cast<QVBoxLayout*>(ui->historyGroup->layout());
    if (!groupLayout) return;
    
    // 清除动态添加的历史项（保留硬编码的隐藏项）
    for (QWidget* w : m_dynamicHistoryWidgets) {
        groupLayout->removeWidget(w);
        w->deleteLater();
    }
    m_dynamicHistoryWidgets.clear();
    
    if (historyItems.isEmpty()) {
        // 显示空状态
        auto emptyLabel = new QLabel("暂无观看记录");
        emptyLabel->setStyleSheet(
            "QLabel { color: #8599b2; font-size: 16px; background: transparent; border: none; }"
        );
        emptyLabel->setAlignment(Qt::AlignCenter);
        emptyLabel->setMinimumHeight(80);
        groupLayout->insertWidget(0, emptyLabel);
        m_dynamicHistoryWidgets.append(emptyLabel);
        return;
    }
    
    // 动态创建历史卡片
    int insertIdx = 0;
    for (const HistoryItem& item : historyItems) {
        QWidget* card = createHistoryCard(item);
        groupLayout->insertWidget(insertIdx++, card);
        m_dynamicHistoryWidgets.append(card);
    }
    
    // 添加弹簧把卡片推到顶部
    auto spacer = new QWidget();
    spacer->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    groupLayout->insertWidget(insertIdx, spacer);
    m_dynamicHistoryWidgets.append(spacer);
}

QWidget* HistorySidebar::createHistoryCard(const HistoryItem& item)
{
    auto card = new QWidget();
    card->setMinimumHeight(100);
    card->setMaximumHeight(110);
    card->setStyleSheet(
        "QWidget#historyCard { background: #0f3460; border: 2px solid #16213e; border-radius: 10px; }"
    );
    card->setObjectName("historyCard");
    card->setCursor(Qt::PointingHandCursor);
    
    auto mainLayout = new QHBoxLayout(card);
    mainLayout->setSpacing(12);
    mainLayout->setContentsMargins(10, 8, 12, 8);
    
    // 左侧：封面图
    auto imageLabel = new QLabel();
    imageLabel->setFixedSize(60, 80);
    imageLabel->setStyleSheet(
        "QLabel { background: #1a2744; border-radius: 6px; border: none; }"
    );
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setScaledContents(true);
    
    // 默认显示电影图标
    imageLabel->setText("🎬");
    imageLabel->setStyleSheet(
        "QLabel { background: #1a2744; border-radius: 6px; border: none; color: #8599b2; font-size: 24px; }"
    );
    
    // 异步加载封面图
    QString imageUrl = item.getImageUrl();
    if (!imageUrl.isEmpty()) {
        auto netManager = new QNetworkAccessManager(card);
        QUrl url(imageUrl);
        QNetworkRequest req;
        req.setUrl(url);
        auto reply = netManager->get(req, QByteArray());
        connect(reply, &QNetworkReply::finished, imageLabel, [=]() {
            if (reply->error() == QNetworkReply::NoError) {
                QPixmap pix;
                pix.loadFromData(reply->readAll());
                if (!pix.isNull()) {
                    imageLabel->setPixmap(pix.scaled(60, 80, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                    imageLabel->setStyleSheet(
                        "QLabel { border-radius: 6px; border: none; }"
                    );
                }
            }
            reply->deleteLater();
        });
    }
    mainLayout->addWidget(imageLabel);
    
    // 右侧：文字信息
    auto infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(4);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    
    // 标题
    auto titleLabel = new QLabel(item.getTitle());
    titleLabel->setStyleSheet(
        "QLabel { color: white; font-size: 14px; font-weight: bold; background: transparent; border: none; }"
    );
    titleLabel->setWordWrap(false);
    titleLabel->setMaximumWidth(220);
    infoLayout->addWidget(titleLabel);
    
    // 集数 · 来源
    QString episodeText = QString("%1 · %2")
        .arg(item.getEpisode())
        .arg(item.getSource());
    if (item.getTotalEpisodes() > 1) {
        episodeText += QString(" · 共%1集").arg(item.getTotalEpisodes());
    }
    auto episodeLabel = new QLabel(episodeText);
    episodeLabel->setStyleSheet(
        "QLabel { color: #8599b2; font-size: 12px; background: transparent; border: none; }"
    );
    infoLayout->addWidget(episodeLabel);
    
    // 进度条
    auto progressBar = new QProgressBar();
    progressBar->setFixedHeight(4);
    progressBar->setTextVisible(false);
    double progress = item.getProgressPercentage();
    progressBar->setValue(progress > 0 ? static_cast<int>(progress) : (item.isCompleted() ? 100 : 5));
    progressBar->setStyleSheet(
        "QProgressBar { border: none; background: #16213e; border-radius: 2px; }"
        "QProgressBar::chunk { background: #e94560; border-radius: 2px; }"
    );
    infoLayout->addWidget(progressBar);
    
    // 时间信息：播放到 XX:XX / XX:XX · N分钟前
    QString timeText;
    if (item.getDuration() > 0) {
        timeText = QString("播放到 %1 · %2").arg(item.getFormattedTime()).arg(item.getTimeAgo());
    } else {
        timeText = item.getTimeAgo();
    }
    auto timeLabel = new QLabel(timeText);
    timeLabel->setStyleSheet(
        "QLabel { color: #e94560; font-size: 11px; background: transparent; border: none; }"
    );
    infoLayout->addWidget(timeLabel);
    
    mainLayout->addLayout(infoLayout);
    mainLayout->setStretch(1, 1);
    
    // 点击事件 - 安装事件过滤器
    card->setProperty("historyId", item.getId());
    card->installEventFilter(this);
    
    return card;
}

void HistorySidebar::updateHistoryList()
{
    qDebug() << "[HistorySidebar] updateHistoryList 开始";
    if (!m_historyManager) {
        qDebug() << "[HistorySidebar] WARNING: m_historyManager is null";
        return;
    }
    // 从文件重新加载历史数据
    m_historyManager->loadHistory();
    loadHistoryItems();
    qDebug() << "[HistorySidebar] updateHistoryList 完成, 显示" << m_dynamicHistoryWidgets.size() << "个卡片";
}

void HistorySidebar::clearHistory()
{
    if (!m_historyManager) return;
    m_historyManager->clearHistory();
    loadHistoryItems();
}

void HistorySidebar::onClearHistoryClicked()
{
    emit clearHistoryRequested();
}

bool HistorySidebar::eventFilter(QObject* obj, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        QWidget* widget = qobject_cast<QWidget*>(obj);
        if (widget && m_dynamicHistoryWidgets.contains(widget)) {
            const QString historyId = widget->property("historyId").toString();
            if (!historyId.isEmpty()) emit historyItemSelected(historyId);
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void HistorySidebar::onCloseButtonClicked()
{
    this->hide();
}
