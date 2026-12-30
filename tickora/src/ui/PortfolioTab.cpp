// Tickora — AGPL-3.0
#include "ui/PortfolioTab.h"

#include "analytics/Analytics.h"
#include "brokers/Brokers.h"
#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/Profiles.h"
#include "ui/kit/Charts.h"
#include "ui/kit/Kit.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QMap>
#include <QMenu>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

namespace {
const QStringList kPerfRanges = {"1mo", "6mo", "ytd", "1y", "5y"};
constexpr double kRiskFree = 0.065; // India 1-year T-bill, roughly

QString signedMoney(double v) {
    return minusSign((v > 0 ? "+" : v < 0 ? "-" : "") + fmt::currencySymbol("INR") + fmt::number(std::abs(v), 0));
}
QString pct(double v, int d = 1, bool sign = true) {
    if (!std::isfinite(v))
        return QStringLiteral("—");
    return minusSign(fmt::percent(v, d, sign));
}
QString sourceName(const QString& id) {
    if (id == "csv")
        return "CSV";
    if (id == "manual")
        return "Manual";
    for (auto* b : Brokers::all())
        if (b->id() == id)
            return b->name();
    return id;
}
QLabel* stat(QHash<QString, QLabel*>& map, const QString& key, QGridLayout* g, int row, int col, const QString& tip = {}) {
    auto* k = new QLabel(key);
    k->setObjectName("kpiLabel");
    if (!tip.isEmpty()) {
        k->setToolTip(tip);
        k->setCursor(Qt::WhatsThisCursor);
    }
    auto* v = new QLabel(QStringLiteral("—"));
    v->setTextFormat(Qt::RichText);
    v->setStyleSheet("font-weight: 600;");
    g->addWidget(k, row * 2, col);
    g->addWidget(v, row * 2 + 1, col);
    map.insert(key, v);
    return v;
}
} // namespace

PortfolioTab::PortfolioTab(QWidget* parent) : TabBase(parent) {
    QWidget* right = nullptr;
    auto* v = pageLayout(this, "Portfolio", "All accounts · INR", &right);
    sources_ = new Segmented({"All"}, 0);
    toolbar()->center()->addWidget(sources_);
    connect(sources_, &Segmented::changed, this, [this](int) {
        renderKpis();
        renderTable();
    });
    auto* sync = iconButton("sync", "Sync brokers");
    auto* add = iconButton("plus", "Add a holding by hand");
    right->layout()->addWidget(sync);
    right->layout()->addWidget(add);
    connect(sync, &QPushButton::clicked, this, &PortfolioTab::syncBrokers);
    connect(add, &QPushButton::clicked, this, &PortfolioTab::addManual);

    kpiGrid_ = new QGridLayout;
    kpiGrid_->setSpacing(10);
    kValue_ = new Kpi("Value");
    kDay_ = new Kpi("Day P&L");
    kUnreal_ = new Kpi("Unrealised", "Gain or loss on what you still hold, against what you paid");
    kXirr_ = new Kpi("XIRR", "Yearly return that accounts for when money went in and out (from imported trade history)");
    kBeta_ = new Kpi("Beta vs NIFTY", "How much the holdings move when NIFTY 50 moves 1% (1Y daily returns)");
    kVol_ = new Kpi("Volatility", "How much daily returns swing, scaled to a year (1Y daily)");
    v->addLayout(kpiGrid_);

    grid_ = new QGridLayout;
    grid_->setSpacing(14);

    // ── Performance ──
    perfCard_ = new KCard("Performance");
    perfCard_->setSub("Current holdings");
    perfCard_->titleLabel()->setToolTip("Today's holdings valued at past prices, against NIFTY 50");
    perfRange_ = new Segmented({"1M", "6M", "YTD", "1Y", "5Y"}, 3);
    perfMode_ = new Segmented({"Value", "Return %"}, 0);
    perfCard_->addHeaderWidget(perfRange_);
    perfCard_->addHeaderWidget(perfMode_);
    perf_ = new PriceChart;
    perf_->setName("Portfolio");
    perf_->setLineColor(color(Accent));
    perf_->setMinimumHeight(230);
    perf_->setMessage("Loading…");
    perfCard_->body()->addWidget(perf_, 1);
    auto* ps = new QGridLayout;
    ps->setHorizontalSpacing(18);
    ps->setVerticalSpacing(1);
    stat(perfStats_, "Portfolio", ps, 0, 0);
    stat(perfStats_, "NIFTY 50", ps, 0, 1);
    stat(perfStats_, "Alpha", ps, 0, 2, "Portfolio return minus NIFTY 50 return over the range");
    stat(perfStats_, "Max drawdown", ps, 0, 3, "Largest fall from a high point over the range");
    stat(perfStats_, "Sharpe", ps, 0, 4, "Return above a 6.5% risk-free rate per unit of volatility, yearly");
    ps->setColumnStretch(5, 1);
    perfCard_->body()->addLayout(ps);
    connect(perfRange_, &Segmented::changed, this, [this](int) { loadPerformance(); });
    connect(perfMode_, &Segmented::changed, this, [this](int) { renderPerformance(); });

    // ── Allocation ──
    allocCard_ = new KCard("Allocation");
    allocMode_ = new Segmented({"Sector", "Cap", "Asset"}, 0);
    allocCard_->addHeaderWidget(allocMode_);
    auto* ar = new QHBoxLayout;
    ar->setSpacing(14);
    donut_ = new Donut;
    donut_->setFixedSize(150, 150);
    ar->addWidget(donut_, 0, Qt::AlignTop);
    allocTable_ = table({"", "Weight"});
    allocTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    allocTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    allocTable_->setSelectionMode(QAbstractItemView::NoSelection);
    allocTable_->setFocusPolicy(Qt::NoFocus);
    ar->addWidget(allocTable_, 1);
    allocCard_->body()->addLayout(ar);
    allocCard_->body()->addStretch();
    connect(allocMode_, &Segmented::changed, this, [this](int) { renderAllocation(); });

    // ── Holdings ──
    auto* hc = new KCard("Holdings");
    status_ = new QLabel;
    status_->setObjectName("cardSub");
    hc->addHeaderWidget(status_);
    auto* ask = linkButton("Ask about my portfolio");
    connect(ask, &QPushButton::clicked, this, [this] {
        emit askAiRequested("Look at my portfolio. How concentrated is it, which holdings drive most of the profit or "
                            "loss, and what risks stand out?");
    });
    auto* imp = button("Import");
    imp->setIcon(icon("file", color(Text), 14));
    connect(imp, &QPushButton::clicked, this, &TabBase::importRequested);
    hc->addHeaderWidget(ask);
    hc->addHeaderWidget(imp);
    table_ = table({"Holding", "Qty", "Avg cost", "LTP", "Day", "Value", "Weight", "Unrealised", "30D"}, false);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table_->verticalHeader()->setDefaultSectionSize(baseFontPx() * 2 + 18);
    table_->setSortingEnabled(true);
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    for (int c = 1; c < 9; ++c)
        table_->horizontalHeaderItem(c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(table_, &QTableWidget::cellActivated, this,
            [this](int r, int) { emit openStockRequested(table_->item(r, 0)->data(Qt::UserRole).toString()); });
    connect(table_, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pt) {
        const int r = table_->rowAt(pt.y());
        if (r < 0)
            return;
        const QString sym = table_->item(r, 0)->data(Qt::UserRole).toString();
        const int idx = table_->item(r, 0)->data(Qt::UserRole + 1).toInt();
        QMenu m;
        m.addAction("Open " + table_->item(r, 0)->text(), [this, sym] { emit openStockRequested(sym); });
        m.addAction("Add to watchlist", [sym] { Portfolio::instance().addWatch(sym); });
        m.addSeparator();
        m.addAction("Remove holding", [idx] { Portfolio::instance().removeAt(idx); });
        m.exec(table_->viewport()->mapToGlobal(pt));
    });
    hc->body()->addWidget(table_);
    auto* note = label(Brokers::readOnlyNotice(), "cardSub", true);
    hc->body()->addWidget(note);

    // ── Risk ──
    auto* rc = new KCard("Risk");
    rc->setSub("1Y daily");
    flags_ = new QHBoxLayout;
    flags_->setSpacing(6);
    auto* fw = new QWidget;
    fw->setLayout(flags_);
    flags_->setContentsMargins(0, 0, 0, 0);
    rc->addHeaderWidget(fw);
    auto* rr = new QHBoxLayout;
    rr->setSpacing(24);
    matrix_ = new Matrix;
    matrix_->setToolTip("Correlation of daily returns: 1.00 moves together, 0 unrelated, below 0 opposite");
    rr->addWidget(matrix_, 0, Qt::AlignTop);
    auto* rs = new QGridLayout;
    rs->setHorizontalSpacing(24);
    rs->setVerticalSpacing(2);
    stat(riskStats_, "Top-2 weight", rs, 0, 0, "Share of the portfolio in the two largest holdings");
    stat(riskStats_, "HHI", rs, 0, 1, "Concentration index: sum of squared weights (1.00 = one holding)");
    stat(riskStats_, "1D VaR (95%)", rs, 1, 0, "On 19 days in 20 the daily loss stayed below this (last year's returns)");
    stat(riskStats_, "Div. yield (wtd)", rs, 1, 1, "Dividend yield weighted by holding value");
    rs->setRowStretch(4, 1);
    rr->addLayout(rs);
    rr->addStretch();
    rc->body()->addLayout(rr);
    riskNote_ = label("", "note", true);
    rc->body()->addWidget(riskNote_);

    v->addLayout(grid_);
    v->addWidget(hc);
    v->addWidget(rc);
    v->addStretch();
    relayout();

    connect(&Portfolio::instance(), &Portfolio::changed, this, [this] {
        rebuild();
        loadPerformance();
    });
    connect(&Portfolio::instance(), &Portfolio::pricesUpdated, this, [this] {
        status_->setText("Prices " + QTime::currentTime().toString("HH:mm") + " · delayed");
        rebuild();
    });
    connect(&Profiles::instance(), &Profiles::updated, this, [this] {
        renderAllocation();
        renderRisk();
    });
    rebuild();
}

QVector<Holding> PortfolioTab::visible() const {
    const auto& all = Portfolio::instance().holdings();
    const int s = sources_->current();
    if (s <= 0 || s > sourceIds_.size())
        return all;
    QVector<Holding> out;
    for (const auto& h : all)
        if (h.source == sourceIds_[s - 1])
            out << h;
    return out;
}

void PortfolioTab::activated() {
    rebuild();
    Portfolio::instance().refreshPrices();
    QStringList syms;
    for (const auto& h : Portfolio::instance().holdings())
        syms << h.yahoo;
    Profiles::instance().ensure(syms, this, [] {});
    MarketData::instance().quote("^NSEI", this, [this](const Quote& q) {
        niftyDay_ = q.valid ? q.changePct() : std::nan("");
        renderKpis();
    });
    loadPerformance();
    History::instance().load("1y", this, [this](const PortfolioSeries& s) {
        yearSeries_ = s;
        renderKpis();
        renderRisk();
    });
    History::instance().load("1mo", this, [this](const PortfolioSeries& s) {
        if (!table_)
            return;
        for (int r = 0; r < table_->rowCount(); ++r) {
            auto* it = table_->item(r, 8);
            const auto px = s.prices.value(table_->item(r, 0)->data(Qt::UserRole).toString().toUpper());
            if (!it || px.size() < 2)
                continue;
            QVariantList vl;
            for (double x : px)
                vl << x;
            it->setData(SparkRole, vl);
        }
    });
}

void PortfolioTab::resizeEvent(QResizeEvent* e) {
    TabBase::resizeEvent(e);
    relayout();
}

void PortfolioTab::relayout() {
    const bool narrow = width() < 1180;
    if (narrowSet_ && narrow == narrow_)
        return;
    narrowSet_ = true;
    narrow_ = narrow;
    QWidget* kpis[] = {kValue_, kDay_, kUnreal_, kXirr_, kBeta_, kVol_};
    for (auto* k : kpis)
        kpiGrid_->removeWidget(k);
    for (int c = 0; c < 6; ++c)
        kpiGrid_->setColumnStretch(c, 0);
    const int per = narrow ? 3 : 6;
    for (int i = 0; i < 6; ++i)
        kpiGrid_->addWidget(kpis[i], i / per, i % per);
    for (int c = 0; c < per; ++c)
        kpiGrid_->setColumnStretch(c, 1);
    grid_->removeWidget(perfCard_);
    grid_->removeWidget(allocCard_);
    grid_->setColumnStretch(0, 0);
    grid_->setColumnStretch(1, 0);
    if (narrow) {
        grid_->addWidget(perfCard_, 0, 0);
        grid_->addWidget(allocCard_, 1, 0);
        grid_->setColumnStretch(0, 1);
    } else {
        grid_->addWidget(perfCard_, 0, 0);
        grid_->addWidget(allocCard_, 0, 1);
        grid_->setColumnStretch(0, 3);
        grid_->setColumnStretch(1, 2);
    }
    if (table_) {
        table_->setColumnHidden(2, narrow); // Avg cost (the holding's tooltip still shows it)
        table_->setColumnHidden(1, narrow); // Qty
    }
}

void PortfolioTab::rebuild() {
    // Source filter: only when holdings come from more than one place.
    const QStringList ids = Portfolio::instance().sources();
    if (ids != sourceIds_) {
        sourceIds_ = ids;
        QStringList names = {"All"};
        for (const auto& id : ids)
            names << sourceName(id);
        sources_->setOptions(names, 0);
    }
    sources_->setVisible(sourceIds_.size() > 1);
    renderKpis();
    renderTable();
    renderAllocation();
    renderRisk();
}

void PortfolioTab::renderKpis() {
    const auto hs = visible();
    PortfolioTotals t;
    for (const auto& h : hs) {
        t.invested += h.invested();
        t.value += h.value();
        t.pnl += h.pnl();
        t.day += h.dayChange();
    }
    kValue_->set(hs.isEmpty() ? QStringLiteral("—") : fmt::money(t.value, "INR", 0), QColor(),
                 hs.isEmpty() ? QString() : QString("%1 holdings · %2 invested").arg(hs.size()).arg(fmt::money(t.invested, "INR", 0)));
    kDay_->set(hs.isEmpty() ? QStringLiteral("—") : signedMoney(t.day), fmt::changeColor(t.day),
               hs.isEmpty() ? QString()
                            : pctSpan(t.dayPct()) + (std::isfinite(niftyDay_) ? "&nbsp; vs NIFTY " + pctSpan(niftyDay_) : QString()));
    kUnreal_->set(hs.isEmpty() ? QStringLiteral("—") : signedMoney(t.pnl), fmt::changeColor(t.pnl), hs.isEmpty() ? QString() : pctSpan(t.pnlPct()));
    const double x = History::xirr();
    if (std::isfinite(x))
        kXirr_->set(pct(x * 100), fmt::changeColor(x), dim("Since first trade"));
    else
        kXirr_->set(QStringLiteral("—"), QColor(), dim("Needs trade history"));
    if (yearSeries_.ok()) {
        const auto r = an::returns(yearSeries_.value), m = an::returns(yearSeries_.bench);
        const double b = an::beta(r, m), vol = an::annualVol(r);
        kBeta_->set(std::isfinite(b) ? QString::number(b, 'f', 2) : QStringLiteral("—"), QColor(), dim("1Y daily"));
        kVol_->set(pct(vol * 100, 1, false), QColor(),
                   dim(QString("NIFTY %1").arg(pct(an::annualVol(m) * 100, 1, false))));
    } else {
        kBeta_->set(QStringLiteral("—"), QColor(), dim("1Y daily"));
        kVol_->set(QStringLiteral("—"), QColor(), dim("Annualised · 1Y"));
    }
}

void PortfolioTab::renderTable() {
    const auto hs = visible();
    const auto& all = Portfolio::instance().holdings();
    double total = 0;
    for (const auto& h : hs)
        total += h.value();
    // Keep 30D sparklines that already arrived.
    QHash<QString, QVariant> sparks;
    for (int r = 0; r < table_->rowCount(); ++r)
        if (auto* it = table_->item(r, 8))
            sparks.insert(table_->item(r, 0)->data(Qt::UserRole).toString(), it->data(SparkRole));
    table_->setSortingEnabled(false);
    table_->setRowCount(hs.size());
    for (int r = 0; r < hs.size(); ++r) {
        const auto& h = hs[r];
        auto* sym = cell(h.symbol, QColor(), false, true);
        sym->setData(Qt::UserRole, h.yahoo);
        int idx = 0;
        for (int i = 0; i < all.size(); ++i)
            if (all[i].symbol == h.symbol && all[i].source == h.source)
                idx = i;
        sym->setData(Qt::UserRole + 1, idx);
        sym->setData(SubRole, h.name.isEmpty() ? sourceName(h.source) : h.name);
        sym->setToolTip(QString("%1 · avg cost %2 · %3").arg(h.name, fmt::number(h.avg), sourceName(h.source)));
        table_->setItem(r, 0, sym);
        table_->setItem(r, 1, numCell(h.qty, fmt::number(h.qty, h.qty == std::floor(h.qty) ? 0 : 2)));
        table_->setItem(r, 2, numCell(h.avg, fmt::number(h.avg)));
        table_->setItem(r, 3, numCell(h.ltp, h.ltp > 0 ? fmt::number(h.ltp) : QStringLiteral("—")));
        const double dp = h.prevClose > 0 && h.ltp > 0 ? (h.ltp / h.prevClose - 1) * 100 : 0;
        table_->setItem(r, 4, numCell(dp, pct(dp, 2), fmt::changeColor(dp)));
        table_->setItem(r, 5, numCell(h.value(), fmt::number(h.value(), 0)));
        const double w = total > 0 ? h.value() / total : 0;
        auto* wi = numCell(w, QString::number(w * 100, 'f', 1) + "%");
        wi->setData(BarRole, w);
        table_->setItem(r, 6, wi);
        auto* ui = numCell(h.pnl(), signedMoney(h.pnl()), fmt::changeColor(h.pnl()));
        ui->setData(SubRole, pct(h.pnlPct(), 2));
        table_->setItem(r, 7, ui);
        auto* sp = new QTableWidgetItem;
        if (sparks.contains(h.yahoo))
            sp->setData(SparkRole, sparks.value(h.yahoo));
        table_->setItem(r, 8, sp);
    }
    table_->setSortingEnabled(true);
    fitTable(table_, 16);
    if (hs.isEmpty() && status_->text().isEmpty())
        status_->setText("No holdings yet");
}

void PortfolioTab::renderAllocation() {
    const auto& hs = Portfolio::instance().holdings();
    QMap<QString, double> groups;
    double total = 0;
    const int mode = allocMode_->current();
    for (const auto& h : hs) {
        const auto p = Profiles::instance().get(h.yahoo);
        QString g;
        if (mode == 0)
            g = p.sector.isEmpty() ? QString("Other") : p.sector;
        else if (mode == 1)
            g = Profiles::capBucket(p.currency.isEmpty() || p.currency == "INR" ? p.marketCap : 0);
        else {
            const QString t = p.quoteType.toUpper();
            g = t == "ETF" ? "ETF" : t == "MUTUALFUND" ? "Fund" : t.isEmpty() || t == "EQUITY" ? "Equity" : "Other";
        }
        groups[g] += h.value();
        total += h.value();
    }
    QVector<QPair<QString, double>> rows;
    for (auto it = groups.begin(); it != groups.end(); ++it)
        rows.push_back({it.key(), it.value()});
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    QVector<Slice> sl;
    allocTable_->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const QColor c = category(i);
        sl.push_back({rows[i].first, rows[i].second, c});
        auto* name = cell(rows[i].first);
        QPixmap px(10, 10);
        px.fill(Qt::transparent);
        {
            QPainter pp(&px);
            pp.setRenderHint(QPainter::Antialiasing);
            pp.setPen(Qt::NoPen);
            pp.setBrush(c);
            pp.drawEllipse(1, 1, 8, 8);
        }
        name->setIcon(QIcon(px));
        allocTable_->setItem(i, 0, name);
        const double w = total > 0 ? rows[i].second / total : 0;
        auto* wi = numCell(w, QString::number(w * 100, 'f', 1) + "%");
        wi->setData(BarRole, w);
        allocTable_->setItem(i, 1, wi);
    }
    fitTable(allocTable_);
    donut_->setSlices(sl, rows.isEmpty() ? QString() : QString::number(rows.size()),
                      rows.isEmpty() ? QString() : mode == 0 ? "sectors" : mode == 1 ? "sizes" : "types");
}

void PortfolioTab::loadPerformance() {
    if (Portfolio::instance().holdings().isEmpty()) {
        perf_->setMessage("Import holdings to see performance");
        return;
    }
    const QString range = kPerfRanges.value(perfRange_->current(), "1y");
    perf_->setMessage("Loading…");
    History::instance().load(range, this, [this, range](const PortfolioSeries& s) {
        if (range != kPerfRanges.value(perfRange_->current()))
            return;
        perfSeries_ = s;
        renderPerformance();
    });
}

void PortfolioTab::renderPerformance() {
    const auto& s = perfSeries_;
    if (!s.ok()) {
        perf_->setMessage(s.error.isEmpty() ? QString("No history") : s.error);
        return;
    }
    int b0 = 0;
    while (b0 < s.bench.size() && !std::isfinite(s.bench[b0]))
        ++b0;
    const double v0 = s.value.first(), bench0 = b0 < s.bench.size() ? s.bench[b0] : std::nan("");
    const bool ret = perfMode_->current() == 1;
    QVector<double> main = s.value, bench(s.bench.size(), std::nan(""));
    for (int i = 0; i < s.bench.size(); ++i)
        if (std::isfinite(s.bench[i]) && std::isfinite(bench0))
            bench[i] = ret ? (s.bench[i] / bench0 - 1) * 100 : s.bench[i] / bench0 * v0;
    if (ret)
        for (auto& x : main)
            x = (x / v0 - 1) * 100;
    perf_->setSeries(s.t, main);
    perf_->setOverlays({{"NIFTY 50", bench, color(TextMid), true}});
    perf_->setRefLine(ret ? 0.0 : std::nan(""), {});
    perf_->setTimeFormat(kPerfRanges.value(perfRange_->current()) == "5y" ? "MMM yy" : "d MMM");
    if (ret)
        perf_->setValueFormatter([](double v) { return minusSign(QString::number(v, 'f', 1) + "%"); });
    else
        perf_->setValueFormatter([](double v) { return fmt::compact(v); });
    const double pr = (s.value.last() / v0 - 1) * 100;
    double br = std::nan("");
    for (int i = s.bench.size() - 1; i >= 0; --i)
        if (std::isfinite(s.bench[i]) && std::isfinite(bench0)) {
            br = (s.bench[i] / bench0 - 1) * 100;
            break;
        }
    perfStats_["Portfolio"]->setText(pctSpan(pr, 1));
    perfStats_["NIFTY 50"]->setText(std::isfinite(br) ? pctSpan(br, 1) : QStringLiteral("—"));
    perfStats_["Alpha"]->setText(std::isfinite(br) ? pctSpan(pr - br, 1) : QStringLiteral("—"));
    perfStats_["Max drawdown"]->setText(pctSpan(an::maxDrawdown(s.value) * 100, 1));
    const double sh = an::sharpe(an::returns(s.value), kRiskFree, kPerfRanges.value(perfRange_->current()) == "5y" ? 52 : 252);
    perfStats_["Sharpe"]->setText(std::isfinite(sh) ? minusSign(QString::number(sh, 'f', 2)) : QStringLiteral("—"));
}

void PortfolioTab::renderRisk() {
    const auto& hs = Portfolio::instance().holdings();
    while (auto* it = flags_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    if (hs.isEmpty()) {
        matrix_->setData({}, {});
        riskNote_->setText("Import holdings to see risk.");
        return;
    }
    riskNote_->clear();
    // Weights by symbol (holdings of one company across accounts add up).
    QMap<QString, double> val;
    QMap<QString, QString> label;
    double total = 0, dy = 0;
    for (const auto& h : hs) {
        val[h.yahoo.toUpper()] += h.value();
        label[h.yahoo.toUpper()] = h.symbol.section('-', 0, 0);
        total += h.value();
        dy += h.value() * Profiles::instance().get(h.yahoo).dividendYield;
    }
    QVector<QPair<QString, double>> w;
    for (auto it = val.begin(); it != val.end(); ++it)
        w.push_back({it.key(), total > 0 ? it.value() / total : 0});
    std::sort(w.begin(), w.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    QVector<double> ws;
    for (const auto& x : w)
        ws << x.second;
    const double top2 = (w.size() > 0 ? w[0].second : 0) + (w.size() > 1 ? w[1].second : 0);
    riskStats_["Top-2 weight"]->setText(pct(top2 * 100, 1, false));
    riskStats_["HHI"]->setText(QString::number(an::hhi(ws), 'f', 2));
    riskStats_["Div. yield (wtd)"]->setText(total > 0 && dy > 0 ? pct(dy / total * 100, 1, false) : QStringLiteral("—"));

    QStringList flags;
    if (w.size() >= 2 && top2 > 0.5)
        flags << QString("Top 2 over 50%");
    QMap<QString, double> bySector;
    for (const auto& h : hs) {
        const QString sec = Profiles::instance().get(h.yahoo).sector;
        if (!sec.isEmpty())
            bySector[sec] += h.value();
    }
    for (auto it = bySector.begin(); it != bySector.end(); ++it)
        if (total > 0 && it.value() / total > 0.35)
            flags << QString("%1 over 35%").arg(it.key());

    const auto& ys = yearSeries_;
    if (ys.ok()) {
        const double var = an::historicalVaR(an::returns(ys.value), 0.95);
        riskStats_["1D VaR (95%)"]->setText(std::isfinite(var) ? fmt::money(var * total, "INR", 0) : QStringLiteral("—"));
        QStringList labels;
        QVector<QVector<double>> rets;
        for (const auto& x : w.mid(0, 6)) {
            const auto px = ys.prices.value(x.first);
            if (px.size() < 30)
                continue;
            labels << label.value(x.first);
            rets << an::returns(px);
        }
        QVector<QVector<double>> m(labels.size(), QVector<double>(labels.size(), 1.0));
        double worst = 0;
        QString pair;
        for (int i = 0; i < labels.size(); ++i)
            for (int j = 0; j < labels.size(); ++j)
                if (i != j) {
                    const double c = an::correlation(rets[i], rets[j]);
                    m[i][j] = std::isfinite(c) ? c : 0;
                    if (i < j && c > worst) {
                        worst = c;
                        pair = labels[i] + "–" + labels[j];
                    }
                }
        matrix_->setData(labels, m);
        if (worst > 0.8)
            flags << QString("%1 move together (%2)").arg(pair).arg(worst, 0, 'f', 2);
    } else {
        riskStats_["1D VaR (95%)"]->setText(QStringLiteral("—"));
    }
    for (const auto& f : flags.mid(0, 3))
        flags_->addWidget(chip(f, ChipKind::Down));
    if (!flags.isEmpty()) {
        auto* c = chip(QString("%1 flag%2").arg(flags.size()).arg(flags.size() == 1 ? "" : "s"));
        flags_->insertWidget(0, c);
    }
}

void PortfolioTab::syncBrokers() {
    QStringList started, ended;
    for (auto* b : Brokers::all()) {
        if (!b->configured())
            continue;
        if (!b->sessionActive()) {
            ended << b->name();
            continue;
        }
        started << b->name();
        b->fetchHoldings([this, b](const QVector<Holding>& list, const QString& err) {
            if (!err.isEmpty()) {
                status_->setText(b->name() + ": " + err);
                return;
            }
            Portfolio::instance().replaceSource(b->id(), list);
            status_->setText(QString("%1: %2 holdings").arg(b->name()).arg(list.size()));
            Portfolio::instance().refreshPrices();
        });
    }
    QString msg;
    if (!started.isEmpty())
        msg = "Syncing " + started.join(", ") + "… ";
    if (!ended.isEmpty())
        msg += "Sign in again in Settings: " + ended.join(", ");
    if (msg.isEmpty())
        msg = "No broker connected · Settings › Brokers";
    status_->setText(msg);
}

void PortfolioTab::addManual() {
    QDialog d(this);
    d.setWindowTitle("Add a holding");
    auto* f = new QFormLayout(&d);
    f->setContentsMargins(20, 18, 20, 16);
    f->setSpacing(10);
    auto* sym = new QLineEdit;
    sym->setPlaceholderText("INFY, INFY.NS or AAPL");
    auto* ex = new QComboBox;
    ex->addItems({"NSE", "BSE", "Other (symbol as typed)"});
    auto* qty = new QDoubleSpinBox;
    qty->setRange(0, 1e9);
    qty->setDecimals(3);
    auto* avg = new QDoubleSpinBox;
    avg->setRange(0, 1e9);
    avg->setDecimals(2);
    f->addRow("Symbol", sym);
    f->addRow("Exchange", ex);
    f->addRow("Quantity", qty);
    f->addRow("Average price", avg);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    f->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted || sym->text().trimmed().isEmpty() || qty->value() <= 0)
        return;
    Holding h;
    h.symbol = sym->text().trimmed().toUpper();
    h.exchange = ex->currentIndex() == 0 ? "NSE" : ex->currentIndex() == 1 ? "BSE" : "";
    h.yahoo = MarketData::yahooSymbol(h.symbol, h.exchange);
    h.qty = qty->value();
    h.avg = avg->value();
    Portfolio::instance().addManual(h);
    Portfolio::instance().refreshPrices();
}

} // namespace tickora::ui
