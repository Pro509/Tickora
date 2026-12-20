// Tickora — AGPL-3.0. RSS/Atom news from feeds the user picks in Settings.
#pragma once
#include <QDateTime>
#include <QObject>
#include <QVector>
#include <functional>

namespace tickora {

struct NewsItem {
    QString title, link, source, summary;
    QDateTime published;
};

struct FeedPreset {
    QString id, name, description;
    QStringList urls;
};

class News : public QObject {
    Q_OBJECT
  public:
    static News& instance();

    static QVector<FeedPreset> presets();
    /// URLs of every feed switched on in Settings (presets + custom).
    static QStringList activeFeeds();

    /// Parses RSS 2.0, RSS 1.0 (RDF) and Atom.
    static QVector<NewsItem> parse(const QByteArray& xml, const QString& fallbackSource, QString* error = nullptr);

    void fetchAll(QObject* ctx, std::function<void(const QVector<NewsItem>&, const QStringList& errors)> cb);
    void testFeed(const QString& url, QObject* ctx, std::function<void(bool, QString)> cb);
    /// Headlines about one company (Google News search RSS).
    void forQuery(const QString& query, QObject* ctx, std::function<void(const QVector<NewsItem>&)> cb);

    const QVector<NewsItem>& latest() const { return latest_; }

  signals:
    void updated();

  private:
    News() = default;
    QVector<NewsItem> latest_;
};

} // namespace tickora
