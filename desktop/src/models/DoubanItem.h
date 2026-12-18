#ifndef DOUBAN_ITEM_H
#define DOUBAN_ITEM_H

#include <QString>
#include <QUrl>

namespace models {

/**
 * @brief 豆瓣影视项目数据结构
 */
class DoubanItem
{
public:
    DoubanItem() = default;
    
    // Getters
    QString getId() const { return m_id; }
    QString getTitle() const { return m_title; }
    double getRating() const { return m_rating; }
    QUrl getCoverUrl() const { return m_coverUrl; }
    QString getUrl() const { return m_url; }
    QString getType() const { return m_type; } // movie 或 tv
    
    // Setters
    void setId(const QString& id) { m_id = id; }
    void setTitle(const QString& title) { m_title = title; }
    void setRating(double rating) { m_rating = rating; }
    void setCoverUrl(const QUrl& url) { m_coverUrl = url; }
    void setUrl(const QString& url) { m_url = url; }
    void setType(const QString& type) { m_type = type; }
    
private:
    QString m_id;
    QString m_title;
    double m_rating = 0.0;
    QUrl m_coverUrl;
    QString m_url;
    QString m_type; // 区分电影(movie)和电视剧(tv)
};

} // namespace models

#endif // DOUBAN_ITEM_H