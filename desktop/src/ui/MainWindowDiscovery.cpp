#include "MainWindow.h"
#include "ui_MainWindow.h"
#include <QGridLayout>
#include <QProgressBar>
#include <QScrollArea>
#include <QPainter>
#include <QPainterPath>

namespace {
class DiscoveryBanner final : public QPushButton
{
public:
    using QPushButton::QPushButton;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(rect(),16,16);
        painter.setClipPath(shape);
        const auto crop = size().scaled(art.size(), Qt::KeepAspectRatio);
        painter.drawPixmap(rect(),art,QRect(QPoint((art.width()-crop.width())/2,
            (art.height()-crop.height())/3),crop));
        QLinearGradient shade(0,0,width(),0);
        shade.setColorAt(0,QColor(3,16,34,246));
        shade.setColorAt(.6,QColor(6,24,43,94));
        shade.setColorAt(1,QColor(6,24,43,36));
        painter.fillRect(rect(),shade);
        if (hasFocus() || underMouse()) {
            painter.setPen(QPen(QColor("#65c8ff"),4));
            painter.drawPath(shape);
        }
    }
private:
    const QPixmap art{":/discovery.png"};
};
}


void MainWindow::setupDiscovery()
{
    ui->logoArea->hide();
    m_filters = new QScrollArea(ui->doubanHeader);
    m_filters->setFrameShape(QFrame::NoFrame);
    m_filters->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_filters->setWidgetResizable(true);
    m_filters->setWidget(ui->tagContainer);
    m_filters->setStyleSheet(
        "QScrollArea, QScrollArea > QWidget > QWidget { background:transparent; }"
        "QScrollBar:horizontal { height:5px; background:transparent; }"
        "QScrollBar::handle:horizontal { background:#476280; border-radius:2px; min-width:32px; }"
        "QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal { width:0; }");
    ui->homeButton->setParent(ui->centralwidget);
    ui->homeButton->setText(tr("发现"));
    ui->homeButton->show();
    ui->btnHistory->setText(tr("观看历史"));
    ui->btnSettings->setText(tr("偏好设置"));
    ui->doubanTitle->setText(tr("热门推荐"));
    ui->searchInput->setPlaceholderText(tr("搜索影片、剧集或演员"));
    const QString nav =
        "QPushButton { color:#bfd0e5; background:transparent; font-size:14px;"
        " border:1px solid transparent; border-radius:10px; font-weight:600; }"
        "QPushButton#homeButton { color:#73d4ff; background:#173756; }"
        "QPushButton:hover, QPushButton:focus { color:white; background:#214565; border-color:#5588b3; }"
        "QPushButton:pressed { background:#0865ed; }";
    for (auto* b : {ui->homeButton, ui->btnHistory, m_downloadButton, ui->btnSettings}) {
        b->setStyleSheet(nav);
        b->setCursor(Qt::PointingHandCursor);
    }
    ui->searchInput->setStyleSheet(
        "QLineEdit { color:#eff6ff; background:#12273d; border:1px solid #243d57;"
        "padding:0 16px; font-size:15px; border-radius:12px; }"
        "QLineEdit:focus { border-color:#60ccff; }");
    ui->clearSearchButton->setStyleSheet(nav);
    ui->clearSearchButton->setToolTip(tr("清空输入"));
    ui->searchButton->setStyleSheet(
        "QPushButton { background:#0865ed; border-radius:12px; color:white; font-size:15px; font-weight:600; }"
        "QPushButton:hover, QPushButton:focus { background:#257cfa; }"
        "QPushButton:disabled { background:#234b75; color:#aac3de; }");
    m_resume = new DiscoveryBanner(ui->centralwidget);
    m_resume->setObjectName("resumeBanner");
    m_resume->setCursor(Qt::PointingHandCursor);
    m_resume->setStyleSheet(
        "QLabel { background:transparent; color:#c5e3ff; font-size:14px; }");
    auto* grid = new QGridLayout(m_resume);
    grid->setContentsMargins(24,12,24,12);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(6);
    m_resumeTitle = new QLabel(m_resume);
    m_resumeTitle->setTextFormat(Qt::PlainText);
    m_resumeTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_resumeTitle->setStyleSheet("font-size:23px; font-weight:700; color:white;");
    m_resumeMeta = new QLabel(m_resume);
    m_resumeMeta->setTextFormat(Qt::PlainText);
    m_resumeAction = new QLabel(m_resume);
    m_resumeAction->setStyleSheet("background:white; color:#103254; font-weight:bold; border-radius:10px; padding:7px 16px;");
    m_resumeProgress = new QProgressBar(m_resume);
    m_resumeProgress->setTextVisible(false);
    m_resumeProgress->setFixedHeight(4);
    m_resumeProgress->setStyleSheet("QProgressBar{background:#386083;border:none;} QProgressBar::chunk{background:#64d6ff;}");
    grid->addWidget(m_resumeTitle,0,0);
    grid->addWidget(m_resumeMeta,1,0);
    grid->addWidget(m_resumeAction,2,0,Qt::AlignLeft);
    grid->addWidget(m_resumeProgress,3,0);
    for (auto* child : m_resume->findChildren<QWidget*>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(m_resume,&QPushButton::clicked,this,[this] {
        const auto recent = m_historyManager->getRecentHistory(1);
        if (recent.isEmpty()) ui->searchInput->setFocus();
        else onHistoryItemSelected(recent.first().getId());
    });
    connect(m_historyManager,&HistoryManager::historyRemoved,this,&MainWindow::refreshResume);
    connect(m_historyManager,&HistoryManager::historyCleared,this,&MainWindow::refreshResume);
    refreshResume();
}

void MainWindow::refreshResume()
{
    const auto recent = m_historyManager->getRecentHistory(1);
    m_resumeProgress->setVisible(!recent.isEmpty());
    if (recent.isEmpty()) {
        m_resumeTitle->setText(tr("今天想看什么？"));
        m_resumeMeta->setText(tr("搜索片名，或从下方推荐中选择影片"));
        m_resumeAction->setText(tr("搜索影片"));
    } else {
        const auto& item = recent.first();
        m_resumeTitle->setText(item.getTitle());
        m_resumeMeta->setText(tr("第 %1 集   ·   已看 %2 分钟").arg(item.getEpisodeIndex()+1).arg(item.getCurrentPosition()/60000));
        m_resumeAction->setText(tr("▶   继续播放"));
        m_resumeProgress->setValue(qBound(0, qRound(item.getProgressPercentage()), 100));
    }
    m_resume->setAccessibleName(m_resumeAction->text() + " " + m_resumeTitle->text() + " " + m_resumeMeta->text());
}

void MainWindow::layoutDiscovery(int w, int h)
{
    const int rail = w >= 1000 ? 166 : 116;
    int y = 52;
    for (auto* b : {ui->homeButton, ui->btnHistory, m_downloadButton, ui->btnSettings}) {
        b->setGeometry(12,y,rail-24,44);
        y += 54;
    }
    const int x = rail+14, available = qMax(260,w-x-28);
    const int searchWidth = qMin(780,available);
    ui->searchArea->setGeometry(x,46,searchWidth,44);
    ui->searchInput->setGeometry(0,0,searchWidth-144,44);
    ui->clearSearchButton->setGeometry(searchWidth-142,0,42,44);
    ui->searchButton->setGeometry(searchWidth-96,0,96,44);
    const int history = ui->searchHistoryArea->height();
    ui->searchHistoryArea->setGeometry(x,100,available,history);
    y = 106 + history;
    m_resume->setVisible(h>=570);
    if (h>=570) {
        m_resume->setGeometry(x,y,available,h>=800?174:138);
        y += m_resume->height()+14;
    }
    ui->doubanArea->setGeometry(x,y,available,qMax(120,h-y-10));
    ui->doubanHeader->setGeometry(0,0,available,90);
    ui->doubanTitle->setGeometry(0,6,116,32);
    ui->typeSwitch->setGeometry(120,6,160,32);
    ui->refreshButton->setGeometry(available-104,6,104,32);
    m_filters->setGeometry(0,44,available,44);
    ui->videoScrollArea->setGeometry(0,92,available,qMax(50,h-y-102));
    auto* grid = qobject_cast<QGridLayout*>(ui->videoContainer->layout());
    if (!grid || !grid->count() || !grid->itemAt(0)->widget()->property("doubanTitle").isValid()) return;
    const int columns = qBound(1,ui->videoScrollArea->viewport()->width()/175,8);
    int row,col,rows,cols;
    const int last = grid->count()-1;
    grid->getItemPosition(last,&row,&col,&rows,&cols);
    if (row == last/columns && col == last%columns) return;
    QList<QWidget*> cards;
    while (auto* item = grid->takeAt(0)) {
        cards.append(item->widget());
        delete item;
    }
    for (int i=0; i<cards.size(); ++i) grid->addWidget(cards[i], i/columns, i%columns);
}
