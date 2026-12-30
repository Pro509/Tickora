// Tickora — AGPL-3.0. Read-only broker connectors: sign in and import holdings.
// There is deliberately no order, position-change or fund-transfer code here.
// Endpoints follow FinceptTerminal's adapters (fincept-qt/src/trading/brokers).
#pragma once
#include "data/Portfolio.h"

#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <functional>
#include <memory>

namespace tickora {

struct BrokerField {
    QString key, label;
    bool secret = false;
    QString placeholder;
};

class BrokerConnector : public QObject {
    Q_OBJECT
  public:
    using DoneCb = std::function<void(bool ok, const QString& message)>;
    using HoldingsCb = std::function<void(const QVector<Holding>&, const QString& error)>;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual QVector<BrokerField> fields() const = 0;
    /// One line telling the user where the details come from.
    virtual QString help() const = 0;
    virtual QString helpUrl() const = 0;
    virtual bool usesBrowser() const { return false; }

    /// Starts sign-in. Browser brokers open the broker's own page and wait for the redirect.
    virtual void signIn(DoneCb cb) = 0;
    virtual void fetchHoldings(HoldingsCb cb) = 0;

    QString field(const QString& key) const;
    void setField(const QString& key, const QString& value);
    bool configured() const;
    /// True while today's session token is held (Indian broker sessions end daily).
    bool sessionActive() const;
    QString clientLabel() const;
    QString lastSync() const;
    void forget();

  protected:
    void storeSession(const QString& token, const QString& clientId = {});
    QString token() const;
    void markSynced();
};

/// Receives the broker's redirect on http://127.0.0.1:5010/callback.
class LoopbackReceiver : public QObject {
    Q_OBJECT
  public:
    static constexpr int kPort = 5010;
    static QString redirectUrl() { return QStringLiteral("http://127.0.0.1:5010/callback"); }
    explicit LoopbackReceiver(QObject* parent = nullptr);
    bool listen(QString* error);
  signals:
    void received(const QMap<QString, QString>& params);

  private:
    QTcpServer server_;
};

class Brokers {
  public:
    static const QVector<BrokerConnector*>& all();
    static BrokerConnector* byId(const QString& id);
    /// Shown everywhere a broker is mentioned.
    static QString readOnlyNotice() { return QStringLiteral("Tickora only reads your holdings. It never places orders."); }
};

} // namespace tickora
