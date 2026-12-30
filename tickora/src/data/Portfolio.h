// Tickora — AGPL-3.0. Holdings, watchlist and (optional) transactions, stored
// as JSON files in the app data folder. Read-only views of a user's accounts.
#pragma once
#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QVector>

namespace tickora {

struct Holding {
    QString symbol;    // as the broker / file names it, e.g. INFY
    QString exchange;  // NSE, BSE, NASDAQ, ...
    QString yahoo;     // quote symbol, e.g. INFY.NS
    QString name;
    QString source;    // broker id, "csv" or "manual"
    QString currency = "INR";
    double qty = 0, avg = 0, ltp = 0, prevClose = 0;

    double invested() const { return qty * avg; }
    double value() const { return qty * (ltp > 0 ? ltp : avg); }
    double pnl() const { return ltp > 0 ? value() - invested() : 0; }
    double pnlPct() const { return invested() > 0 && ltp > 0 ? pnl() / invested() * 100.0 : 0; }
    double dayChange() const { return prevClose > 0 && ltp > 0 ? qty * (ltp - prevClose) : 0; }

    QJsonObject toJson() const;
    static Holding fromJson(const QJsonObject& o);
};

struct Transaction {
    QDate date;
    QString symbol, side; // BUY / SELL
    double qty = 0, price = 0;
    QString source;
};

struct PortfolioTotals {
    double invested = 0, value = 0, pnl = 0, day = 0;
    double pnlPct() const { return invested > 0 ? pnl / invested * 100.0 : 0; }
    double dayPct() const { return value - day > 0 ? day / (value - day) * 100.0 : 0; }
};

struct CsvImportResult {
    QVector<Holding> holdings;
    QVector<Transaction> transactions;
    QString error;   // empty when ok
    QString summary; // "Imported 14 holdings"
    // What the parser understood, for the import preview.
    QStringList header;              // the file's own column names
    QStringList sample;              // the first data row
    QMap<QString, int> columns;      // "Symbol", "Quantity", "Average price", "Exchange", "Side", "Date" → column
    int rows = 0;                    // data rows read
};

class Portfolio : public QObject {
    Q_OBJECT
  public:
    static Portfolio& instance();

    const QVector<Holding>& holdings() const { return holdings_; }
    PortfolioTotals totals() const;
    /// Replaces every holding that came from `source` with `list`.
    void replaceSource(const QString& source, const QVector<Holding>& list);
    void addManual(const Holding& h);
    void removeAt(int index);
    void clear();
    QStringList sources() const;

    const QVector<Transaction>& transactions() const { return tx_; }
    void addTransactions(const QVector<Transaction>& t);

    QStringList watchlist() const { return watch_; }
    void addWatch(const QString& yahooSymbol);
    void removeWatch(const QString& yahooSymbol);

    /// Refreshes prices of every holding from the market data feed.
    void refreshPrices();

    /// Broker holdings CSV, a tradebook CSV, or any CSV with symbol / quantity / average price columns.
    static CsvImportResult parseCsv(const QByteArray& data, const QString& source = "csv");

    QJsonArray holdingsJson() const;
    QJsonArray watchlistJson() const;
    QJsonArray transactionsJson() const;

  signals:
    void changed();
    void pricesUpdated();

  private:
    Portfolio();
    void load();
    void save() const;
    QVector<Holding> holdings_;
    QVector<Transaction> tx_;
    QStringList watch_;
};

} // namespace tickora
