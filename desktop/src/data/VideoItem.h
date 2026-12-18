#ifndef VIDEOITEM_H
#define VIDEOITEM_H

#include <QString>
#include <QList>
#include <QMetaType>
#include <QStringList>

inline QStringList episodeUrlsForLine(const QString& line)
{
    QStringList urls;
    for (const auto& episode : line.split('#')) {
        const auto url = episode.section('$', 1).trimmed();
        if (!url.isEmpty()) urls.append(url);
    }
    return urls;
}

namespace models {

class VideoItem
{
public:
    VideoItem() = default;

    // Getters
    QString getId() const { return m_id; }
    QString getTitle() const { return m_title; }
    double getRating() const { return m_rating; }
    QString getCoverImageUrl() const { return m_coverImageUrl; }
    QString getDescription() const { return m_description; }
    QStringList getTags() const { return m_tags; }
    QString getCategory() const { return m_category; }
    int getYear() const { return m_year; }
    QString getRemarks() const { return m_remarks; }
    QString getSourceName() const { return m_sourceName; }
    QString getTypeName() const { return m_typeName; }
    
    // 新增字段的getter
    QString getDirector() const { return m_director; }
    QString getCast() const { return m_cast; }
    QString getRegion() const { return m_region; }
    QString getLanguage() const { return m_language; }
    QStringList getEpisodeUrls() const { return m_episodeUrls; }
    QString getPlayUrl() const { return m_playUrl; }
    QString getRawPlayUrl() const { return m_rawPlayUrl; }

    // Setters
    void setId(const QString& id) { m_id = id; }
    void setTitle(const QString& title) { m_title = title; }
    void setRating(double rating) { m_rating = rating; }
    void setCoverImageUrl(const QString& url) { m_coverImageUrl = url; }
    void setDescription(const QString& desc) { m_description = desc; }
    void setTags(const QStringList& tags) { m_tags = tags; }
    void setCategory(const QString& category) { m_category = category; }
    void setYear(int year) { m_year = year; }
    void setRemarks(const QString& remarks) { m_remarks = remarks; }
    void setSourceName(const QString& sourceName) { m_sourceName = sourceName; }
    void setTypeName(const QString& typeName) { m_typeName = typeName; }
    
    // 新增字段的setter
    void setDirector(const QString& director) { m_director = director; }
    void setCast(const QString& cast) { m_cast = cast; }
    void setRegion(const QString& region) { m_region = region; }
    void setLanguage(const QString& language) { m_language = language; }
    void setEpisodeUrls(const QStringList& urls) { m_episodeUrls = urls; }
    void setPlayUrl(const QString& url) { m_playUrl = url; }
    void setRawPlayUrl(const QString& url) { m_rawPlayUrl = url; }

private:
    QString m_id;
    QString m_title;
    double m_rating = 0.0;
    QString m_coverImageUrl;
    QString m_description;
    QStringList m_tags;
    QString m_category;
    int m_year = 0;
    QString m_remarks;      // 备注（HD、正片等）
    QString m_sourceName;   // 来源名称（豆瓣、电影天堂等）
    QString m_typeName;     // 类型名称（电视剧、剧情片等）
    
    // 新增字段
    QString m_director;     // 导演
    QString m_cast;         // 演员
    QString m_region;       // 地区
    QString m_language;     // 语言
    QStringList m_episodeUrls; // 剧集URL列表
    QString m_playUrl;      // 当前播放URL
    QString m_rawPlayUrl;   // 原始vod_play_url（包含多源$$$分隔）
};

} // namespace models

Q_DECLARE_METATYPE(models::VideoItem)

#endif // VIDEOITEM_H
