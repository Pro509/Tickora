// Tickora — AGPL-3.0. Plain settings (no secrets: those live in SecretStore).
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSettings>
#include <QStringList>

namespace tickora {

class AppSettings : public QObject {
    Q_OBJECT
  public:
    static AppSettings& instance();

    QVariant value(const QString& key, const QVariant& def = {}) const;
    void setValue(const QString& key, const QVariant& v);
    void remove(const QString& key);

    bool flag(const QString& key, bool def) const { return value(key, def).toBool(); }
    QString str(const QString& key, const QString& def = {}) const { return value(key, def).toString(); }

    QJsonArray jsonArray(const QString& key) const;
    void setJsonArray(const QString& key, const QJsonArray& a);

    /// Directory for Tickora's own data files (portfolio, watchlist, caches).
    static QString dataDir();
    /// Deletes every setting and data file (keys are removed via SecretStore).
    void wipeAll();

  signals:
    void changed(const QString& key);

  private:
    AppSettings();
    mutable QSettings s_;
};

namespace keys {
inline constexpr auto kDefaultProvider = "ai/default_provider";
inline constexpr auto kDefaultModel = "ai/default_model";
inline constexpr auto kSeeHoldings = "ai/see_holdings";
inline constexpr auto kSeeWatchlist = "ai/see_watchlist";
inline constexpr auto kSeeTransactions = "ai/see_transactions";
inline constexpr auto kCustomLocalUrl = "ai/custom_local_url";
inline constexpr auto kNewsPresets = "news/presets";
inline constexpr auto kNewsCustom = "news/custom";
inline constexpr auto kMcpServers = "mcp/servers";
inline constexpr auto kTheme = "appearance/theme";
inline constexpr auto kTextSize = "appearance/text_size";
inline constexpr auto kNumberFormat = "appearance/number_format";
inline constexpr auto kFirstRunDone = "app/first_run_done";
inline constexpr auto kPinSet = "privacy/pin_set";
} // namespace keys

} // namespace tickora
