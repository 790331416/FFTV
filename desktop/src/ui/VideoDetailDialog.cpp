#include "VideoDetailDialog.h"
#include <QTimer>
#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QMessageBox>
#include <QRegularExpression>
#include <QGridLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabBar>
#include <QVBoxLayout>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include "../core/ApiClient.h"

namespace {
constexpr int pageSize = 20;
}

VideoDetailDialog::VideoDetailDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::VideoDetailDialog)
    , m_videoManager(new VideoManager(this))
    , m_historyManager(nullptr)
    , m_apiClient(new ApiClient(this))
    , m_spinnerTimer(nullptr)
    , m_spinnerFrame(0)
{
    ui->setupUi(this);
    m_episodePanel = new QWidget(ui->cardWidget);
    auto* episodeLayout = new QVBoxLayout(m_episodePanel);
    episodeLayout->setContentsMargins(24, 4, 24, 8);
    m_episodeTabs = new QTabBar(m_episodePanel);
    m_episodeTabs->setAccessibleName(tr("剧集范围"));
    m_episodeTabs->setExpanding(false);
    m_episodeTabs->setElideMode(Qt::ElideNone);
    m_episodeTabs->setUsesScrollButtons(true);
    m_episodeTabs->setAutoHide(true);
    m_episodeTabs->setStyleSheet("QTabBar::tab { color: #e6efff; background: #18344f; font-size:14px; font-weight:600; padding: 6px 11px; }"
                                 "QTabBar::tab:selected { background: #0757c9; color: white; }");
    episodeLayout->addWidget(m_episodeTabs);
    m_episodeGrid = new QGridLayout;
    m_episodeGrid->setSpacing(6);
    episodeLayout->addLayout(m_episodeGrid);
    ui->cardLayout->insertWidget(ui->cardLayout->indexOf(ui->controlBar), m_episodePanel);
    connect(m_episodeTabs, &QTabBar::currentChanged, this, &VideoDetailDialog::showEpisodePage);
    setupConnections();
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    
    // 加载spinner动画定时器
    m_spinnerTimer = new QTimer(this);
    connect(m_spinnerTimer, &QTimer::timeout, this, [this]() {
        static const QString frames[] = {"◐", "◓", "◑", "◒"};
        m_spinnerFrame = (m_spinnerFrame + 1) % 4;
        ui->loadingSpinner->setText(frames[m_spinnerFrame]);
    });
    
    // 初始状态：显示加载，隐藏内容
    showLoading();
    
    // 连接API客户端信号
    connect(m_apiClient, &ApiClient::detailCompleted, 
            this, &VideoDetailDialog::onDetailCompleted);
    connect(m_apiClient, &ApiClient::detailFailed, 
            this, &VideoDetailDialog::onDetailFailed);
}

VideoDetailDialog::~VideoDetailDialog()
{
    if (m_spinnerTimer->isActive()) m_spinnerTimer->stop();
    delete ui;
}

void VideoDetailDialog::showLoading()
{
    m_episodePanel->hide();
    ui->loadingWidget->setVisible(true);
    ui->scrollArea->setVisible(false);
    ui->controlBar->setVisible(false);
    m_spinnerTimer->start(150);
}

void VideoDetailDialog::showContent()
{
    m_spinnerTimer->stop();
    ui->loadingWidget->setVisible(false);
    ui->scrollArea->setVisible(true);
    ui->controlBar->setVisible(true);
    
    // 内容区域淡入动画
    auto* effect = new QGraphicsOpacityEffect(ui->scrollArea);
    ui->scrollArea->setGraphicsEffect(effect);
    auto* anim = new QPropertyAnimation(effect, "opacity", this);
    anim->setDuration(300);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
    
    auto* effect2 = new QGraphicsOpacityEffect(ui->controlBar);
    ui->controlBar->setGraphicsEffect(effect2);
    auto* anim2 = new QPropertyAnimation(effect2, "opacity", this);
    anim2->setDuration(300);
    anim2->setStartValue(0.0);
    anim2->setEndValue(1.0);
    anim2->start(QAbstractAnimation::DeleteWhenStopped);
}

void VideoDetailDialog::setVideoInfo(const models::VideoItem& video)
{
    m_currentVideo = video;
    
    // 标题栏显示视频名
    ui->titleLabel->setText(video.getTitle());
    
    // 先显示已有的基础信息
    ui->typeValue->setText(video.getCategory().isEmpty() ? "--" : video.getCategory());
    int year = video.getYear();
    ui->yearValue->setText(year > 0 ? QString::number(year) : "--");
    ui->regionValue->setText("--");
    ui->directorValue->setText("--");
    ui->castValue->setText("--");
    ui->noteValue->setText("--");
    ui->synopsisText->setText("--");
    ui->episodeCount->setText("--");
    
    // 显示加载状态
    showLoading();
    
    // 清空剧集按钮
    clearEpisodeButtons();
    
    // 调用API获取详细信息
    qDebug() << "请求视频详情: ID=" << video.getId() << ", 来源=" << video.getSourceName();
    m_apiClient->getVideoDetail(video.getId(), video.getSourceName());
}

void VideoDetailDialog::setupConnections()
{
    connect(ui->closeButton, &QPushButton::clicked, 
            this, &VideoDetailDialog::onCloseButtonClicked);
    connect(ui->sortButton, &QPushButton::clicked, 
            this, &VideoDetailDialog::onSortButtonClicked);
    connect(ui->episodeButton, &QPushButton::clicked, 
            this, &VideoDetailDialog::onEpisodeButtonClicked);
    connect(ui->copyLinkButton, &QPushButton::clicked, 
            this, &VideoDetailDialog::onCopyLinkButtonClicked);
}

void VideoDetailDialog::onCloseButtonClicked()
{
    this->reject();
}

void VideoDetailDialog::onSortButtonClicked()
{
    m_reversed = !m_reversed;
    ui->sortButton->setText(m_reversed ? tr("↑ 正序排列") : tr("↓ 倒序排列"));
    createEpisodeButtons(m_episodeCount);
}

void VideoDetailDialog::onEpisodeButtonClicked()
{
    // 确保playUrl已设置（单集视频可能没有设置）
    if (m_currentVideo.getPlayUrl().isEmpty() && !m_currentVideo.getEpisodeUrls().isEmpty()) {
        m_currentVideo.setPlayUrl(m_currentVideo.getEpisodeUrls().first());
        qDebug() << "单集播放，设置playUrl:" << m_currentVideo.getPlayUrl();
    }
    
    // 播放当前集数
    emit playRequested(m_currentVideo);
    this->accept();
}

void VideoDetailDialog::onCopyLinkButtonClicked()
{
    const auto urls = m_currentVideo.getEpisodeUrls();
    const QString link = m_currentVideo.getPlayUrl().isEmpty() ? urls.value(0) : m_currentVideo.getPlayUrl();
    if (link.isEmpty()) return;
    emit copyLinkRequested(link);
    
    // 显示复制成功提示
    ui->copyLinkButton->setText("已复制");
    QTimer::singleShot(2000, this, [this]() {
        ui->copyLinkButton->setText("复制链接");
    });
}

void VideoDetailDialog::onDetailCompleted(const models::VideoItem& videoDetail)
{
    qDebug() << "视频详情获取成功:" << videoDetail.getTitle();
    
    // 更新当前视频信息
    m_currentVideo = videoDetail;
    
    // 更新UI显示
    updateDetailUI(videoDetail);
    
    // 平滑切换到内容
    showContent();
}

void VideoDetailDialog::onDetailFailed(const QString& error)
{
    qDebug() << "视频详情获取失败:" << error;
    
    ui->regionValue->setText("--");
    ui->directorValue->setText("--");
    ui->castValue->setText("--");
    ui->noteValue->setText("--");
    ui->synopsisText->setText(QString("获取详情失败: %1").arg(error));
    ui->episodeCount->setText("--");
    
    createEpisodeButtons(m_currentVideo.getEpisodeUrls().size());
    showContent();
}

void VideoDetailDialog::updateDetailUI(const models::VideoItem& videoDetail)
{
    // 更新基本信息
    if (!videoDetail.getRegion().isEmpty()) {
        ui->regionValue->setText(videoDetail.getRegion());
    }
    if (!videoDetail.getDirector().isEmpty()) {
        ui->directorValue->setText(videoDetail.getDirector());
    }
    if (!videoDetail.getCast().isEmpty()) {
        ui->castValue->setText(videoDetail.getCast());
    }
    if (!videoDetail.getRemarks().isEmpty()) {
        ui->noteValue->setText(videoDetail.getRemarks());
    }
    
    // 更新简介
    if (!videoDetail.getDescription().isEmpty()) {
        // 移除HTML标签和HTML实体
        QString cleanDesc = videoDetail.getDescription();
        cleanDesc.remove(QRegularExpression("<[^>]*>"));
        cleanDesc.replace("&nbsp;", " ");
        cleanDesc.replace("&amp;", "&");
        cleanDesc.replace("&lt;", "<");
        cleanDesc.replace("&gt;", ">");
        cleanDesc.replace("&quot;", "\"");
        // 去除多余空格（连续多个空格变一个）
        cleanDesc.replace(QRegularExpression("\\s{2,}"), " ");
        ui->synopsisText->setText(cleanDesc.trimmed());
    }
    
    // 更新剧集信息
    const QStringList& episodeUrls = videoDetail.getEpisodeUrls();
    if (!episodeUrls.isEmpty()) {
        ui->episodeCount->setText(QString("共 %1 集").arg(episodeUrls.size()));
        createEpisodeButtons(episodeUrls.size());
    } else {
        ui->episodeCount->setText("无剧集信息");
        createEpisodeButtons(0);
    }
}

void VideoDetailDialog::clearEpisodeButtons()
{
    if (!m_episodeGrid) return;
    while (auto* item = m_episodeGrid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

void VideoDetailDialog::createEpisodeButtons(int count)
{
    m_episodeCount = count;
    ui->episodeButton->setVisible(count == 1);
    ui->episodeButton->setText(tr("播放"));
    ui->sortButton->setEnabled(count > 1);
    ui->copyLinkButton->setEnabled(count > 0);

    const QSignalBlocker blocked(m_episodeTabs);
    while (m_episodeTabs->count()) m_episodeTabs->removeTab(0);
    if (count > 1) {
        for (int start = 0; start < count; start += pageSize) {
            const int end = qMin(start + pageSize, count);
            const int first = m_reversed ? count - start : start + 1;
            const int last = m_reversed ? count - end + 1 : end;
            m_episodeTabs->addTab(tr("%1–%2").arg(first).arg(last));
        }
    }
    m_episodePanel->setVisible(count > 1);
    showEpisodePage(0);
}

void VideoDetailDialog::showEpisodePage(int page)
{
    clearEpisodeButtons();
    if (page < 0 || m_episodeCount < 2) return;
    const int start = page * pageSize;
    const int end = qMin(start + pageSize, m_episodeCount);
    for (int pos = start; pos < end; ++pos) {
        const int index = m_reversed ? m_episodeCount - 1 - pos : pos;
        auto* button = new QPushButton(QString::number(index + 1), m_episodePanel);
        button->setAccessibleName(tr("第 %1 集").arg(index + 1));
        button->setFixedHeight(32);
        button->setStyleSheet("QPushButton { background:#18344f; color:#e6efff; font-size:14px; font-weight:600; border:none; border-radius:7px; }"
                              "QPushButton:hover, QPushButton:focus { background:#0757c9; color:white; }");
        button->setCursor(Qt::PointingHandCursor);
        connect(button, &QPushButton::clicked, this, [this, index] { onEpisodeButtonClickedWithIndex(index); });
        const int offset = pos - start;
        m_episodeGrid->addWidget(button, offset / 10, offset % 10);
    }
}

void VideoDetailDialog::onEpisodeButtonClickedWithIndex(int index)
{
    qDebug() << "点击剧集:" << (index + 1);
    
    // 检查是否有对应的剧集URL
    const QStringList& episodeUrls = m_currentVideo.getEpisodeUrls();
    if (index < episodeUrls.size() && !episodeUrls[index].isEmpty()) {
        // 更新当前视频的播放URL
        m_currentVideo.setPlayUrl(episodeUrls[index]);
        qDebug() << "设置播放URL:" << episodeUrls[index];
    }
    
    // 播放当前集数
    emit playRequested(m_currentVideo);
    this->accept();
}
