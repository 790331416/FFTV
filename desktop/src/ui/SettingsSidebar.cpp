#include "SettingsSidebar.h"
#include <QCheckBox>
#include <QVBoxLayout>
#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include "../core/ApiClient.h"

QWidget *releaseSettings(QWidget *parent);

SettingsSidebar::SettingsSidebar(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::SettingsSidebar)
    , m_configManager(new ConfigManager(this))
{
    ui->setupUi(this);
    ui->verticalLayout->addWidget(releaseSettings(this));
    createApiCheckboxes();
    setupConnections();
    loadSettings();
}

SettingsSidebar::~SettingsSidebar()
{
    delete ui;
}

void SettingsSidebar::setupConnections()
{
    // 连接按钮信号
    connect(ui->closeButton, &QPushButton::clicked, 
            this, &SettingsSidebar::onCloseButtonClicked);
    connect(ui->selectAllButton, &QPushButton::clicked, 
            this, [this]() {
                for (auto* checkbox : this->findChildren<QCheckBox*>()) {
                    if (checkbox->objectName().startsWith("apiCheckbox_")) {
                        checkbox->setChecked(true);
                    }
                }
                saveSettings();
            });
    connect(ui->deselectAllButton, &QPushButton::clicked, 
            this, [this]() {
                for (auto* checkbox : this->findChildren<QCheckBox*>()) {
                    if (checkbox->objectName().startsWith("apiCheckbox_")) {
                        checkbox->setChecked(false);
                    }
                }
                saveSettings();
            });
    connect(ui->selectNormalButton, &QPushButton::clicked, 
            this, [this]() {
                const auto normalApis = ApiClient::defaultEnabledSourceNames();
                for (auto* checkbox : this->findChildren<QCheckBox*>()) {
                    if (checkbox->objectName().startsWith("apiCheckbox_")) {
                        checkbox->setChecked(normalApis.contains(checkbox->text()));
                    }
                }
                saveSettings();
            });
    
    // 连接功能开关
    connect(ui->contentFilterCheckbox, &QCheckBox::checkStateChanged, 
            this, &SettingsSidebar::onFeatureToggleChanged);
    connect(ui->adFilterCheckbox, &QCheckBox::checkStateChanged, 
            this, &SettingsSidebar::onFeatureToggleChanged);
    connect(ui->doubanRecCheckbox, &QCheckBox::checkStateChanged, 
            this, &SettingsSidebar::onFeatureToggleChanged);
    
    // 隐藏整个"一般功能"区域（导入导出按钮）
    ui->generalGroup->hide();
    
    // 隐藏"功能开关"区域（三个功能默认开启，无需用户操作）
    ui->featuresGroup->hide();
}

void SettingsSidebar::createApiCheckboxes()
{
    QStringList apis = ApiClient::availableSourceNames();
    
    for (const QString& api : apis) {
        auto checkbox = new QCheckBox(api);
        checkbox->setObjectName(QString("apiCheckbox_%1").arg(api));
        checkbox->setStyleSheet(
            "QCheckBox { "
            "color: #ccc; "
            "spacing: 10px; "
            "font-size: 13px; "
            "background: transparent; "
            "border: none; "
            "} "
            "QCheckBox::indicator { "
            "width: 16px; "
            "height: 16px; "
            "border: 1px solid #38526c; "
            "border-radius: 3px; "
            "background: #132840; "
            "} "
            "QCheckBox::indicator:checked { "
            "background: #60ccff; "
            "border-color: #60ccff; "
            "} "
            "QCheckBox::indicator:hover { "
            "border-color: #60ccff; "
            "}"
        );
        ui->apiLayout->addWidget(checkbox);
        connect(checkbox, &QCheckBox::checkStateChanged, 
                this, &SettingsSidebar::onApiSelectionChanged);
    }
    
    // 加载持久化的自定义API
    QSettings settings;
    settings.beginGroup("CustomApis");
    QStringList customKeys = settings.childKeys();
    for (const QString& name : customKeys) {
        QString url = settings.value(name).toString();
        if (!url.isEmpty() && !ApiClient::sourceUrlMap().contains(name)) {
            ApiClient::sourceUrlMap().insert(name, url);
            auto checkbox = new QCheckBox(name);
            checkbox->setObjectName(QString("apiCheckbox_%1").arg(name));
            checkbox->setStyleSheet(
                "QCheckBox { "
                "color: #ccc; "
                "spacing: 10px; "
                "font-size: 13px; "
                "background: transparent; "
                "border: none; "
                "} "
                "QCheckBox::indicator { "
                "width: 16px; "
                "height: 16px; "
                "border: 1px solid #38526c; "
                "border-radius: 3px; "
                "background: #132840; "
                "} "
                "QCheckBox::indicator:checked { "
                "background: #60ccff; "
                "border-color: #60ccff; "
                "} "
                "QCheckBox::indicator:hover { "
                "border-color: #60ccff; "
                "}"
            );
            ui->apiLayout->addWidget(checkbox);
            connect(checkbox, &QCheckBox::checkStateChanged,
                    this, &SettingsSidebar::onApiSelectionChanged);
        }
    }
    settings.endGroup();
    
    // 添加自定义API按钮连接
    connect(ui->addCustomApiButton, &QPushButton::clicked, 
            this, [this]() {
                // 创建自定义深色对话框
                auto* dlg = new QDialog(this);
                dlg->setWindowTitle("添加自定义API");
                dlg->setFixedSize(380, 260);
                dlg->setStyleSheet(
                    "QDialog { background: #132840; border: 1px solid #284464; border-radius: 10px; }"
                    "QLabel { color: #ccc; font-size: 13px; background: transparent; border: none; }"
                    "QLineEdit { background: #252525; color: #e0e0e0; border: 1px solid #38526c; "
                    "border-radius: 6px; padding: 8px 12px; font-size: 13px; }"
                    "QLineEdit:focus { border-color: #60ccff; }"
                    "QLineEdit::placeholder { color: #555; }"
                );
                
                auto* layout = new QVBoxLayout(dlg);
                layout->setContentsMargins(24, 20, 24, 20);
                layout->setSpacing(12);
                
                // 标题
                auto* title = new QLabel("添加自定义API");
                title->setStyleSheet("QLabel { color: #e0e0e0; font-size: 16px; font-weight: bold; }");
                layout->addWidget(title);
                
                // API名称
                auto* nameLabel = new QLabel("API名称");
                layout->addWidget(nameLabel);
                auto* nameInput = new QLineEdit();
                nameInput->setPlaceholderText("例如：我的资源站");
                layout->addWidget(nameInput);
                
                // API地址
                auto* urlLabel = new QLabel("API地址");
                layout->addWidget(urlLabel);
                auto* urlInput = new QLineEdit();
                urlInput->setPlaceholderText("http:// 或 https:// 开头");
                layout->addWidget(urlInput);
                
                // 错误提示
                auto* errorLabel = new QLabel("");
                errorLabel->setStyleSheet("QLabel { color: #ff4444; font-size: 11px; }");
                errorLabel->hide();
                layout->addWidget(errorLabel);
                
                layout->addStretch();
                
                // 按钮行
                auto* btnLayout = new QHBoxLayout();
                btnLayout->setSpacing(12);
                btnLayout->addStretch();
                
                auto* cancelBtn = new QPushButton("取消");
                cancelBtn->setFixedSize(80, 34);
                cancelBtn->setCursor(Qt::PointingHandCursor);
                cancelBtn->setStyleSheet(
                    "QPushButton { background: #223b57; color: #aaa; border: 1px solid #38526c; "
                    "border-radius: 6px; font-size: 13px; }"
                    "QPushButton:hover { background: #284464; color: #e0e0e0; }"
                );
                
                auto* confirmBtn = new QPushButton("添加");
                confirmBtn->setFixedSize(80, 34);
                confirmBtn->setCursor(Qt::PointingHandCursor);
                confirmBtn->setStyleSheet(
                    "QPushButton { background: #60ccff; color: #000; border: none; "
                    "border-radius: 6px; font-size: 13px; font-weight: bold; }"
                    "QPushButton:hover { background: #33ddff; }"
                );
                
                btnLayout->addWidget(cancelBtn);
                btnLayout->addWidget(confirmBtn);
                layout->addLayout(btnLayout);
                
                connect(cancelBtn, &QPushButton::clicked, dlg, &QDialog::reject);
                connect(confirmBtn, &QPushButton::clicked, dlg, [=]() {
                    QString name = nameInput->text().trimmed();
                    QString url = urlInput->text().trimmed();
                    
                    if (name.isEmpty()) {
                        errorLabel->setText("请输入API名称");
                        errorLabel->show();
                        return;
                    }
                    if (url.isEmpty()) {
                        errorLabel->setText("请输入API地址");
                        errorLabel->show();
                        return;
                    }
                    if (!url.startsWith("http://") && !url.startsWith("https://")) {
                        errorLabel->setText("地址需以 http:// 或 https:// 开头");
                        errorLabel->show();
                        return;
                    }
                    if (ApiClient::sourceUrlMap().contains(name)) {
                        errorLabel->setText("该API名称已存在");
                        errorLabel->show();
                        return;
                    }
                    dlg->accept();
                });
                
                if (dlg->exec() != QDialog::Accepted) {
                    dlg->deleteLater();
                    return;
                }
                
                QString name = nameInput->text().trimmed();
                QString url = urlInput->text().trimmed();
                if (url.endsWith("/")) url.chop(1);
                dlg->deleteLater();
                
                // 创建复选框（样式与其他API一致）
                auto checkbox = new QCheckBox(name);
                checkbox->setObjectName(QString("apiCheckbox_%1").arg(name));
                checkbox->setChecked(true);
                checkbox->setStyleSheet(
                    "QCheckBox { "
                    "color: #ccc; "
                    "spacing: 10px; "
                    "font-size: 13px; "
                    "background: transparent; "
                    "border: none; "
                    "} "
                    "QCheckBox::indicator { "
                    "width: 16px; "
                    "height: 16px; "
                    "border: 1px solid #38526c; "
                    "border-radius: 3px; "
                    "background: #132840; "
                    "} "
                    "QCheckBox::indicator:checked { "
                    "background: #60ccff; "
                    "border-color: #60ccff; "
                    "} "
                    "QCheckBox::indicator:hover { "
                    "border-color: #60ccff; "
                    "}"
                );
                ui->apiLayout->addWidget(checkbox);
                connect(checkbox, &QCheckBox::checkStateChanged, 
                        this, &SettingsSidebar::onApiSelectionChanged);
                
                // 注册自定义API到ApiClient的sourceUrlMap
                ApiClient::sourceUrlMap().insert(name, url);
                
                // 持久化自定义API（重启后恢复）
                QSettings settings;
                settings.beginGroup("CustomApis");
                settings.setValue(name, url);
                settings.endGroup();
                
                saveSettings();
            });
}

void SettingsSidebar::loadSettings()
{
    // 加载启用的API
    QStringList enabledApis = m_configManager->getEnabledApis();
    for (auto* checkbox : this->findChildren<QCheckBox*>()) {
        if (checkbox->objectName().startsWith("apiCheckbox_")) {
            const QSignalBlocker blocker(checkbox);
            checkbox->setChecked(enabledApis.contains(checkbox->text()));
        }
    }
    ui->apiCountLabel->setText(QString("已选API数量：%1").arg(enabledApis.size()));

    const QSignalBlocker contentBlocker(ui->contentFilterCheckbox);
    const QSignalBlocker adBlocker(ui->adFilterCheckbox);
    const QSignalBlocker doubanBlocker(ui->doubanRecCheckbox);
    ui->contentFilterCheckbox->setChecked(m_configManager->isContentFilterEnabled());
    ui->adFilterCheckbox->setChecked(m_configManager->isAdFilterEnabled());
    ui->adFilterCheckbox->setText(tr("广告过滤（桌面端暂未支持）"));
    ui->adFilterCheckbox->setAccessibleName(ui->adFilterCheckbox->text());
    ui->adFilterCheckbox->setEnabled(false);
    ui->doubanRecCheckbox->setChecked(m_configManager->isDoubanRecommendationEnabled());
}

void SettingsSidebar::saveSettings()
{
    // 保存启用的API
    QStringList enabledApis;
    for (auto* checkbox : this->findChildren<QCheckBox*>()) {
        if (checkbox->objectName().startsWith("apiCheckbox_") && checkbox->isChecked()) {
            enabledApis.append(checkbox->text());
        }
    }
    m_configManager->setEnabledApis(enabledApis);
    
    // 更新API计数显示
    ui->apiCountLabel->setText(QString("已选API数量：%1").arg(enabledApis.size()));
    
    // 保存功能开关
    m_configManager->setContentFilterEnabled(ui->contentFilterCheckbox->isChecked());
    m_configManager->setAdFilterEnabled(ui->adFilterCheckbox->isChecked());
    m_configManager->setDoubanRecommendationEnabled(ui->doubanRecCheckbox->isChecked());
    
    emit settingsChanged();
}

void SettingsSidebar::onApiSelectionChanged()
{
    saveSettings();
}

void SettingsSidebar::onFeatureToggleChanged()
{
    saveSettings();
}

void SettingsSidebar::onImportConfigClicked()
{
    emit importConfigRequested();
}

void SettingsSidebar::onExportConfigClicked()
{
    emit exportConfigRequested();
}

void SettingsSidebar::onCloseButtonClicked()
{
    this->hide();
}
