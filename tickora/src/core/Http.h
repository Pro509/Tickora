// Tickora — AGPL-3.0. Small async HTTP helper on one QNetworkAccessManager.
#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <functional>

class QNetworkAccessManager;

namespace tickora {

struct HttpReply {
    bool ok = false;      // transport ok and 2xx
    int status = 0;       // HTTP status, 0 if none
    QByteArray body;
    QString error;        // human-readable, empty when ok
    QMap<QByteArray, QByteArray> headers;
    QJsonObject json() const;
    QJsonArray jsonArray() const;
    /// Best effort error text from a JSON error body ("error.message", "message", ...).
    QString apiError() const;
};

using Headers = QMap<QString, QString>;
using HttpCallback = std::function<void(const HttpReply&)>;

class Http {
  public:
    static QNetworkAccessManager* nam();
    static QString userAgent();

    /// `context`: when it is destroyed before the reply arrives the callback is dropped.
    static void get(const QUrl& url, const Headers& h, QObject* context, HttpCallback cb, int timeoutMs = 20000);
    static void postJson(const QUrl& url, const QJsonObject& body, const Headers& h, QObject* context,
                         HttpCallback cb, int timeoutMs = 120000);
    static void postForm(const QUrl& url, const QMap<QString, QString>& form, const Headers& h, QObject* context,
                         HttpCallback cb, int timeoutMs = 20000);
    static void send(const QByteArray& verb, const QUrl& url, const QByteArray& body, const Headers& h,
                     QObject* context, HttpCallback cb, int timeoutMs);
};

} // namespace tickora
