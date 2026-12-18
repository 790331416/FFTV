#include "SearchHistoryManager.h"
#include <QDebug>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

SearchHistoryManager::SearchHistoryManager(QObject *parent)
    : QObject(parent)
    , m_settings(new QSettings("FFVideo", "SearchHistory", this))
    , m_maxHistorySize(DEFAULT_MAX_SIZE)
{
    loadHistory();
    cleanExpiredHistory();
}

SearchHistoryManager::~SearchHistoryManager()
{
    saveHistory();
}

void SearchHistoryManager::addSearch(const QString& query)
{
    if (query.trimmed().isEmpty()) {
        return;
    }
    
    // 清理输入，防止XSS，限制长度
    QString cleanQuery = query.trimmed();
    if (cleanQuery.length() > 50) {
        cleanQuery = cleanQuery.left(50);
    }
    
    // 清理过期记录
    cleanExpiredHistory();
    
    // 移除已存在的相同项
    m_history.erase(
        std::remove_if(m_history.begin(), m_history.end(),
            [&cleanQuery](const SearchHistoryItem& item) {
                return item.text == cleanQuery;
            }),
        m_history.end()
    );
    
    // 添加新项到开头
    SearchHistoryItem newItem(cleanQuery, QDateTime::currentDateTime());
    m_history.prepend(newItem);
    
    // 限制历史记录数量
    if (m_history.size() > m_maxHistorySize) {
        m_history = m_history.mid(0, m_maxHistorySize);
    }
    
    saveHistory();
    emit historyChanged();
    
    qDebug() << "添加搜索历史:" << cleanQuery << "当前历史记录数:" << m_history.size();
}

QList<SearchHistoryManager::SearchHistoryItem> SearchHistoryManager::getHistory() const
{
    return m_history;
}

void SearchHistoryManager::removeSingleHistory(const QString& query)
{
    int originalSize = m_history.size();
    
    m_history.erase(
        std::remove_if(m_history.begin(), m_history.end(),
            [&query](const SearchHistoryItem& item) {
                return item.text == query;
            }),
        m_history.end()
    );
    
    if (m_history.size() != originalSize) {
        saveHistory();
        emit historyChanged();
        qDebug() << "删除搜索历史:" << query;
    }
}

void SearchHistoryManager::clearHistory()
{
    m_history.clear();
    saveHistory();
    emit historyChanged();
    qDebug() << "清空搜索历史";
}

void SearchHistoryManager::setMaxHistorySize(int size)
{
    if (size > 0 && size <= 100) {
        m_maxHistorySize = size;
        
        // 如果当前历史记录超过新的限制，裁剪
        if (m_history.size() > m_maxHistorySize) {
            m_history = m_history.mid(0, m_maxHistorySize);
            saveHistory();
            emit historyChanged();
        }
    }
}

void SearchHistoryManager::loadHistory()
{
    m_history.clear();
    
    int size = m_settings->beginReadArray("searchHistory");
    for (int i = 0; i < size; ++i) {
        m_settings->setArrayIndex(i);
        QString text = m_settings->value("text").toString();
        QDateTime timestamp = m_settings->value("timestamp").toDateTime();
        
        if (!text.isEmpty() && timestamp.isValid()) {
            m_history.append(SearchHistoryItem(text, timestamp));
        }
    }
    m_settings->endArray();
    
    qDebug() << "加载搜索历史:" << m_history.size() << "条记录";
}

void SearchHistoryManager::saveHistory()
{
    m_settings->beginWriteArray("searchHistory");
    for (int i = 0; i < m_history.size(); ++i) {
        m_settings->setArrayIndex(i);
        m_settings->setValue("text", m_history[i].text);
        m_settings->setValue("timestamp", m_history[i].timestamp);
    }
    m_settings->endArray();
    m_settings->sync();
    
    qDebug() << "保存搜索历史:" << m_history.size() << "条记录";
}

void SearchHistoryManager::cleanExpiredHistory()
{
    QDateTime now = QDateTime::currentDateTime();
    qint64 expiryMillis = EXPIRY_DAYS * 24 * 60 * 60 * 1000;
    
    int originalSize = m_history.size();
    
    m_history.erase(
        std::remove_if(m_history.begin(), m_history.end(),
            [&now, expiryMillis](const SearchHistoryItem& item) {
                return item.timestamp.msecsTo(now) > expiryMillis;
            }),
        m_history.end()
    );
    
    if (m_history.size() != originalSize) {
        qDebug() << "清理过期搜索历史:" << (originalSize - m_history.size()) << "条";
    }
}
