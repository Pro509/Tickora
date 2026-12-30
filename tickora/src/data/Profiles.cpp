// Tickora — AGPL-3.0
#include "data/Profiles.h"

#include "core/AppSettings.h"
#include "data/MarketData.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSharedPointer>
#include <cmath>

namespace tickora {

Profiles& Profiles::instance() {
    static Profiles p;
    return p;
}

static QString path() { return AppSettings::dataDir() + "/profiles.json"; }

Profiles::Profiles() {
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        const auto v = it.value().toObject();
        Profile p;
        p.sector = v.value("sector").toString();
        p.industry = v.value("industry").toString();
        p.quoteType = v.value("type").toString();
        p.currency = v.value("currency").toString();
        p.marketCap = v.value("mcap").toDouble();
        p.dividendYield = v.value("dy").toDouble();
        p.fetchedAt = v.value("at").toVariant().toLongLong();
        map_.insert(it.key(), p);
    }
}

void Profiles::save() const {
    QJsonObject o;
    for (auto it = map_.begin(); it != map_.end(); ++it)
        o.insert(it.key(), QJsonObject{{"sector", it->sector},
                                       {"industry", it->industry},
                                       {"type", it->quoteType},
                                       {"currency", it->currency},
                                       {"mcap", it->marketCap},
                                       {"dy", it->dividendYield},
                                       {"at", QString::number(it->fetchedAt)}});
    QFile f(path());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void Profiles::ensure(const QStringList& symbols, QObject* ctx, std::function<void()> cb) {
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QStringList need;
    for (const auto& s0 : symbols) {
        const QString s = s0.toUpper();
        if (s.isEmpty() || need.contains(s))
            continue;
        const auto it = map_.find(s);
        if (it == map_.end() || now - it->fetchedAt > 7 * 86400)
            need << s;
    }
    if (need.isEmpty()) {
        cb();
        return;
    }
    auto left = QSharedPointer<int>::create(need.size());
    for (const auto& s : need) {
        MarketData::instance().fundamentals(s, ctx, [this, s, left, cb](const QJsonObject& f, const QString&) {
            if (!f.isEmpty()) {
                auto raw = [&](const char* mod, const char* key) {
                    const auto v = f.value(mod).toObject().value(key);
                    return v.isObject() ? v.toObject().value("raw").toDouble(0) : v.toDouble(0);
                };
                Profile p;
                const auto ap = f.value("assetProfile").toObject();
                const auto pr = f.value("price").toObject();
                p.sector = ap.value("sector").toString();
                p.industry = ap.value("industry").toString();
                p.quoteType = pr.value("quoteType").toString();
                p.currency = pr.value("currency").toString();
                p.marketCap = raw("price", "marketCap");
                p.dividendYield = raw("summaryDetail", "dividendYield");
                p.fetchedAt = QDateTime::currentSecsSinceEpoch();
                map_.insert(s, p);
            }
            if (--*left == 0) {
                save();
                emit updated();
                cb();
            }
        });
    }
}

QString Profiles::capBucket(double mcap) {
    if (!(mcap > 0))
        return "Unknown";
    // AMFI ranks by size (top 100 large, next 150 mid); these rupee cut-offs approximate those ranks.
    if (mcap >= 1.0e12)
        return "Large cap";
    if (mcap >= 3.0e11)
        return "Mid cap";
    return "Small cap";
}

} // namespace tickora
