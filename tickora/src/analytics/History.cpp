// Tickora — AGPL-3.0
#include "analytics/History.h"

#include "analytics/Analytics.h"
#include "data/MarketData.h"
#include "data/Portfolio.h"

#include <QDateTime>
#include <QMap>
#include <QSet>
#include <QSharedPointer>
#include <cmath>

namespace tickora {

History& History::instance() {
    static History h;
    return h;
}

static QMap<QString, double> quantities() {
    QMap<QString, double> qty;
    for (const auto& h : Portfolio::instance().holdings())
        if (!h.yahoo.isEmpty())
            qty[h.yahoo.toUpper()] += h.qty;
    return qty;
}

QString History::holdingsKey() {
    const auto qty = quantities();
    QStringList keyParts;
    for (auto it = qty.begin(); it != qty.end(); ++it)
        keyParts << it.key() + "=" + QString::number(it.value());
    return keyParts.join(';');
}

const PortfolioSeries* History::peek(const QString& range) const {
    const auto hit = cache_.find(range);
    if (hit != cache_.end() && hit->key == holdingsKey() && QDateTime::currentSecsSinceEpoch() - hit->at < 600)
        return &hit->s;
    return nullptr;
}

void History::load(const QString& range, QObject* ctx, std::function<void(const PortfolioSeries&)> cb) {
    const QMap<QString, double> qty = quantities();
    const QString key = holdingsKey();
    const auto hit = cache_.find(range);
    if (hit != cache_.end() && hit->key == key && QDateTime::currentSecsSinceEpoch() - hit->at < 600) {
        cb(hit->s);
        return;
    }
    QStringList syms = qty.keys();
    syms << benchmark();
    auto got = QSharedPointer<QHash<QString, Series>>::create();
    auto left = QSharedPointer<int>::create(syms.size());
    for (const auto& s : syms) {
        MarketData::instance().history(s, range, ctx, [this, s, got, left, syms, qty, key, range, cb](const Series& ser) {
            got->insert(s, ser);
            if (--*left)
                return;
            QVector<QVector<qint64>> times;
            QVector<QVector<double>> prices;
            for (const auto& x : syms) {
                times << got->value(x).t;
                prices << got->value(x).close;
            }
            const auto al = an::align(times, prices);
            PortfolioSeries out;
            out.t = al.t;
            const int n = al.t.size(), bi = syms.size() - 1;
            out.value = QVector<double>(n, 0.0);
            for (int k = 0; k < bi; ++k) {
                QVector<double> col = al.prices[k];
                double first = std::nan("");
                for (double v : col)
                    if (std::isfinite(v)) {
                        first = v;
                        break;
                    }
                if (!std::isfinite(first))
                    continue; // no history for this symbol: left out of the value line
                for (auto& v : col)
                    if (!std::isfinite(v))
                        v = first;
                for (int i = 0; i < n; ++i)
                    out.value[i] += qty.value(syms[k]) * col[i];
                out.prices.insert(syms[k], col);
            }
            out.bench = al.prices[bi];
            if (out.prices.isEmpty())
                out.value.clear();
            if (!out.ok())
                out.error = qty.isEmpty() ? QString("No holdings") : QString("No price history");
            cache_[range] = {QDateTime::currentSecsSinceEpoch(), key, out};
            cb(out);
        });
    }
}

double History::xirr() {
    const auto& tx = Portfolio::instance().transactions();
    if (tx.isEmpty())
        return std::nan("");
    QVector<QPair<QDate, double>> flows;
    QSet<QString> traded;
    for (const auto& t : tx) {
        if (!t.date.isValid())
            continue;
        flows.push_back({t.date, (t.side == "SELL" ? 1.0 : -1.0) * t.qty * t.price});
        traded.insert(t.symbol.toUpper().section('-', 0, 0));
    }
    double terminal = 0;
    for (const auto& h : Portfolio::instance().holdings())
        if (traded.contains(h.symbol.toUpper().section('-', 0, 0)))
            terminal += h.value();
    if (terminal <= 0 || flows.isEmpty())
        return std::nan("");
    flows.push_back({QDate::currentDate(), terminal});
    return an::xirr(flows);
}

} // namespace tickora
