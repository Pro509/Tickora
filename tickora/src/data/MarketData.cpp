// Tickora — AGPL-3.0
#include "data/MarketData.h"

#include "core/Http.h"

#include <QJsonArray>
#include <QMap>
#include <QSet>
#include <algorithm>
#include <QPointer>
#include <QRegularExpression>
#include <QSharedPointer>
#include <QUrlQuery>

namespace tickora {

static const QString kQ1 = "https://query1.finance.yahoo.com";
static const QString kQ2 = "https://query2.finance.yahoo.com";

MarketData& MarketData::instance() {
    static MarketData m;
    return m;
}

QVector<IndexDef> headerIndices() {
    return {{"^NSEI", "NIFTY 50"}, {"^BSESN", "SENSEX"}, {"^NSEBANK", "BANK NIFTY"}, {"INR=X", "USD/INR"}};
}

QVector<IndexDef> marketOverview() {
    return {{"^NSEI", "NIFTY 50"},     {"^BSESN", "SENSEX"},      {"^NSEBANK", "BANK NIFTY"}, {"^CNXIT", "NIFTY IT"},
            {"^GSPC", "S&P 500"},      {"^IXIC", "NASDAQ"},       {"^DJI", "DOW JONES"},      {"^FTSE", "FTSE 100"},
            {"^N225", "NIKKEI 225"},   {"INR=X", "USD/INR"},      {"GC=F", "GOLD"},           {"CL=F", "CRUDE OIL"},
            {"BTC-USD", "BITCOIN"}};
}

QString MarketData::yahooSymbol(const QString& symbol, const QString& exchange) {
    QString s = symbol.trimmed().toUpper();
    if (s.isEmpty() || s.startsWith('^') || s.contains('.') || s.contains('=') || (s.contains('-') && s.endsWith("USD")))
        return s;
    s.remove(QRegularExpression("-(EQ|BE|BZ|SM|ST|BL|IL)$"));
    const QString ex = exchange.trimmed().toUpper();
    if (ex == "NSE" || ex == "NSE_EQ")
        return s + ".NS";
    if (ex == "BSE" || ex == "BSE_EQ")
        return s + ".BO";
    return s;
}

static Quote parseChartMeta(const QString& sym, const QJsonObject& root, QString* err) {
    Quote q;
    q.symbol = sym;
    const auto chart = root.value("chart").toObject();
    const auto results = chart.value("result").toArray();
    if (results.isEmpty()) {
        const auto e = chart.value("error").toObject();
        q.error = e.value("description").toString(e.value("code").toString("No data"));
        if (err)
            *err = q.error;
        return q;
    }
    const auto r0 = results.first().toObject();
    const auto m = r0.value("meta").toObject();
    q.name = m.value("longName").toString(m.value("shortName").toString(sym));
    q.currency = m.value("currency").toString();
    q.exchange = m.value("fullExchangeName").toString(m.value("exchangeName").toString());
    q.price = m.value("regularMarketPrice").toDouble();
    q.prevClose = m.value("chartPreviousClose").toDouble(m.value("previousClose").toDouble());
    // For a 5d/1d range chartPreviousClose is the close before the window; prefer the
    // second-to-last daily close when present.
    const auto closes =
        r0.value("indicators").toObject().value("quote").toArray().first().toObject().value("close").toArray();
    QVector<double> valid;
    for (const auto& c : closes)
        if (!c.isNull())
            valid << c.toDouble();
    if (valid.size() >= 2)
        q.prevClose = valid[valid.size() - 2];
    const auto qo = r0.value("indicators").toObject().value("quote").toArray().first().toObject();
    const auto opens = qo.value("open").toArray();
    for (int i = opens.size() - 1; i >= 0; --i)
        if (!opens[i].isNull()) {
            q.open = opens[i].toDouble();
            break;
        }
    const auto vols = qo.value("volume").toArray();
    double vsum = 0;
    int vn = 0;
    for (int i = vols.size() - 2; i >= 0 && vn < 20; --i)
        if (!vols[i].isNull() && vols[i].toDouble() > 0) {
            vsum += vols[i].toDouble();
            ++vn;
        }
    q.avgVolume = vn ? vsum / vn : 0;
    q.dayHigh = m.value("regularMarketDayHigh").toDouble();
    q.dayLow = m.value("regularMarketDayLow").toDouble();
    q.high52 = m.value("fiftyTwoWeekHigh").toDouble();
    q.low52 = m.value("fiftyTwoWeekLow").toDouble();
    q.volume = m.value("regularMarketVolume").toDouble();
    q.time = m.value("regularMarketTime").toVariant().toLongLong();
    q.valid = q.price > 0;
    if (!q.valid)
        q.error = "No price";
    return q;
}

void MarketData::quote(const QString& symbol, QObject* ctx, QuoteCb cb) {
    const QString sym = symbol.trimmed().toUpper();
    auto it = cache_.find(sym);
    if (it != cache_.end() && it->valid && QDateTime::currentSecsSinceEpoch() - it->fetchedAt < 30) {
        cb(*it);
        return;
    }
    QUrl url(kQ1 + "/v8/finance/chart/" + QUrl::toPercentEncoding(sym));
    QUrlQuery q;
    q.addQueryItem("range", "1mo"); // a month of daily bars: previous close, open and 20-day average volume
    q.addQueryItem("interval", "1d");
    url.setQuery(q);
    Http::get(url, {}, ctx, [this, sym, cb](const HttpReply& r) {
        Quote out;
        if (!r.ok && r.body.isEmpty()) {
            out.symbol = sym;
            out.error = r.error;
        } else {
            out = parseChartMeta(sym, r.json(), nullptr);
            if (out.valid) {
                out.fetchedAt = QDateTime::currentSecsSinceEpoch();
                cache_.insert(sym, out);
            }
        }
        cb(out);
    });
}

void MarketData::quotes(const QStringList& symbols, QObject* ctx, QuotesCb cb) {
    QStringList uniq;
    for (const auto& s : symbols)
        if (!s.isEmpty() && !uniq.contains(s.toUpper()))
            uniq << s.toUpper();
    if (uniq.isEmpty()) {
        cb({});
        return;
    }
    auto acc = QSharedPointer<QHash<QString, Quote>>::create();
    auto remaining = QSharedPointer<int>::create(uniq.size());
    for (const auto& s : uniq) {
        quote(s, ctx, [acc, remaining, cb, s](const Quote& q) {
            acc->insert(s, q);
            if (--(*remaining) == 0)
                cb(*acc);
        });
    }
}

void MarketData::history(const QString& symbol, const QString& range, QObject* ctx,
                         std::function<void(const Series&)> cb) {
    QString interval = "1d";
    if (range == "1d")
        interval = "5m";
    else if (range == "5d")
        interval = "30m";
    else if (range == "5y" || range == "max")
        interval = "1wk";
    QUrl url(kQ1 + "/v8/finance/chart/" + QUrl::toPercentEncoding(symbol.toUpper()));
    QUrlQuery q;
    q.addQueryItem("range", range);
    q.addQueryItem("interval", interval);
    q.addQueryItem("events", "div");
    url.setQuery(q);
    Http::get(url, {}, ctx, [cb](const HttpReply& r) {
        Series s;
        const auto res = r.json().value("chart").toObject().value("result").toArray();
        if (res.isEmpty()) {
            s.error = r.ok ? "No data for this symbol" : r.error;
            cb(s);
            return;
        }
        const auto r0 = res.first().toObject();
        s.currency = r0.value("meta").toObject().value("currency").toString();
        const auto ts = r0.value("timestamp").toArray();
        const auto qo = r0.value("indicators").toObject().value("quote").toArray().first().toObject();
        const auto closes = qo.value("close").toArray(), opens = qo.value("open").toArray(),
                   highs = qo.value("high").toArray(), lows = qo.value("low").toArray(), vols = qo.value("volume").toArray();
        auto at = [](const QJsonArray& a, int i) { return i < a.size() && !a[i].isNull() ? a[i].toDouble() : 0.0; };
        for (int i = 0; i < ts.size() && i < closes.size(); ++i) {
            if (closes[i].isNull())
                continue;
            s.t << ts[i].toVariant().toLongLong();
            s.close << closes[i].toDouble();
            s.open << at(opens, i);
            s.high << at(highs, i);
            s.low << at(lows, i);
            s.volume << at(vols, i);
        }
        const auto divs = r0.value("events").toObject().value("dividends").toObject();
        for (auto it = divs.begin(); it != divs.end(); ++it) {
            const auto d = it.value().toObject();
            s.dividends.push_back({d.value("date").toVariant().toLongLong(), d.value("amount").toDouble()});
        }
        std::sort(s.dividends.begin(), s.dividends.end());
        if (s.close.isEmpty())
            s.error = "No data for this range";
        cb(s);
    });
}

void MarketData::search(const QString& query, QObject* ctx,
                        std::function<void(const QVector<SearchHit>&, const QVector<NewsHit>&, const QString&)> cb) {
    QUrl url(kQ1 + "/v1/finance/search");
    QUrlQuery q;
    q.addQueryItem("q", query);
    q.addQueryItem("quotesCount", "10");
    q.addQueryItem("newsCount", "8");
    q.addQueryItem("enableFuzzyQuery", "true");
    url.setQuery(q);
    Http::get(url, {}, ctx, [cb](const HttpReply& r) {
        QVector<SearchHit> hits;
        QVector<NewsHit> news;
        const auto o = r.json();
        for (const auto& v : o.value("quotes").toArray()) {
            const auto h = v.toObject();
            if (!h.contains("symbol"))
                continue;
            hits.push_back({h.value("symbol").toString(), h.value("longname").toString(h.value("shortname").toString()),
                            h.value("exchDisp").toString(h.value("exchange").toString()),
                            h.value("typeDisp").toString(h.value("quoteType").toString())});
        }
        for (const auto& v : o.value("news").toArray()) {
            const auto n = v.toObject();
            news.push_back({n.value("title").toString(), n.value("link").toString(), n.value("publisher").toString(),
                            n.value("providerPublishTime").toVariant().toLongLong()});
        }
        cb(hits, news, r.ok ? QString() : r.error);
    });
}

void MarketData::withCrumb(QObject* ctx, std::function<void(const QString&)> cb) {
    if (!crumb_.isEmpty()) {
        cb(crumb_);
        return;
    }
    // Yahoo hands out a session cookie on fc.yahoo.com and a matching crumb.
    Http::get(QUrl("https://fc.yahoo.com/"), {}, ctx, [this, ctx, cb](const HttpReply&) {
        Http::get(QUrl(kQ1 + "/v1/test/getcrumb"), {}, ctx, [this, cb](const HttpReply& r) {
            if (r.ok && !r.body.isEmpty() && !r.body.startsWith('{') && !r.body.startsWith('<'))
                crumb_ = QString::fromUtf8(r.body).trimmed();
            cb(crumb_);
        });
    });
}

void MarketData::fundamentals(const QString& symbol, QObject* ctx,
                              std::function<void(const QJsonObject&, const QString&)> cb) {
    QPointer<QObject> guard(ctx);
    withCrumb(ctx, [this, symbol, ctx, cb](const QString& crumb) {
        QUrl url(kQ2 + "/v10/finance/quoteSummary/" + QUrl::toPercentEncoding(symbol.toUpper()));
        QUrlQuery q;
        q.addQueryItem("modules", "price,summaryDetail,defaultKeyStatistics,financialData,assetProfile,calendarEvents,"
                                   "majorHoldersBreakdown");
        if (!crumb.isEmpty())
            q.addQueryItem("crumb", crumb);
        url.setQuery(q);
        Http::get(url, {}, ctx, [this, cb](const HttpReply& r) {
            const auto res = r.json().value("quoteSummary").toObject().value("result").toArray();
            if (res.isEmpty()) {
                if (r.status == 401)
                    crumb_.clear();
                cb({}, r.ok ? "No company data" : r.apiError());
                return;
            }
            cb(res.first().toObject(), {});
        });
    });
}

void MarketData::financials(const QString& symbol, bool quarterly, QObject* ctx,
                            std::function<void(const QVector<FinPoint>&, const QString&)> cb) {
    const QString pre = quarterly ? "quarterly" : "annual";
    QUrl url(kQ2 + "/ws/fundamentals-timeseries/v1/finance/timeseries/" + QUrl::toPercentEncoding(symbol.toUpper()));
    QUrlQuery q;
    q.addQueryItem("type", QStringList{pre + "TotalRevenue", pre + "OperatingRevenue", pre + "NetIncome",
                                       pre + "NetIncomeCommonStockholders"}.join(','));
    q.addQueryItem("period1", QString::number(QDateTime::currentSecsSinceEpoch() - qint64(6) * 365 * 86400));
    q.addQueryItem("period2", QString::number(QDateTime::currentSecsSinceEpoch()));
    url.setQuery(q);
    Http::get(url, {}, ctx, [cb, pre](const HttpReply& r) {
        // type → date → value; then pick total revenue (else operating revenue) and net income
        // (else net income to common holders).
        QHash<QString, QMap<QDate, double>> byType;
        QMap<QDate, QString> currency;
        for (const auto& v : r.json().value("timeseries").toObject().value("result").toArray()) {
            const auto o = v.toObject();
            const QString type = o.value("meta").toObject().value("type").toArray().first().toString();
            for (const auto& e : o.value(type).toArray()) {
                if (!e.isObject())
                    continue;
                const auto eo = e.toObject();
                const QDate d = QDate::fromString(eo.value("asOfDate").toString(), Qt::ISODate);
                const auto rv = eo.value("reportedValue").toObject();
                if (!d.isValid() || !rv.contains("raw"))
                    continue;
                byType[type].insert(d, rv.value("raw").toDouble());
                if (!eo.value("currencyCode").toString().isEmpty())
                    currency.insert(d, eo.value("currencyCode").toString());
            }
        }
        auto pick = [&](const QString& a, const QString& b, const QDate& d, bool* ok) {
            for (const QString& t : {a, b})
                if (byType.value(t).contains(d)) {
                    *ok = true;
                    return byType.value(t).value(d);
                }
            *ok = false;
            return 0.0;
        };
        QSet<QDate> dates;
        for (const auto& m : byType)
            for (auto it = m.begin(); it != m.end(); ++it)
                dates.insert(it.key());
        QList<QDate> sorted(dates.begin(), dates.end());
        std::sort(sorted.begin(), sorted.end());
        QVector<FinPoint> out;
        for (const QDate& d : sorted) {
            bool okR = false, okP = false;
            FinPoint p;
            p.date = d;
            p.revenue = pick(pre + "TotalRevenue", pre + "OperatingRevenue", d, &okR);
            p.profit = pick(pre + "NetIncome", pre + "NetIncomeCommonStockholders", d, &okP);
            p.currency = currency.value(d);
            if (okR || okP)
                out << p;
        }
        cb(out, out.isEmpty() ? (r.ok ? QString("No results published") : r.error) : QString());
    });
}

void MarketData::peers(const QString& symbol, QObject* ctx, std::function<void(const QStringList&)> cb) {
    QUrl url(kQ2 + "/v6/finance/recommendationsbysymbol/" + QUrl::toPercentEncoding(symbol.toUpper()));
    Http::get(url, {}, ctx, [cb](const HttpReply& r) {
        QStringList out;
        const auto res = r.json().value("finance").toObject().value("result").toArray();
        if (!res.isEmpty())
            for (const auto& v : res.first().toObject().value("recommendedSymbols").toArray())
                out << v.toObject().value("symbol").toString();
        out.removeAll(QString());
        cb(out);
    });
}

void MarketData::quoteDetails(const QStringList& symbols, QObject* ctx,
                              std::function<void(const QHash<QString, QJsonObject>&)> cb) {
    if (symbols.isEmpty()) {
        cb({});
        return;
    }
    withCrumb(ctx, [this, symbols, ctx, cb](const QString& crumb) {
        QUrl url(kQ1 + "/v7/finance/quote");
        QUrlQuery q;
        q.addQueryItem("symbols", symbols.join(','));
        if (!crumb.isEmpty())
            q.addQueryItem("crumb", crumb);
        url.setQuery(q);
        Http::get(url, {}, ctx, [this, cb](const HttpReply& r) {
            if (r.status == 401)
                crumb_.clear();
            QHash<QString, QJsonObject> out;
            for (const auto& v : r.json().value("quoteResponse").toObject().value("result").toArray()) {
                const auto o = v.toObject();
                out.insert(o.value("symbol").toString().toUpper(), o);
            }
            cb(out);
        });
    });
}

QVector<DataSource> MarketData::optionalSources() {
    return {{"alphavantage", "Alpha Vantage", "Free key at alphavantage.co", "https://www.alphavantage.co/support/#api-key"},
            {"finnhub", "Finnhub", "Free key at finnhub.io", "https://finnhub.io/register"},
            {"polygon", "Polygon", "Key at polygon.io", "https://polygon.io/dashboard/signup"},
            {"tiingo", "Tiingo", "Free key at tiingo.com", "https://www.tiingo.com/account/api/token"},
            {"fred", "FRED", "Free key at fred.stlouisfed.org", "https://fred.stlouisfed.org/docs/api/api_key.html"}};
}

void MarketData::testFree(QObject* ctx, std::function<void(bool, QString)> cb) {
    quote("^NSEI", ctx, [cb](const Quote& q) {
        if (q.valid)
            cb(true, QString("Works · NIFTY 50 at %1 (delayed)").arg(q.price, 0, 'f', 2));
        else
            cb(false, "Free feed did not answer: " + q.error);
    });
}

void MarketData::testSource(const QString& id, const QString& key, QObject* ctx, std::function<void(bool, QString)> cb) {
    const QString k = QString::fromUtf8(QUrl::toPercentEncoding(key.trimmed()));
    QUrl url;
    Headers h;
    if (id == "alphavantage")
        url = QUrl("https://www.alphavantage.co/query?function=GLOBAL_QUOTE&symbol=IBM&apikey=" + k);
    else if (id == "finnhub")
        url = QUrl("https://finnhub.io/api/v1/quote?symbol=AAPL&token=" + k);
    else if (id == "polygon")
        url = QUrl("https://api.polygon.io/v2/aggs/ticker/AAPL/prev?apiKey=" + k);
    else if (id == "tiingo") {
        url = QUrl("https://api.tiingo.com/api/test");
        h.insert("Authorization", "Token " + key.trimmed());
    } else if (id == "fred")
        url = QUrl("https://api.stlouisfed.org/fred/series?series_id=GDP&file_type=json&api_key=" + k);
    else {
        cb(false, "Unknown source");
        return;
    }
    Http::get(url, h, ctx, [id, cb](const HttpReply& r) {
        const auto o = r.json();
        if (!r.ok) {
            cb(false, "Key rejected: " + r.apiError());
            return;
        }
        if (id == "alphavantage") {
            if (o.contains("Global Quote") && !o.value("Global Quote").toObject().isEmpty())
                cb(true, "Works · IBM quote received");
            else
                cb(false, o.value("Note").toString(o.value("Information").toString(o.value("Error Message").toString("Key rejected"))));
        } else if (id == "finnhub") {
            cb(o.value("c").toDouble() > 0, o.value("c").toDouble() > 0 ? "Works · AAPL quote received" : "Key rejected");
        } else if (id == "polygon") {
            const bool ok = o.value("status").toString() == "OK" || o.value("resultsCount").toInt() > 0;
            cb(ok, ok ? "Works · AAPL previous close received" : o.value("error").toString("Key rejected"));
        } else if (id == "tiingo") {
            cb(true, "Works · " + o.value("message").toString("key accepted"));
        } else {
            const bool ok = o.contains("seriess");
            cb(ok, ok ? "Works · FRED series received" : o.value("error_message").toString("Key rejected"));
        }
    });
}

} // namespace tickora
