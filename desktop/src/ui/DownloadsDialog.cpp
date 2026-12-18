#include "DownloadsDialog.h"
#include <QHeaderView>
#include <QCheckBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

DownloadsDialog::DownloadsDialog(DownloadQueue* queue, QWidget* parent)
    : QDialog(parent), m_queue(queue)
{
    setWindowTitle(tr("下载管理"));
    resize(860, 550);
    setStyleSheet(
        "QDialog, QTreeWidget { background: #0d1e31; color: #eff5ff; }"
        "QLabel { color: #a4dfff; padding: 6px; }"
        "QCheckBox { color: #dce6f5; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; background: #414c5d; border: 1px solid #9baac0; border-radius: 4px; }"
        "QCheckBox::indicator:checked { background: #00a5ec; }"
        "QTreeWidget { border: 1px solid #344157; border-radius: 10px; }"
        "QTreeWidget::item { padding: 8px 3px; }"
        "QTreeWidget::item:selected { background: #1b497b; color: white; }"
        "QHeaderView::section { background: #132840; color: #becde0; border: none; padding: 8px; }"
        "QPushButton { padding: 8px 14px; border-radius: 10px; color: white; background: #2b3b54; }"
        "QPushButton:hover, QPushButton:default { background: #0865ed; }"
        "QPushButton#remove { color: #ffabab; } QPushButton:disabled { color: #8997ac; background: #202631; }");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20,18,20,18);
    layout->setSpacing(14);
    m_progress = new QLabel;
    m_progress->setTextFormat(Qt::PlainText);
    auto* header = new QHBoxLayout;
    auto* wifi = new QCheckBox;
    wifi->setChecked(queue->wifiOnly());
    const auto showNetwork = [wifi](bool on) {
        wifi->setText(on ? tr("仅 Wi-Fi · 开") : tr("仅 Wi-Fi · 关"));
    };
    showNetwork(wifi->isChecked());
    connect(wifi, &QCheckBox::toggled, this, showNetwork);
    connect(wifi, &QCheckBox::toggled, m_queue, &DownloadQueue::setWifiOnly);
    header->addWidget(m_progress, 1);
    header->addWidget(wifi);
    layout->addLayout(header);
    m_list = new QTreeWidget;
    m_list->setHeaderLabels({tr("影片与剧集"), tr("来源"), tr("状态")});
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->setColumnWidth(1, 120);
    m_list->header()->setStretchLastSection(false);
    m_list->setColumnWidth(2, 200);
    m_list->setRootIsDecorated(false);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    layout->addWidget(m_list);
    auto* actions = new QHBoxLayout;
    m_play = new QPushButton(tr("播放"));
    m_play->setDefault(true);
    m_pause = new QPushButton;
    m_pause->setToolTip(tr("暂停将中止当前传输，恢复后从该集开头下载"));
    m_retry = new QPushButton(tr("重试选中"));
    m_remove = new QPushButton(tr("移除选中"));
    m_remove->setObjectName("remove");
    actions->addWidget(m_play);
    actions->addWidget(m_pause);
    for (const bool pause : {true, false}) {
        auto* action = new QPushButton(pause ? tr("暂停选中") : tr("继续选中"));
        action->setEnabled(false);
        connect(m_list, &QTreeWidget::itemSelectionChanged, action, [this, action] {
            const auto selected = m_list->selectedItems();
            action->setEnabled(std::any_of(selected.begin(), selected.end(), [](const auto* item) {
                return !item->data(0, Qt::UserRole + 1).toBool() && !item->data(0, Qt::UserRole + 2).toBool();
            }));
        });
        connect(action, &QPushButton::clicked, this, [this, pause] {
            m_queue->setJobsPaused(selectedKeys(), pause);
        });
        actions->addWidget(action);
    }
    actions->addWidget(m_retry);
    actions->addStretch();
    actions->addWidget(m_remove);
    layout->addLayout(actions);
    connect(m_queue, &DownloadQueue::changed, this, &DownloadsDialog::refresh);
    connect(m_queue, &DownloadQueue::progress, this, [this](const QString& label) {
        m_progress->setText(label);
        const auto key = m_queue->activeKey();
        for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
            auto* item = m_list->topLevelItem(i);
            if (item->data(0, Qt::UserRole) == key) {
                item->setText(2, label.section("  ", -1));
                break;
            }
        }
    });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
        const auto selection = m_list->selectedItems();
        m_play->setEnabled(selection.size() == 1 && selection.first()->data(0, Qt::UserRole + 1).toBool());
        m_remove->setEnabled(!selection.isEmpty());
        m_retry->setEnabled(std::any_of(selection.begin(), selection.end(), [](const auto* item) {
            return item->data(0, Qt::UserRole + 2).toBool();
        }));
    });
    connect(m_play, &QPushButton::clicked, this, &DownloadsDialog::playSelected);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &DownloadsDialog::playSelected);
    connect(m_pause, &QPushButton::clicked, this, [this] { m_queue->setPaused(!m_queue->paused()); });
    connect(m_retry, &QPushButton::clicked, this, [this] {
        for (const auto& id : selectedKeys()) m_queue->retry(id);
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        const auto keys = selectedKeys();
        if (QMessageBox::question(this, tr("移除下载"), tr("移除选中的 %1 集？已完成的文件将移入回收站。").arg(keys.size()),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            m_queue->remove(keys);
    });
    refresh();
}

QStringList DownloadsDialog::selectedKeys() const
{
    QStringList keys;
    for (const auto* item : m_list->selectedItems()) keys.append(item->data(0, Qt::UserRole).toString());
    return keys;
}

void DownloadsDialog::refresh()
{
    const auto selected = selectedKeys();
    m_list->clear();
    m_play->setEnabled(false);
    m_retry->setEnabled(false);
    m_remove->setEnabled(false);
    m_pause->setText(m_queue->paused() ? tr("全部继续") : tr("全部暂停"));
    m_pause->setEnabled(m_queue->paused() || !m_queue->entries().isEmpty());
    m_progress->setText(m_queue->entries().isEmpty() ? tr("暂无下载，可在播放器中选择缓存剧集")
                                                     : tr("共 %1 集").arg(m_queue->entries().size()));
    for (const auto& job : m_queue->entries()) {
        const QString status = m_queue->status(job);
        auto* item = new QTreeWidgetItem(m_list, {job.label(), job.source, status});
        item->setToolTip(2, status);
        item->setData(0, Qt::UserRole, job.key());
        const bool complete = !m_queue->localFile(job.key()).isEmpty();
        item->setData(0, Qt::UserRole + 1, complete);
        item->setData(0, Qt::UserRole + 2, !complete && !job.error.isEmpty());
        if (complete) item->setForeground(2, QColor("#67d8aa"));
        else if (!job.error.isEmpty()) item->setForeground(2, QColor("#ffabab"));
        if (selected.contains(job.key())) item->setSelected(true);
    }
}

void DownloadsDialog::playSelected()
{
    if (!m_play->isEnabled()) return;
    const auto key = selectedKeys().value(0);
    for (const auto& job : m_queue->entries()) {
        if (job.key() == key && !m_queue->localFile(key).isEmpty()) {
            const auto episode = job;
            accept();
            emit playRequested(episode);
            return;
        }
    }
}
