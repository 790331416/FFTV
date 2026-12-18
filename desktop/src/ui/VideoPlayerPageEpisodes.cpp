#include "VideoPlayerPage.h"

#include <QGridLayout>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTabBar>
#include <QVBoxLayout>

namespace {
constexpr int episodesPerPage = 20;
constexpr int episodeColumns = 5;

constexpr int episodeIndexAt(int position, int count, bool reversed)
{
    return reversed ? count - 1 - position : position;
}

static_assert(episodeIndexAt(20, 21, false) == 20 && episodeIndexAt(20, 21, true) == 0);
}

void VideoPlayerPage::setupEpisodeGrid(QVBoxLayout* sidebarLayout)
{
    m_episodeTabs = new QTabBar(m_sidebar);
    m_episodeTabs->setAccessibleName(tr("剧集范围"));
    m_episodeTabs->setExpanding(false);
    m_episodeTabs->setElideMode(Qt::ElideNone);
    m_episodeTabs->setUsesScrollButtons(true);
    m_episodeTabs->setAutoHide(true);
    m_episodeTabs->setDrawBase(false);
    m_episodeTabs->setStyleSheet(
        "QTabBar::tab { background: #182f49; color: #e6efff; font-size: 14px; font-weight: 600; padding: 7px 10px; border-radius: 7px; }"
        "QTabBar::tab:selected { background: #0757c9; color: white; }"
    );
    sidebarLayout->addWidget(m_episodeTabs);

    auto* scrollArea = new QScrollArea(m_sidebar);
    scrollArea->setWidgetResizable(true);
    scrollArea->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical { background: #0d1e31; width: 6px; }"
        "QScrollBar::handle:vertical { background: #38526c; border-radius: 3px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    );
    m_episodeGridContainer = new QWidget;
    m_episodeGridContainer->setStyleSheet("background: transparent;");
    scrollArea->setWidget(m_episodeGridContainer);
    sidebarLayout->addWidget(scrollArea, 1);
    connect(m_episodeTabs, &QTabBar::currentChanged, this, [this](int page) {
        populateEpisodeGrid(page);
    });
}

void VideoPlayerPage::populateEpisodeGrid(int page)
{
    const auto urls = m_currentVideo.getEpisodeUrls();
    const int count = urls.size();
    if (page < 0) {
        const QSignalBlocker blockTabs(m_episodeTabs);
        const int pageCount = (count + episodesPerPage - 1) / episodesPerPage;
        while (m_episodeTabs->count() > pageCount) {
            m_episodeTabs->removeTab(m_episodeTabs->count() - 1);
        }
        for (int tab = 0; tab < pageCount; ++tab) {
            const int start = tab * episodesPerPage;
            const int end = qMin(start + episodesPerPage, count) - 1;
            const QString label = QString("%1–%2")
                .arg(episodeIndexAt(start, count, m_episodesReversed) + 1)
                .arg(episodeIndexAt(end, count, m_episodesReversed) + 1);
            if (tab == m_episodeTabs->count()) m_episodeTabs->addTab(label);
            else m_episodeTabs->setTabText(tab, label);
        }
        page = count == 0 ? 0
                          : episodeIndexAt(m_currentEpisodeIndex, count, m_episodesReversed) / episodesPerPage;
        m_episodeTabs->setCurrentIndex(page);
    }

    if (auto* oldLayout = m_episodeGridContainer->layout()) {
        while (auto* item = oldLayout->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        delete oldLayout;
    }

    auto* grid = new QGridLayout(m_episodeGridContainer);
    grid->setSpacing(4);
    grid->setContentsMargins(2, 2, 2, 2);
    grid->setAlignment(Qt::AlignTop);
    const int start = page * episodesPerPage;
    const int end = qMin(start + episodesPerPage, count);
    for (int pos = start; pos < end; ++pos) {
        const int index = episodeIndexAt(pos, count, m_episodesReversed);
        auto* button = new QPushButton(QString::number(index + 1), m_episodeGridContainer);
        button->setAccessibleName(tr("第 %1 集").arg(index + 1));
        const bool cached = hasOfflineEpisode(m_currentVideo.getSourceName(), m_currentVideo.getId(), index);
        button->setEnabled(!urls.at(index).isEmpty() || cached);
        if (cached) button->setToolTip(tr("已缓存，可离线播放"));
        auto numberFont = button->font();
        numberFont.setPixelSize(14);
        numberFont.setWeight(QFont::DemiBold);
        button->setFont(numberFont);
        button->setMinimumSize(46, 32);
        button->setMaximumHeight(32);
        button->setCursor(Qt::PointingHandCursor);
        const bool current = index == m_currentEpisodeIndex;
        button->setStyleSheet(current
            ? "QPushButton { background: #0757c9; color: white; border: none; border-radius: 7px; font-weight: bold; }"
              "QPushButton:hover { background: #1160ce; }"
            : "QPushButton { background: #182f49; color: #e6efff; border: 1px solid #284464; border-radius: 7px; }"
              "QPushButton:hover { background: #284464; color: white; border-color: #60ccff; }");
        if (cached && !current)
            button->setStyleSheet("QPushButton { background: #154738; color: #99f4cb; border-radius: 7px; }");
        connect(button, &QPushButton::clicked, this, [this, index] { playEpisode(index); });
        const int offset = pos - start;
        grid->addWidget(button, offset / episodeColumns, offset % episodeColumns);
    }
}

void VideoPlayerPage::updateEpisodeUI()
{
    const int count = m_currentVideo.getEpisodeUrls().size();
    ui->resourceLabel->setText(tr("%1 · 线路 %2").arg(m_currentVideo.getSourceName())
                              .arg(m_currentSourceIndex + 1));
    ui->episodeInfo->setText(count > 0 ? tr("第 %1/%2 集").arg(m_currentEpisodeIndex + 1).arg(count)
                                       : tr("暂无剧集"));
    ui->pageTitle->setText(count > 1 ? tr("%1 - 第 %2 集").arg(m_currentVideo.getTitle())
                                        .arg(m_currentEpisodeIndex + 1)
                                    : m_currentVideo.getTitle());
    ui->prevEpisodeButton->setEnabled(episodeAvailable(m_currentEpisodeIndex - 1));
    ui->nextEpisodeButton->setEnabled(episodeAvailable(m_currentEpisodeIndex + 1));
    m_overlayPrevious->setEnabled(ui->prevEpisodeButton->isEnabled());
    m_overlayNext->setEnabled(ui->nextEpisodeButton->isEnabled());
    layoutVideoTitle();
    ui->reverseOrderButton->setEnabled(count > 1);
    ui->reverseOrderButton->setText(m_episodesReversed ? tr("↑ 正序排列") : tr("↓ 倒序排列"));
    populateEpisodeGrid();
}

void VideoPlayerPage::onReverseOrderClicked()
{
    m_episodesReversed = !m_episodesReversed;
    updateEpisodeUI();
}

void VideoPlayerPage::switchToSource(int sourceIndex)
{
    const QStringList sources = m_currentVideo.getRawPlayUrl().split("$$$");
    if (sourceIndex < 0 || sourceIndex >= sources.size()) return;

    const auto urls = episodeUrlsForLine(sources.at(sourceIndex));
    if (m_currentEpisodeIndex >= urls.size()) {
        ui->playStatus->setText(tr("所选线路没有第 %1 集").arg(m_currentEpisodeIndex + 1));
        return;
    }

    if (m_currentSeconds > 0) m_resumePositionSec = m_currentSeconds;
    m_currentSourceIndex = sourceIndex;
    m_currentVideo.setEpisodeUrls(urls);
    playEpisode(m_currentEpisodeIndex, false);
}
