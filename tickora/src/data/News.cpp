// Tickora — AGPL-3.0
#include "data/News.h"

#include "core/AppSettings.h"
#include "core/Http.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QSharedPointer>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <algorithm>

namespace tickora {

News& News::instance() {
    static News n;
    return n;
}

QVector<FeedPreset> News::presets() {
    return {
        {"india", "INDIA MARKETS", "Livemint · Economic Times · Moneycontrol · Business Standard",
         {"https://www.livemint.com/rss/markets", "https://economictimes.indiatimes.com/markets/rssfeeds/1977021501.cms",
          "https://www.moneycontrol.com/rss/marketreports.xml", "https://www.business-standard.com/rss/markets-106.rss"}},
        {"global", "GLOBAL MARKETS", "CNBC · Financial Times · BBC Business",
         {"https://search.cnbc.com/rs/search/combinedcms/view.xml?partnerId=wrss01&id=100003114",
          "https://www.ft.com/markets?format=rss", "https://feeds.bbci.co.uk/news/business/rss.xml"}},
        {"crypto", "CRYPTO", "CoinDesk · Cointelegraph · Decrypt",
         {"https://www.coindesk.com/arc/outboundfeeds/rss/", "https://cointelegraph.com/rss", "https://decrypt.co/feed"}},
    };
}

QStringList News::activeFeeds() {
    auto& s = AppSettings::instance();
    const QStringList on = s.value(keys::kNewsPresets, QStringList{"india"}).toStringList();
    QStringList urls;
    for (const auto& p : presets())
        if (on.contains(p.id))
            urls << p.urls;
    for (const auto& v : s.jsonArray(keys::kNewsCustom)) {
        const auto o = v.toObject();
        if (o.value("enabled").toBool(true))
            urls << o.value("url").toString();
    }
    urls.removeDuplicates();
    return urls;
}

static QString plain(const QString& html) {
    QString t = QTextDocumentFragment::fromHtml(html).toPlainText().simplified();
    if (t.size() > 280)
        t = t.left(277) + "...";
    return t;
}

static QDateTime parseDate(const QString& raw) {
    QString s = raw.trimmed();
    QDateTime d = QDateTime::fromString(s, Qt::RFC2822Date);
    if (d.isValid())
        return d;
    d = QDateTime::fromString(s, Qt::ISODate);
    if (d.isValid())
        return d;
    d = QDateTime::fromString(s, Qt::ISODateWithMs);
    if (d.isValid())
        return d;
    // "Fri, 18 Dec 2026 10:15:00 IST" and similar: drop a trailing zone name.
    static const QRegularExpression tz("\\s+[A-Z]{2,4}$");
    if (s.contains(tz)) {
        const bool ist = s.endsWith("IST");
        s.remove(tz);
        d = QDateTime::fromString(s + (ist ? " +0530" : " +0000"), Qt::RFC2822Date);
        if (d.isValid())
            return d;
    }
    return {};
}

QVector<NewsItem> News::parse(const QByteArray& xml, const QString& fallbackSource, QString* error) {
    QVector<NewsItem> out;
    QXmlStreamReader r(xml);
    QString channelTitle;
    NewsItem cur;
    bool inItem = false;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const QString n = r.name().toString().toLower();
            if (n == "item" || n == "entry") {
                inItem = true;
                cur = NewsItem{};
            } else if (n == "title") {
                const QString t = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                if (inItem)
                    cur.title = plain(t);
                else if (channelTitle.isEmpty())
                    channelTitle = plain(t);
            } else if (inItem && n == "link") {
                const QString href = r.attributes().value("href").toString();
                const QString rel = r.attributes().value("rel").toString();
                if (!href.isEmpty()) {
                    if (cur.link.isEmpty() || rel == "alternate")
                        cur.link = href;
                } else {
                    const QString t = r.readElementText().trimmed();
                    if (!t.isEmpty())
                        cur.link = t;
                }
            } else if (inItem && (n == "description" || n == "summary" || n == "content")) {
                if (cur.summary.isEmpty())
                    cur.summary = plain(r.readElementText(QXmlStreamReader::IncludeChildElements));
            } else if (inItem && (n == "pubdate" || n == "published" || n == "updated" || n == "date")) {
                if (!cur.published.isValid())
                    cur.published = parseDate(r.readElementText());
            } else if (inItem && n == "source") {
                cur.source = r.readElementText().trimmed();
            }
        } else if (r.isEndElement()) {
            const QString n = r.name().toString().toLower();
            if ((n == "item" || n == "entry") && inItem) {
                inItem = false;
                if (cur.source.isEmpty())
                    cur.source = channelTitle.isEmpty() ? fallbackSource : channelTitle;
                if (!cur.title.isEmpty())
                    out.push_back(cur);
            }
        }
    }
    if (r.hasError() && out.isEmpty() && error)
        *error = "Not a valid RSS or Atom feed (" + r.errorString() + ")";
    else if (out.isEmpty() && error)
        *error = "Feed has no articles";
    return out;
}

static QString hostOf(const QString& url) { return QUrl(url).host().remove(QRegularExpression("^(www|feeds?)\\.")); }

void News::fetchAll(QObject* ctx, std::function<void(const QVector<NewsItem>&, const QStringList&)> cb) {
    const QStringList feeds = activeFeeds();
    if (feeds.isEmpty()) {
        latest_.clear();
        cb({}, {"No news feeds switched on. Pick some in Settings."});
        return;
    }
    auto items = QSharedPointer<QVector<NewsItem>>::create();
    auto errors = QSharedPointer<QStringList>::create();
    auto left = QSharedPointer<int>::create(feeds.size());
    for (const auto& url : feeds) {
        Http::get(QUrl(url), {{"Accept", "application/rss+xml, application/atom+xml, application/xml, text/xml"}}, ctx,
                  [this, url, items, errors, left, cb](const HttpReply& r) {
                      if (r.ok) {
                          QString err;
                          auto parsed = parse(r.body, hostOf(url), &err);
                          *items += parsed;
                          if (parsed.isEmpty())
                              *errors << hostOf(url) + ": " + err;
                      } else {
                          *errors << hostOf(url) + ": " + r.error;
                      }
                      if (--(*left) > 0)
                          return;
                      // Newest first, drop duplicate headlines.
                      std::stable_sort(items->begin(), items->end(), [](const NewsItem& a, const NewsItem& b) {
                          return a.published > b.published;
                      });
                      QSet<QString> seen;
                      QVector<NewsItem> uniq;
                      for (const auto& it : *items) {
                          const QString key = it.title.toLower().simplified();
                          if (seen.contains(key))
                              continue;
                          seen.insert(key);
                          uniq << it;
                      }
                      latest_ = uniq;
                      emit updated();
                      cb(uniq, *errors);
                  });
    }
}

void News::testFeed(const QString& url, QObject* ctx, std::function<void(bool, QString)> cb) {
    const QUrl u(url.trimmed());
    if (!u.isValid() || (u.scheme() != "https" && u.scheme() != "http")) {
        cb(false, "Enter a full http:// or https:// address");
        return;
    }
    Http::get(u, {}, ctx, [cb, url](const HttpReply& r) {
        if (!r.ok) {
            cb(false, "Could not load feed: " + r.error);
            return;
        }
        QString err;
        const auto items = parse(r.body, hostOf(url), &err);
        if (items.isEmpty())
            cb(false, err);
        else
            cb(true, QString("Works · %1 articles, latest: %2").arg(items.size()).arg(items.first().title.left(60)));
    });
}

void News::forQuery(const QString& query, QObject* ctx, std::function<void(const QVector<NewsItem>&)> cb) {
    QUrl url("https://news.google.com/rss/search");
    QUrlQuery q;
    q.addQueryItem("q", query + " stock");
    q.addQueryItem("hl", "en-IN");
    q.addQueryItem("gl", "IN");
    q.addQueryItem("ceid", "IN:en");
    url.setQuery(q);
    Http::get(url, {}, ctx, [cb](const HttpReply& r) {
        auto items = r.ok ? parse(r.body, "Google News") : QVector<NewsItem>{};
        if (items.size() > 15)
            items.resize(15);
        cb(items);
    });
}

} // namespace tickora
