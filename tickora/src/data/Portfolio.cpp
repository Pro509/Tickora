// Tickora — AGPL-3.0
#include "data/Portfolio.h"

#include "core/AppSettings.h"
#include "data/MarketData.h"

#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace tickora {

QJsonObject Holding::toJson() const {
    return {{"symbol", symbol}, {"exchange", exchange}, {"yahoo", yahoo},   {"name", name},
            {"source", source}, {"currency", currency}, {"qty", qty},       {"avg", avg},
            {"ltp", ltp},       {"prevClose", prevClose}};
}

Holding Holding::fromJson(const QJsonObject& o) {
    Holding h;
    h.symbol = o.value("symbol").toString();
    h.exchange = o.value("exchange").toString();
    h.yahoo = o.value("yahoo").toString();
    h.name = o.value("name").toString();
    h.source = o.value("source").toString();
    h.currency = o.value("currency").toString("INR");
    h.qty = o.value("qty").toDouble();
    h.avg = o.value("avg").toDouble();
    h.ltp = o.value("ltp").toDouble();
    h.prevClose = o.value("prevClose").toDouble();
    if (h.yahoo.isEmpty())
        h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
    return h;
}

Portfolio& Portfolio::instance() {
    static Portfolio p;
    return p;
}

Portfolio::Portfolio() { load(); }

static QString file() { return AppSettings::dataDir() + "/portfolio.json"; }

void Portfolio::load() {
    holdings_.clear();
    tx_.clear();
    watch_.clear();
    QFile f(file());
    if (!f.open(QIODevice::ReadOnly)) {
        watch_ = {"RELIANCE.NS", "TCS.NS", "HDFCBANK.NS", "INFY.NS"};
        return;
    }
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    for (const auto& v : o.value("holdings").toArray())
        holdings_ << Holding::fromJson(v.toObject());
    for (const auto& v : o.value("watchlist").toArray())
        watch_ << v.toString();
    for (const auto& v : o.value("transactions").toArray()) {
        const auto t = v.toObject();
        tx_.push_back({QDate::fromString(t.value("date").toString(), Qt::ISODate), t.value("symbol").toString(),
                       t.value("side").toString(), t.value("qty").toDouble(), t.value("price").toDouble(),
                       t.value("source").toString()});
    }
}

void Portfolio::save() const {
    QJsonObject o{{"holdings", holdingsJson()}, {"watchlist", watchlistJson()}, {"transactions", transactionsJson()}};
    QSaveFile f(file());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
}

QJsonArray Portfolio::holdingsJson() const {
    QJsonArray a;
    for (const auto& h : holdings_)
        a << h.toJson();
    return a;
}

QJsonArray Portfolio::watchlistJson() const { return QJsonArray::fromStringList(watch_); }

QJsonArray Portfolio::transactionsJson() const {
    QJsonArray a;
    for (const auto& t : tx_)
        a << QJsonObject{{"date", t.date.toString(Qt::ISODate)}, {"symbol", t.symbol}, {"side", t.side},
                         {"qty", t.qty}, {"price", t.price}, {"source", t.source}};
    return a;
}

PortfolioTotals Portfolio::totals() const {
    PortfolioTotals t;
    for (const auto& h : holdings_) {
        t.invested += h.invested();
        t.value += h.value();
        t.pnl += h.ltp > 0 ? h.pnl() : 0;
        t.day += h.dayChange();
    }
    return t;
}

QStringList Portfolio::sources() const {
    QStringList s;
    for (const auto& h : holdings_)
        if (!s.contains(h.source))
            s << h.source;
    return s;
}

void Portfolio::replaceSource(const QString& source, const QVector<Holding>& list) {
    holdings_.erase(std::remove_if(holdings_.begin(), holdings_.end(),
                                   [&](const Holding& h) { return h.source == source; }),
                    holdings_.end());
    for (auto h : list) {
        h.source = source;
        if (h.yahoo.isEmpty())
            h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
        holdings_ << h;
    }
    save();
    emit changed();
}

void Portfolio::addManual(const Holding& h0) {
    Holding h = h0;
    h.source = "manual";
    if (h.yahoo.isEmpty())
        h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
    holdings_ << h;
    save();
    emit changed();
}

void Portfolio::removeAt(int i) {
    if (i < 0 || i >= holdings_.size())
        return;
    holdings_.removeAt(i);
    save();
    emit changed();
}

void Portfolio::clear() {
    holdings_.clear();
    tx_.clear();
    save();
    emit changed();
}

void Portfolio::addTransactions(const QVector<Transaction>& t) {
    tx_ += t;
    save();
    emit changed();
}

void Portfolio::addWatch(const QString& s) {
    const QString u = s.trimmed().toUpper();
    if (u.isEmpty() || watch_.contains(u))
        return;
    watch_ << u;
    save();
    emit changed();
}

void Portfolio::removeWatch(const QString& s) {
    watch_.removeAll(s.toUpper());
    save();
    emit changed();
}

void Portfolio::refreshPrices() {
    QStringList syms;
    for (const auto& h : holdings_)
        syms << h.yahoo;
    if (syms.isEmpty())
        return;
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        for (auto& h : holdings_) {
            const auto it = q.find(h.yahoo.toUpper());
            if (it == q.end() || !it->valid)
                continue;
            h.ltp = it->price;
            h.prevClose = it->prevClose;
            if (h.name.isEmpty() || h.name == h.symbol)
                h.name = it->name;
            if (!it->currency.isEmpty())
                h.currency = it->currency;
        }
        save();
        emit pricesUpdated();
    });
}

// ── CSV import ───────────────────────────────────────────────────────────────

static QStringList splitCsvLine(const QString& line, QChar sep) {
    QStringList out;
    QString cur;
    bool q = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == '"') {
            if (q && i + 1 < line.size() && line[i + 1] == '"') {
                cur += '"';
                ++i;
            } else
                q = !q;
        } else if (c == sep && !q) {
            out << cur.trimmed();
            cur.clear();
        } else
            cur += c;
    }
    out << cur.trimmed();
    return out;
}

static double num(const QString& s) {
    QString t = s;
    t.remove(QRegularExpression("[,₹$\\s]"));
    return t.toDouble();
}

static int findCol(const QStringList& header, const QStringList& names) {
    for (const auto& n : names)
        for (int i = 0; i < header.size(); ++i)
            if (header[i] == n)
                return i;
    for (const auto& n : names)
        for (int i = 0; i < header.size(); ++i)
            if (header[i].startsWith(n))
                return i;
    return -1;
}

CsvImportResult Portfolio::parseCsv(const QByteArray& data, const QString& source) {
    CsvImportResult res;
    QString text = QString::fromUtf8(data);
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    QStringList lines = text.split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
    if (lines.size() < 2) {
        res.error = "The file has no rows.";
        return res;
    }
    // Find the header line: brokers often put a title block above it.
    int headerIdx = -1;
    QChar sep = ',';
    QStringList header;
    for (int i = 0; i < std::min<int>(lines.size(), 30); ++i) {
        const QString l = lines[i].toLower();
        if ((l.contains("symbol") || l.contains("instrument") || l.contains("stock name") || l.contains("scrip") ||
             l.contains("company")) &&
            (l.contains("qty") || l.contains("quantity"))) {
            sep = l.count('\t') > l.count(',') ? QChar('\t') : (l.count(';') > l.count(',') ? QChar(';') : QChar(','));
            headerIdx = i;
            for (auto h : splitCsvLine(lines[i], sep))
                header << h.toLower().remove('"').remove('.').replace('_', ' ').simplified();
            break;
        }
    }
    if (headerIdx < 0) {
        res.error = "Could not find a header row with a symbol and a quantity column.";
        return res;
    }
    const int cSym = findCol(header, {"symbol", "tradingsymbol", "trading symbol", "instrument", "stock name",
                                      "scrip name", "scrip", "company name", "stock symbol", "security name"});
    const int cQty = findCol(header, {"quantity available", "qty", "quantity", "total quantity", "net qty", "shares"});
    const int cAvg = findCol(header, {"average price", "avg cost", "avg price", "average buy price", "buy avg",
                                      "avg buy price", "average cost price", "buy average", "price"});
    const int cEx = findCol(header, {"exchange", "exch"});
    const int cType = findCol(header, {"trade type", "transaction type", "buy/sell", "side", "type"});
    const int cDate = findCol(header, {"trade date", "date", "order execution time"});
    if (cSym < 0 || cQty < 0) {
        res.error = "Need a symbol column and a quantity column.";
        return res;
    }
    const bool tradebook = cType >= 0 && cDate >= 0;
    res.header = splitCsvLine(lines[headerIdx], sep);
    for (auto& h : res.header)
        h = h.trimmed().remove('"');
    if (headerIdx + 1 < lines.size())
        res.sample = splitCsvLine(lines[headerIdx + 1], sep);
    res.columns.insert("Symbol", cSym);
    res.columns.insert("Quantity", cQty);
    if (cAvg >= 0)
        res.columns.insert("Average price", cAvg);
    if (cEx >= 0)
        res.columns.insert("Exchange", cEx);
    if (tradebook) {
        res.columns.insert("Side", cType);
        res.columns.insert("Date", cDate);
    }
    res.rows = lines.size() - headerIdx - 1;
    for (int i = headerIdx + 1; i < lines.size(); ++i) {
        const auto f = splitCsvLine(lines[i], sep);
        if (f.size() <= std::max(cSym, cQty))
            continue;
        QString sym = f[cSym].trimmed();
        sym.remove('"');
        if (sym.isEmpty() || sym.toLower().startsWith("total"))
            continue;
        const double qty = num(f[cQty]);
        const double avg = cAvg >= 0 && cAvg < f.size() ? num(f[cAvg]) : 0;
        QString ex = cEx >= 0 && cEx < f.size() ? f[cEx].toUpper() : QString("NSE");
        if (ex.isEmpty())
            ex = "NSE";
        if (tradebook) {
            Transaction t;
            t.symbol = sym.toUpper();
            t.side = f.value(cType).toUpper().startsWith('S') ? "SELL" : "BUY";
            t.qty = qty;
            t.price = avg;
            t.source = source;
            const QString d = f.value(cDate).left(10);
            t.date = QDate::fromString(d, Qt::ISODate);
            if (!t.date.isValid())
                t.date = QDate::fromString(d, "dd-MM-yyyy");
            if (!t.date.isValid())
                t.date = QDate::fromString(d, "dd/MM/yyyy");
            if (qty > 0)
                res.transactions << t;
            continue;
        }
        if (qty <= 0)
            continue;
        Holding h;
        // Broker files name stocks either by NSE code or by company name. A code has no spaces.
        if (sym.contains(' ')) {
            h.name = sym;
            h.symbol = sym.toUpper();
            h.yahoo = QString(); // resolved later by name search in the UI
        } else {
            h.symbol = sym.toUpper();
        }
        h.exchange = ex;
        h.qty = qty;
        h.avg = avg;
        h.source = source;
        if (!h.symbol.contains(' '))
            h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
        res.holdings << h;
    }
    if (tradebook) {
        // Build holdings from net buys if the file is a tradebook.
        QMap<QString, QPair<double, double>> pos; // qty, cost
        for (const auto& t : res.transactions) {
            auto& p = pos[t.symbol];
            if (t.side == "BUY") {
                p.first += t.qty;
                p.second += t.qty * t.price;
            } else if (p.first > 0) {
                const double avg = p.second / p.first;
                p.first -= t.qty;
                p.second = std::max(0.0, p.first) * avg;
            }
        }
        for (auto it = pos.begin(); it != pos.end(); ++it) {
            if (it->first <= 0.0001)
                continue;
            Holding h;
            h.symbol = it.key();
            h.exchange = "NSE";
            h.qty = it->first;
            h.avg = it->second / it->first;
            h.source = source;
            h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
            res.holdings << h;
        }
        res.summary = QString("Read %1 trades, %2 open holdings").arg(res.transactions.size()).arg(res.holdings.size());
    } else {
        res.summary = QString("Read %1 holdings").arg(res.holdings.size());
    }
    if (res.holdings.isEmpty() && res.transactions.isEmpty())
        res.error = "No rows with a positive quantity were found.";
    return res;
}

} // namespace tickora
