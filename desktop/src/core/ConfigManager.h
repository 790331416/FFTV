#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QSettings>

class ConfigManager : public QObject
{
    Q_OBJECT

public:
    explicit ConfigManager(QObject *parent = nullptr);

    // API设置
    QStringList getEnabledApis() const;
    void setEnabledApis(const QStringList& apis);
    
    // 功能开关
    bool isContentFilterEnabled() const;
    void setContentFilterEnabled(bool enabled);
    
    bool isAdFilterEnabled() const;
    void setAdFilterEnabled(bool enabled);
    
    bool isDoubanRecommendationEnabled() const;
    void setDoubanRecommendationEnabled(bool enabled);

private:
    QSettings* m_settings;
};

#endif // CONFIGMANAGER_H