// Tickora — AGPL-3.0
#include "core/Http.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkCookieJar>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrlQuery>

namespace tickora {

QJsonObject HttpReply::json() const { return QJsonDocument::fromJson(body).object(); }
QJsonArray HttpReply::jsonArray() const { return QJsonDocument::fromJson(body).array(); }

QString HttpReply::apiError() const {
    const auto o = json();
    if (o.value("error").isObject()) {
        const auto e = o.value("error").toObject();
        if (e.contains("message"))
            return e.value("message").toString();
    }
    for (const char* k : {"error", "message", "errorMessage", "detail", "error_description"})
        if (o.value(k).isString() && !o.value(k).toString().isEmpty())
            return o.value(k).toString();
    if (!error.isEmpty())
        return error;
    return status ? QString("HTTP %1").arg(status) : QString("No response");
}

QNetworkAccessManager* Http::nam() {
    static QNetworkAccessManager* m = [] {
        auto* n = new QNetworkAccessManager;
        n->setCookieJar(new QNetworkCookieJar(n));
        n->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
        return n;
    }();
    return m;
}

QString Http::userAgent() { return QStringLiteral("Mozilla/5.0 (Macintosh) Tickora/" TICKORA_VERSION); }

void Http::send(const QByteArray& verb, const QUrl& url, const QByteArray& body, const Headers& h, QObject* context,
                HttpCallback cb, int timeoutMs) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setTransferTimeout(timeoutMs);
    for (auto it = h.begin(); it != h.end(); ++it)
        req.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
    QNetworkReply* reply = nam()->sendCustomRequest(req, verb, body);
    QPointer<QObject> ctx(context);
    const bool hadContext = context != nullptr;
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, cb, ctx, hadContext]() {
        reply->deleteLater();
        if (hadContext && !ctx)
            return;
        HttpReply r;
        r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        r.body = reply->readAll();
        for (const auto& p : reply->rawHeaderPairs())
            r.headers.insert(p.first.toLower(), p.second);
        r.ok = reply->error() == QNetworkReply::NoError && r.status >= 200 && r.status < 300;
        if (!r.ok) {
            if (reply->error() == QNetworkReply::ConnectionRefusedError)
                r.error = QStringLiteral("Not running (connection refused)");
            else if (reply->error() == QNetworkReply::OperationCanceledError ||
                     reply->error() == QNetworkReply::TimeoutError)
                r.error = QStringLiteral("Timed out");
            else if (reply->error() == QNetworkReply::HostNotFoundError)
                r.error = QStringLiteral("Address not found");
            else if (r.status == 401 || r.status == 403)
                r.error = QStringLiteral("Key rejected (HTTP %1)").arg(r.status);
            else if (r.status)
                r.error = QStringLiteral("HTTP %1").arg(r.status);
            else
                r.error = reply->errorString();
        }
        if (cb)
            cb(r);
    });
}

void Http::get(const QUrl& url, const Headers& h, QObject* context, HttpCallback cb, int timeoutMs) {
    send("GET", url, {}, h, context, std::move(cb), timeoutMs);
}

void Http::postJson(const QUrl& url, const QJsonObject& body, const Headers& h, QObject* context, HttpCallback cb,
                    int timeoutMs) {
    Headers hh = h;
    hh.insert("Content-Type", "application/json");
    if (!hh.contains("Accept"))
        hh.insert("Accept", "application/json");
    send("POST", url, QJsonDocument(body).toJson(QJsonDocument::Compact), hh, context, std::move(cb), timeoutMs);
}

void Http::postForm(const QUrl& url, const QMap<QString, QString>& form, const Headers& h, QObject* context,
                    HttpCallback cb, int timeoutMs) {
    QUrlQuery q;
    for (auto it = form.begin(); it != form.end(); ++it)
        q.addQueryItem(it.key(), QString::fromUtf8(QUrl::toPercentEncoding(it.value())));
    Headers hh = h;
    hh.insert("Content-Type", "application/x-www-form-urlencoded");
    send("POST", url, q.toString(QUrl::FullyEncoded).toUtf8(), hh, context, std::move(cb), timeoutMs);
}

} // namespace tickora
