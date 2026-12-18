#ifndef HISTORYSIDEBAR_H
#define HISTORYSIDEBAR_H

#include <QWidget>
#include "ui_HistorySidebar.h"
#include "../data/HistoryManager.h"

class HistorySidebar : public QWidget
{
    Q_OBJECT

public:
    explicit HistorySidebar(QWidget *parent = nullptr);
    ~HistorySidebar();
    void setHistoryManager(HistoryManager* manager);

    void updateHistoryList();
    void clearHistory();

signals:
    void historyItemSelected(const QString& historyId);
    void clearHistoryRequested();

private slots:
    void onClearHistoryClicked();
    void onCloseButtonClicked();

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    void setupConnections();
    void loadHistoryItems();
    QWidget* createHistoryCard(const HistoryItem& item);

private:
    Ui::HistorySidebar *ui;
    HistoryManager* m_historyManager;
    QList<QWidget*> m_dynamicHistoryWidgets;
};

#endif // HISTORYSIDEBAR_H
