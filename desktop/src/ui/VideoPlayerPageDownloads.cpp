#include "VideoPlayerPage.h"
#include "../core/DownloadQueue.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QSettings>
#include <QVBoxLayout>

void VideoPlayerPage::showDownloadSelection()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("缓存选集"));
    dialog.resize(450, 510);
    dialog.setStyleSheet(
        "QDialog, QListWidget { background: #0d1e31; color: #edf3ff; }"
        "QLabel, QCheckBox { color: #dce6f5; background: transparent; }"
        "QCheckBox { min-height: 32px; spacing: 9px; }"
        "QCheckBox::indicator { width: 18px; height: 18px; background: #414c5d; border: 1px solid #9baac0; border-radius: 5px; }"
        "QCheckBox::indicator:checked { background: #00a5ec; border-color: #56d6ff; }"
        "QScrollBar:vertical { background: #202733; width: 12px; }"
        "QScrollBar::handle:vertical { background: #728199; min-height: 24px; border-radius: 5px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"
        "QListWidget { border: 1px solid #334258; padding: 4px; }"
        "QListWidget::item { height: 31px; padding: 0 7px; }"
        "QListWidget::item:selected { color: white; background: #086b99; }"
        "QPushButton { background: #273348; color: white; border-radius: 5px; padding: 8px 12px; }"
        "QPushButton:default, QPushButton:hover { background: #04789f; }"
        "QCheckBox:checked { color: #45c6ff; }");
    auto* layout = new QVBoxLayout(&dialog);
    const auto video = m_currentVideo;
    const auto line = m_currentSourceIndex;
    const auto current = m_currentEpisodeIndex;
    const auto duration = m_totalSeconds;
    const auto urls = video.getEpisodeUrls();
    auto* title = new QLabel(tr("%1 · %2").arg(video.getTitle(), video.getSourceName()));
    title->setTextFormat(Qt::PlainText);
    layout->addWidget(title);
    auto* automatic = new QCheckBox;
    const auto updateAutoText = [automatic](bool enabled) {
        automatic->setText(enabled ? tr("自动缓存已开 · 后续 100 集，播放过半补一集")
                                   : tr("自动缓存已关 · 开启后缓存后续 100 集"));
    };
    connect(automatic, &QCheckBox::toggled, &dialog, updateAutoText);
    updateAutoText(m_autoCache);
    automatic->setChecked(m_autoCache);
    automatic->setEnabled(!video.getId().isEmpty() && urls.size() > 1);
    layout->addWidget(automatic);
    layout->addWidget(new QLabel(tr("按住 Ctrl 多选，按住 Shift 连选")));
    auto* list = new QListWidget;
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setAccessibleName(tr("选择要缓存的剧集，可多选"));
    layout->addWidget(list);
    auto* controls = new QDialogButtonBox;
    auto* add = controls->addButton(tr("加入队列"), QDialogButtonBox::AcceptRole);
    auto* manage = controls->addButton(tr("下载管理"), QDialogButtonBox::ActionRole);
    auto* close = controls->addButton(tr("取消"), QDialogButtonBox::RejectRole);
    add->setDefault(true);
    for (int i = 0; i < urls.size(); ++i) {
        const bool cached = hasOfflineEpisode(video.getSourceName(), video.getId(), i);
        QString text = tr("第 %1 集").arg(i + 1);
        if (i == current) text += tr("  ·  当前集");
        if (cached) text += tr("  ·  已缓存");
        auto* item = new QListWidgetItem(text, list);
        if (cached || urls.at(i).isEmpty()) item->setFlags(Qt::NoItemFlags);
        else if (i == current) item->setSelected(true);
    }
    if (auto* item = list->item(current)) list->scrollToItem(item, QAbstractItemView::PositionAtCenter);
    const auto updateCount = [list, add, automatic, this] {
        const int count = list->selectedItems().size();
        add->setText(count ? tr("加入队列（%1）").arg(count) : tr("保存设置"));
        add->setEnabled(count || automatic->isChecked() != m_autoCache);
    };
    connect(list, &QListWidget::itemSelectionChanged, &dialog, updateCount);
    connect(automatic, &QCheckBox::toggled, &dialog, updateCount);
    updateCount();
    layout->addWidget(controls);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(manage, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(2); });
    connect(controls, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    const int result = dialog.exec();
    if (result == 2) { emit downloadsRequested(); return; }
    if (result != QDialog::Accepted) return;
    QList<int> selected;
    for (int i = 0; i < list->count(); ++i) if (list->item(i)->isSelected()) selected.append(i);
    if (!selected.isEmpty()) m_downloads->enqueue(video, line, selected, false, current, duration);
    if (automatic->isChecked() != m_autoCache) {
        m_autoCache = automatic->isChecked();
        QSettings().setValue(showSettingsGroup() + "autoCache", m_autoCache);
        m_lastAutoAnchor = -1;
        if (m_autoCache) updateAutomaticDownloads();
        else m_downloads->updateWindow(video, line, current, false);
    }
    if (!selected.isEmpty()) emit downloadsRequested();
}
