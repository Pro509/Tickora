// Tickora — AGPL-3.0. Market data: free delayed feed (Yahoo Finance public
// endpoints, as FinceptTerminal's yfinance fetchers use) plus optional keys.
#pragma once
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QVector>
#include <functional>

namespace tickora {

struct Quote {
    QString symbol;
    QString name;
    QString currency;
    QString exchange;
    double price = 0;
    double prevClose = 0;
    double dayHigh = 0, dayLow = 0, high52 = 0, low52 = 0;
    double volume = 0;
    double open = 0;      // today's open
    double avgVolume = 0; // average daily volume over the previous 20 sessions
    qint64 time = 0;
    qint64 fetchedAt = 0;
    bool valid = false;
    QString error;
    double change() const { return prevClose > 0 ? price - prevClose : 0; }
    double changePct() const { return prevClose > 0 ? (price - prevClose) / prevClose * 100.0 : 0; }
};

struct Series {
    QVector<qint64> t; // unix seconds
    QVector<double> close;
    QVector<double> open, high, low, volume; // same length as close (0 where the feed had none)
    QVector<QPair<qint64, double>> dividends; // ex-date, amount per share
    QString currency;
    QString error;
};

struct SearchHit {
    QString symbol, name, exchange, type;
};

struct NewsHit {
    QString title, link, publisher;
    qint64 time = 0;
};

struct DataSource {
    QString id;      // "alphavantage"
    QString name;    // "Alpha Vantage"
    QString keyHint; // where to get a key
    QString docsUrl;
};

class MarketData : public QObject {
    Q_OBJECT
  public:
    static MarketData& instance();

    using QuoteCb = std::function<void(const Quote&)>;
    using QuotesCb = std::function<void(const QHash<QString, Quote>&)>;

    void quote(const QString& symbol, QObject* ctx, QuoteCb cb);
    void quotes(const QStringList& symbols, QObject* ctx, QuotesCb cb);
    /// range: 1d 5d 1mo 6mo 1y 5y max
    void history(const QString& symbol, const QString& range, QObject* ctx, std::function<void(const Series&)> cb);
    void search(const QString& query, QObject* ctx,
                std::function<void(const QVector<SearchHit>&, const QVector<NewsHit>&, const QString& err)> cb);
    /// Company profile + key statistics (needs a Yahoo session crumb; fetched on demand).
    void fundamentals(const QString& symbol, QObject* ctx, std::function<void(const QJsonObject&, const QString&)> cb);

    /// Quarterly or annual revenue and net profit (Yahoo fundamentals time series), oldest first.
    struct FinPoint {
        QDate date;
        double revenue = 0, profit = 0;
        QString currency; // the company's reporting currency, e.g. INR or USD
    };
    void financials(const QString& symbol, bool quarterly, QObject* ctx,
                    std::function<void(const QVector<FinPoint>&, const QString& err)> cb);
    /// Similar companies (Yahoo "people also watch").
    void peers(const QString& symbol, QObject* ctx, std::function<void(const QStringList&)> cb);
    /// Quote details (P/E, market cap, 52-week change, …) for several symbols in one request.
    void quoteDetails(const QStringList& symbols, QObject* ctx, std::function<void(const QHash<QString, QJsonObject>&)> cb);

    static QVector<DataSource> optionalSources();
    /// Checks a key for an optional source; reply is a plain sentence.
    void testSource(const QString& id, const QString& key, QObject* ctx, std::function<void(bool, QString)> cb);
    /// Checks that the free feed answers.
    void testFree(QObject* ctx, std::function<void(bool, QString)> cb);

    /// NSE "INFY" -> "INFY.NS", BSE -> ".BO"; strips broker suffixes such as "-EQ".
    static QString yahooSymbol(const QString& symbol, const QString& exchange);

  private:
    MarketData() = default;
    void withCrumb(QObject* ctx, std::function<void(const QString&)> cb);
    QHash<QString, Quote> cache_;
    QString crumb_;
};

/// Index strip used in the header and on Home.
struct IndexDef {
    QString symbol, label;
};
QVector<IndexDef> headerIndices();
QVector<IndexDef> marketOverview();

} // namespace tickora
