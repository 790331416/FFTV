#pragma once
#include <QDialog>
#include "../core/DownloadQueue.h"

class QLabel;
class QTreeWidget;
class QPushButton;

class DownloadsDialog final : public QDialog {
    Q_OBJECT
public:
    explicit DownloadsDialog(DownloadQueue* queue, QWidget* parent);
signals:
    void playRequested(const OfflineEpisode& episode);
private:
    void refresh();
    QStringList selectedKeys() const;
    void playSelected();
    DownloadQueue* m_queue;
    QLabel* m_progress;
    QTreeWidget* m_list;
    QPushButton* m_pause;
    QPushButton* m_play;
    QPushButton* m_retry;
    QPushButton* m_remove;
};
