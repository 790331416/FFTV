#ifndef SEARCHRESULTSPAGE_H
#define SEARCHRESULTSPAGE_H

#include <QWidget>
#include "ui_SearchResultsPage.h"
#include "../core/VideoManager.h"
#include "../data/HistoryManager.h"

class SearchResultsPage : public QWidget
{
    Q_OBJECT

public:
    explicit SearchResultsPage(QWidget *parent = nullptr);
    ~SearchResultsPage();

    void setSearchQuery(const QString& query);
    QString searchQuery() const { return m_currentQuery; }
    void loadSearchResults(const QList<models::VideoItem>& videos);
    void showLoading();
    void showError(const QString& error);
    void finishSearch();

signals:
    void backButtonClicked();
    void videoSelected(const models::VideoItem& video);
    void settingsRequested();
    void historyRequested();
    void searchInitiatedLocally();

private slots:
    void onHomeButtonClicked();
    void onSearchButtonClicked();
    void onClearSearchButtonClicked();
    void onSettingsButtonClicked();
    void onHistoryButtonClicked();
    void onClearHistoryButtonClicked();
    void onRecentTagClicked();
    // void onVideoCardClicked(); // 已通过eventFilter处理

private:
    void setupConnections();
    void appendVideoCards(qsizetype start);
    QWidget* createVideoCard(const models::VideoItem& video);
    
protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    Ui::SearchResultsPage *ui;
    VideoManager* m_videoManager;
    HistoryManager* m_historyManager;
    QString m_currentQuery;
    QList<models::VideoItem> m_currentVideos;
};

#endif // SEARCHRESULTSPAGE_H
