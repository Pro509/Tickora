// Tickora — AGPL-3.0. Company facts used for allocation and risk (sector, market cap, dividend
// yield, type), fetched once per symbol and kept for a week in the app data folder.
#pragma once
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <functional>

namespace tickora {

struct Profile {
    QString sector, industry, quoteType, currency;
    double marketCap = 0, dividendYield = 0; // yield as a fraction
    qint64 fetchedAt = 0;
    bool valid() const { return fetchedAt > 0; }
};

class Profiles : public QObject {
    Q_OBJECT
  public:
    static Profiles& instance();
    Profile get(const QString& yahooSymbol) const { return map_.value(yahooSymbol.toUpper()); }
    /// Fetches any symbol not seen in the last week; cb runs once all have answered.
    void ensure(const QStringList& symbols, QObject* ctx, std::function<void()> cb);
    /// SEBI-style size bucket from market cap in rupees (approximate cut-offs).
    static QString capBucket(double marketCapInr);

  signals:
    void updated();

  private:
    Profiles();
    void save() const;
    QHash<QString, Profile> map_;
};

} // namespace tickora
