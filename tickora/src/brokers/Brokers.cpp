// Tickora — AGPL-3.0
#include "brokers/Brokers.h"

#include "core/AppSettings.h"
#include "core/Http.h"
#include "core/SecretStore.h"
#include "core/Totp.h"
#include "data/MarketData.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonArray>
#include <QTcpSocket>
#include <QTimeZone>
#include <QTimer>
#include <QUrlQuery>

namespace tickora {

// ── Common ───────────────────────────────────────────────────────────────────

static QString istToday() {
    return QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone("Asia/Kolkata")).date().toString(Qt::ISODate);
}

QString BrokerConnector::field(const QString& key) const { return SecretStore::get("broker/" + id() + "/" + key); }
void BrokerConnector::setField(const QString& key, const QString& value) {
    SecretStore::set("broker/" + id() + "/" + key, value.trimmed());
}
bool BrokerConnector::configured() const {
    for (const auto& f : fields())
        if (field(f.key).isEmpty())
            return false;
    return true;
}
QString BrokerConnector::token() const { return SecretStore::get("broker/" + id() + "/session"); }
bool BrokerConnector::sessionActive() const {
    return !token().isEmpty() && AppSettings::instance().str("broker/" + id() + "/session_day") == istToday();
}
void BrokerConnector::storeSession(const QString& t, const QString& clientId) {
    SecretStore::set("broker/" + id() + "/session", t);
    AppSettings::instance().setValue("broker/" + id() + "/session_day", istToday());
    if (!clientId.isEmpty())
        AppSettings::instance().setValue("broker/" + id() + "/client", clientId);
}
QString BrokerConnector::clientLabel() const { return AppSettings::instance().str("broker/" + id() + "/client", "—"); }
QString BrokerConnector::lastSync() const { return AppSettings::instance().str("broker/" + id() + "/last_sync"); }
void BrokerConnector::markSynced() {
    AppSettings::instance().setValue("broker/" + id() + "/last_sync", QDateTime::currentDateTime().toString(Qt::ISODate));
}
void BrokerConnector::forget() {
    for (const auto& f : fields())
        SecretStore::remove("broker/" + id() + "/" + f.key);
    SecretStore::remove("broker/" + id() + "/session");
    for (const char* k : {"session_day", "client", "last_sync"})
        AppSettings::instance().remove("broker/" + id() + "/" + k);
    Portfolio::instance().replaceSource(id(), {});
}

LoopbackReceiver::LoopbackReceiver(QObject* parent) : QObject(parent) {
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        while (auto* sock = server_.nextPendingConnection()) {
            connect(sock, &QTcpSocket::readyRead, sock, [this, sock] {
                const QByteArray req = sock->readAll();
                const QByteArray line = req.left(req.indexOf("\r\n"));
                const QList<QByteArray> parts = line.split(' ');
                QMap<QString, QString> params;
                if (parts.size() >= 2) {
                    const QUrl u("http://127.0.0.1" + QString::fromUtf8(parts[1]));
                    for (const auto& item : QUrlQuery(u).queryItems(QUrl::FullyDecoded))
                        params.insert(item.first, item.second);
                }
                const QByteArray html =
                    "<html><body style='background:#000;color:#e8e8e8;font-family:monospace;padding:40px'>"
                    "<h2 style='color:#f5a623'>TICKORA</h2><p>Signed in. You can close this tab and go back to "
                    "Tickora.</p></body></html>";
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n"
                            "Content-Length: " +
                            QByteArray::number(html.size()) + "\r\n\r\n" + html);
                sock->disconnectFromHost();
                sock->deleteLater();
                if (!params.isEmpty())
                    emit received(params);
            });
        }
    });
}

bool LoopbackReceiver::listen(QString* error) {
    if (server_.listen(QHostAddress::LocalHost, kPort))
        return true;
    if (error)
        *error = "Port 5010 is busy: " + server_.errorString();
    return false;
}

/// Opens the broker's login page and waits (up to 5 minutes) for the redirect.
static void browserLogin(BrokerConnector* self, const QUrl& loginUrl, const QString& paramName,
                         std::function<void(const QString& code)> onCode, BrokerConnector::DoneCb cb) {
    auto* rx = new LoopbackReceiver(self);
    QString err;
    if (!rx->listen(&err)) {
        rx->deleteLater();
        cb(false, err);
        return;
    }
    auto* timer = new QTimer(rx);
    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, rx, [rx, cb] {
        rx->deleteLater();
        cb(false, "Sign-in timed out. Press SIGN IN to try again.");
    });
    timer->start(5 * 60 * 1000);
    QObject::connect(rx, &LoopbackReceiver::received, rx, [rx, paramName, onCode, cb](const QMap<QString, QString>& p) {
        rx->deleteLater();
        const QString code = p.value(paramName);
        if (code.isEmpty()) {
            cb(false, "The broker did not return a sign-in code (" + p.value("status", p.value("error", "cancelled")) + ")");
            return;
        }
        onCode(code);
    });
    QDesktopServices::openUrl(loginUrl);
}

static QVector<Holding> withYahoo(QVector<Holding> list) {
    for (auto& h : list)
        if (h.yahoo.isEmpty())
            h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
    return list;
}

// ── Zerodha (Kite Connect) ───────────────────────────────────────────────────

class ZerodhaConnector : public BrokerConnector {
  public:
    QString id() const override { return "zerodha"; }
    QString name() const override { return "Zerodha"; }
    QVector<BrokerField> fields() const override {
        return {{"api_key", "API KEY", false, "Kite Connect API key"}, {"api_secret", "API SECRET", true, "API secret"}};
    }
    QString help() const override {
        return "Create a Kite Connect app and set its redirect URL to " + LoopbackReceiver::redirectUrl();
    }
    QString helpUrl() const override { return "https://developers.kite.trade/apps"; }
    bool usesBrowser() const override { return true; }

    void signIn(DoneCb cb) override {
        const QString key = field("api_key"), secret = field("api_secret");
        if (key.isEmpty() || secret.isEmpty()) {
            cb(false, "Enter the API key and secret first");
            return;
        }
        browserLogin(this, QUrl("https://kite.zerodha.com/connect/login?v=3&api_key=" + key), "request_token",
                     [this, key, secret, cb](const QString& rt) {
                         const QString checksum =
                             QCryptographicHash::hash((key + rt + secret).toUtf8(), QCryptographicHash::Sha256).toHex();
                         Http::postForm(QUrl("https://api.kite.trade/session/token"),
                                        {{"api_key", key}, {"request_token", rt}, {"checksum", checksum}},
                                        {{"X-Kite-Version", "3"}}, this, [this, cb](const HttpReply& r) {
                                            const auto d = r.json().value("data").toObject();
                                            if (!r.ok || d.value("access_token").toString().isEmpty()) {
                                                cb(false, "Zerodha refused the sign-in: " + r.apiError());
                                                return;
                                            }
                                            storeSession(d.value("access_token").toString(),
                                                         d.value("user_id").toString());
                                            cb(true, "Signed in as " + d.value("user_id").toString());
                                        });
                     },
                     cb);
    }

    void fetchHoldings(HoldingsCb cb) override {
        Http::get(QUrl("https://api.kite.trade/portfolio/holdings"),
                  {{"X-Kite-Version", "3"}, {"Authorization", "token " + field("api_key") + ":" + token()}}, this,
                  [this, cb](const HttpReply& r) {
                      if (!r.ok) {
                          cb({}, r.status == 403 ? "Session ended. Sign in again." : r.apiError());
                          return;
                      }
                      QVector<Holding> out;
                      for (const auto& v : r.json().value("data").toArray()) {
                          const auto h = v.toObject();
                          Holding x;
                          x.symbol = h.value("tradingsymbol").toString();
                          x.exchange = h.value("exchange").toString();
                          x.qty = h.value("quantity").toDouble() + h.value("t1_quantity").toDouble();
                          x.avg = h.value("average_price").toDouble();
                          x.ltp = h.value("last_price").toDouble();
                          x.prevClose = h.value("close_price").toDouble();
                          if (x.qty > 0)
                              out << x;
                      }
                      markSynced();
                      cb(withYahoo(out), {});
                  });
    }
};

// ── Upstox ───────────────────────────────────────────────────────────────────

class UpstoxConnector : public BrokerConnector {
  public:
    QString id() const override { return "upstox"; }
    QString name() const override { return "Upstox"; }
    QVector<BrokerField> fields() const override {
        return {{"api_key", "API KEY", false, "Upstox app API key"}, {"api_secret", "API SECRET", true, "API secret"}};
    }
    QString help() const override {
        return "Create an app in the Upstox developer portal with redirect URL " + LoopbackReceiver::redirectUrl();
    }
    QString helpUrl() const override { return "https://account.upstox.com/developer/apps"; }
    bool usesBrowser() const override { return true; }

    void signIn(DoneCb cb) override {
        const QString key = field("api_key"), secret = field("api_secret");
        if (key.isEmpty() || secret.isEmpty()) {
            cb(false, "Enter the API key and secret first");
            return;
        }
        QUrl login("https://api.upstox.com/v2/login/authorization/dialog");
        QUrlQuery q;
        q.addQueryItem("response_type", "code");
        q.addQueryItem("client_id", key);
        q.addQueryItem("redirect_uri", LoopbackReceiver::redirectUrl());
        login.setQuery(q);
        browserLogin(this, login, "code",
                     [this, key, secret, cb](const QString& code) {
                         Http::postForm(QUrl("https://api.upstox.com/v2/login/authorization/token"),
                                        {{"code", code},
                                         {"client_id", key},
                                         {"client_secret", secret},
                                         {"redirect_uri", LoopbackReceiver::redirectUrl()},
                                         {"grant_type", "authorization_code"}},
                                        {{"Accept", "application/json"}}, this, [this, cb](const HttpReply& r) {
                                            const auto o = r.json();
                                            if (!r.ok || o.value("access_token").toString().isEmpty()) {
                                                cb(false, "Upstox refused the sign-in: " + r.apiError());
                                                return;
                                            }
                                            storeSession(o.value("access_token").toString(),
                                                         o.value("user_id").toString());
                                            cb(true, "Signed in as " + o.value("user_id").toString());
                                        });
                     },
                     cb);
    }

    void fetchHoldings(HoldingsCb cb) override {
        Http::get(QUrl("https://api.upstox.com/v2/portfolio/long-term-holdings"),
                  {{"Authorization", "Bearer " + token()}, {"Accept", "application/json"}}, this,
                  [this, cb](const HttpReply& r) {
                      if (!r.ok) {
                          cb({}, r.status == 401 ? "Session ended. Sign in again." : r.apiError());
                          return;
                      }
                      QVector<Holding> out;
                      for (const auto& v : r.json().value("data").toArray()) {
                          const auto h = v.toObject();
                          Holding x;
                          x.symbol = h.value("tradingsymbol").toString();
                          x.exchange = h.value("exchange").toString().section('_', 0, 0);
                          x.name = h.value("company_name").toString();
                          x.qty = h.value("quantity").toDouble();
                          x.avg = h.value("average_price").toDouble();
                          x.ltp = h.value("last_price").toDouble();
                          x.prevClose = h.value("close_price").toDouble();
                          if (x.qty > 0)
                              out << x;
                      }
                      markSynced();
                      cb(withYahoo(out), {});
                  });
    }
};

// ── Dhan (access token from web.dhan.co) ─────────────────────────────────────

class DhanConnector : public BrokerConnector {
  public:
    QString id() const override { return "dhan"; }
    QString name() const override { return "Dhan"; }
    QVector<BrokerField> fields() const override {
        return {{"client_id", "CLIENT ID", false, "Dhan client ID"},
                {"access_token", "ACCESS TOKEN", true, "Token from Dhan web, Profile → DhanHQ APIs"}};
    }
    QString help() const override { return "Generate an access token on web.dhan.co under DhanHQ Trading APIs."; }
    QString helpUrl() const override { return "https://web.dhan.co"; }
    Headers headers() const {
        return {{"access-token", field("access_token")}, {"client-id", field("client_id")}, {"Accept", "application/json"}};
    }
    void signIn(DoneCb cb) override {
        if (!configured()) {
            cb(false, "Enter the client ID and access token first");
            return;
        }
        Http::get(QUrl("https://api.dhan.co/v2/profile"), headers(), this, [this, cb](const HttpReply& r) {
            if (!r.ok) {
                cb(false, "Dhan refused the token: " + r.apiError());
                return;
            }
            storeSession(field("access_token"), field("client_id"));
            cb(true, "Token works for client " + field("client_id"));
        });
    }
    void fetchHoldings(HoldingsCb cb) override {
        Http::get(QUrl("https://api.dhan.co/v2/holdings"), headers(), this, [this, cb](const HttpReply& r) {
            if (!r.ok) {
                if (r.body.contains("No holdings")) {
                    markSynced();
                    cb({}, {});
                } else
                    cb({}, r.status == 401 ? "Token expired. Paste a new one." : r.apiError());
                return;
            }
            QVector<Holding> out;
            for (const auto& v : r.jsonArray()) {
                const auto h = v.toObject();
                Holding x;
                x.symbol = h.value("tradingSymbol").toString();
                x.exchange = h.value("exchange").toString() == "BSE" ? "BSE" : "NSE";
                x.qty = h.value("totalQty").toDouble();
                x.avg = h.value("avgCostPrice").toDouble();
                if (x.qty > 0)
                    out << x;
            }
            markSynced();
            cb(withYahoo(out), {});
        });
    }
};

// ── Groww (API key + secret, checksum flow) ──────────────────────────────────

class GrowwConnector : public BrokerConnector {
  public:
    QString id() const override { return "groww"; }
    QString name() const override { return "Groww"; }
    QVector<BrokerField> fields() const override {
        return {{"api_key", "API KEY", true, "Groww trading API key"}, {"api_secret", "API SECRET", true, "API secret"}};
    }
    QString help() const override { return "Create an API key and secret in Groww under Trading APIs."; }
    QString helpUrl() const override { return "https://groww.in/trade-api"; }
    void signIn(DoneCb cb) override {
        if (!configured()) {
            cb(false, "Enter the API key and secret first");
            return;
        }
        const QString ts = QString::number(QDateTime::currentSecsSinceEpoch());
        const QString checksum =
            QCryptographicHash::hash((field("api_secret") + ts).toUtf8(), QCryptographicHash::Sha256).toHex();
        Http::postJson(QUrl("https://api.groww.in/v1/token/api/access"),
                       {{"key_type", "approval"}, {"checksum", checksum}, {"timestamp", ts}},
                       {{"Authorization", "Bearer " + field("api_key")}}, this, [this, cb](const HttpReply& r) {
                           const QString t = r.json().value("token").toString();
                           if (!r.ok || t.isEmpty()) {
                               cb(false, "Groww refused the sign-in: " + r.apiError());
                               return;
                           }
                           storeSession(t, "Groww account");
                           cb(true, "Signed in");
                       }, 20000);
    }
    void fetchHoldings(HoldingsCb cb) override {
        Http::get(QUrl("https://api.groww.in/v1/holdings/user"),
                  {{"Authorization", "Bearer " + token()}, {"Accept", "application/json"}, {"X-API-VERSION", "1.0"}},
                  this, [this, cb](const HttpReply& r) {
                      if (!r.ok) {
                          cb({}, r.status == 401 ? "Session ended. Sign in again." : r.apiError());
                          return;
                      }
                      QVector<Holding> out;
                      for (const auto& v : r.json().value("payload").toObject().value("holdings").toArray()) {
                          const auto h = v.toObject();
                          Holding x;
                          x.symbol = h.value("trading_symbol").toString();
                          x.exchange = h.value("exchange").toString("NSE");
                          x.qty = h.value("quantity").toDouble();
                          x.avg = h.value("average_price").toDouble();
                          if (x.qty > 0)
                              out << x;
                      }
                      markSynced();
                      cb(withYahoo(out), {});
                  });
    }
};

// ── Angel One (SmartAPI: API key + client code + MPIN + TOTP) ────────────────

class AngelOneConnector : public BrokerConnector {
  public:
    QString id() const override { return "angelone"; }
    QString name() const override { return "Angel One"; }
    QVector<BrokerField> fields() const override {
        return {{"api_key", "API KEY", true, "SmartAPI key"},
                {"client_code", "CLIENT CODE", false, "Angel One login ID"},
                {"mpin", "MPIN", true, "4-digit MPIN"},
                {"totp_secret", "TOTP SECRET", true, "Base32 secret from Enable TOTP"}};
    }
    QString help() const override { return "Create a SmartAPI app and enable TOTP on smartapi.angelbroking.com."; }
    QString helpUrl() const override { return "https://smartapi.angelbroking.com/"; }
    Headers base() const {
        return {{"X-PrivateKey", field("api_key")}, {"X-UserType", "USER"},        {"X-SourceID", "WEB"},
                {"X-ClientLocalIP", "127.0.0.1"},  {"X-ClientPublicIP", "127.0.0.1"}, {"X-MACAddress", "00:00:00:00:00:00"},
                {"Accept", "application/json"}};
    }
    void signIn(DoneCb cb) override {
        if (!configured()) {
            cb(false, "Enter all four details first");
            return;
        }
        const auto code = crypto::generate_totp(field("totp_secret"), QDateTime::currentSecsSinceEpoch(),
                                                crypto::Base32Mode::SkipInvalid);
        if (code.code.isEmpty()) {
            cb(false, "TOTP secret is not valid: " + code.error);
            return;
        }
        Http::postJson(QUrl("https://apiconnect.angelone.in/rest/auth/angelbroking/user/v1/loginByPassword"),
                       {{"clientcode", field("client_code")}, {"password", field("mpin")}, {"totp", code.code}}, base(),
                       this, [this, cb](const HttpReply& r) {
                           const auto o = r.json();
                           const QString jwt = o.value("data").toObject().value("jwtToken").toString();
                           if (!r.ok || !o.value("status").toBool() || jwt.isEmpty()) {
                               cb(false, "Angel One refused the sign-in: " + r.apiError());
                               return;
                           }
                           storeSession(jwt, field("client_code"));
                           cb(true, "Signed in as " + field("client_code"));
                       }, 20000);
    }
    void fetchHoldings(HoldingsCb cb) override {
        Headers h = base();
        h.insert("Authorization", "Bearer " + token());
        Http::get(QUrl("https://apiconnect.angelone.in/rest/secure/angelbroking/portfolio/v1/getAllHolding"), h, this,
                  [this, cb](const HttpReply& r) {
                      const auto o = r.json();
                      if (!r.ok || !o.value("status").toBool()) {
                          cb({}, r.status == 401 ? "Session ended. Sign in again." : r.apiError());
                          return;
                      }
                      auto num = [](const QJsonValue& v) { return v.isString() ? v.toString().toDouble() : v.toDouble(); };
                      QVector<Holding> out;
                      for (const auto& v : o.value("data").toObject().value("holdings").toArray()) {
                          const auto x0 = v.toObject();
                          Holding x;
                          x.symbol = x0.value("tradingsymbol").toString();
                          x.exchange = x0.value("exchange").toString();
                          x.qty = num(x0.value("quantity"));
                          x.avg = num(x0.value("averageprice"));
                          x.ltp = num(x0.value("ltp"));
                          x.prevClose = num(x0.value("close"));
                          if (x.qty > 0)
                              out << x;
                      }
                      markSynced();
                      cb(withYahoo(out), {});
                  });
    }
};

const QVector<BrokerConnector*>& Brokers::all() {
    static QVector<BrokerConnector*> list = {new ZerodhaConnector, new UpstoxConnector, new GrowwConnector,
                                             new AngelOneConnector, new DhanConnector};
    return list;
}

BrokerConnector* Brokers::byId(const QString& id) {
    for (auto* b : all())
        if (b->id() == id)
            return b;
    return nullptr;
}

} // namespace tickora
