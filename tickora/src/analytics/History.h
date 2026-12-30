// Tickora — AGPL-3.0. Price history of the current holdings and NIFTY 50, lined up by day.
// "Portfolio value" here means today's holdings valued at past prices (no trade history needed).
#pragma once
#include <QHash>
#include <QObject>
#include <QVector>
#include <functional>

namespace tickora {

struct PortfolioSeries {
    QVector<qint64> t;
    QVector<double> value;                  // Σ quantity × price, per day
    QVector<double> bench;                  // NIFTY 50 close, per day
    QHash<QString, QVector<double>> prices; // per Yahoo symbol, per day (back-filled before listing)
    QString error;
    bool ok() const { return value.size() >= 2; }
};

class History : public QObject {
    Q_OBJECT
  public:
    static History& instance();
    /// range: 1mo 6mo ytd 1y 5y. Cached for ten minutes per range and set of holdings.
    void load(const QString& range, QObject* ctx, std::function<void(const PortfolioSeries&)> cb);
    /// The cached series for this range if it is fresh and matches today's holdings, else nullptr.
    const PortfolioSeries* peek(const QString& range) const;
    static QString benchmark() { return "^NSEI"; }
    /// XIRR from imported trade history plus today's value of those holdings; NaN without trades.
    static double xirr();

  private:
    History() = default;
    static QString holdingsKey();
    struct Entry {
        qint64 at = 0;
        QString key;
        PortfolioSeries s;
    };
    QHash<QString, Entry> cache_;
};

} // namespace tickora
