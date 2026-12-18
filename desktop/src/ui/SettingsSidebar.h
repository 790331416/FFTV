#ifndef SETTINGSSIDEBAR_H
#define SETTINGSSIDEBAR_H

#include <QWidget>
#include "ui_SettingsSidebar.h"
#include "../core/ConfigManager.h"

class SettingsSidebar : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsSidebar(QWidget *parent = nullptr);
    ~SettingsSidebar() override;

signals:
    void settingsChanged();
    void importConfigRequested();
    void exportConfigRequested();

private slots:
    void onApiSelectionChanged();
    void onFeatureToggleChanged();
    void onImportConfigClicked();
    void onExportConfigClicked();
    void onCloseButtonClicked();

private:
    void setupConnections();
    void loadSettings();
    void saveSettings();
    void createApiCheckboxes();

private:
    Ui::SettingsSidebar *ui;
    ConfigManager* m_configManager;
};

#endif // SETTINGSSIDEBAR_H