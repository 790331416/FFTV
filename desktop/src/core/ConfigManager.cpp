#include "ConfigManager.h"
#include "ApiClient.h"
#include <QStandardPaths>
#include <QDir>

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
    QString configPath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(configPath);
    m_settings = new QSettings(configPath + "/config.ini", QSettings::IniFormat, this);
}

QStringList ConfigManager::getEnabledApis() const
{
    return ApiClient::normalizeEnabledSourceNames(
        m_settings->value("apis/enabled", ApiClient::defaultEnabledSourceNames()).toStringList());
}

void ConfigManager::setEnabledApis(const QStringList& apis)
{
    m_settings->setValue("apis/enabled", apis);
    m_settings->sync();
}

bool ConfigManager::isContentFilterEnabled() const
{
    return m_settings->value("filters/content", true).toBool();
}

void ConfigManager::setContentFilterEnabled(bool enabled)
{
    m_settings->setValue("filters/content", enabled);
    m_settings->sync();
}

bool ConfigManager::isAdFilterEnabled() const
{
    return m_settings->value("filters/ad", true).toBool();
}

void ConfigManager::setAdFilterEnabled(bool enabled)
{
    m_settings->setValue("filters/ad", enabled);
    m_settings->sync();
}

bool ConfigManager::isDoubanRecommendationEnabled() const
{
    return m_settings->value("features/douban_recommendation", true).toBool();
}

void ConfigManager::setDoubanRecommendationEnabled(bool enabled)
{
    m_settings->setValue("features/douban_recommendation", enabled);
    m_settings->sync();
}
