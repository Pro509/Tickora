// Tickora — AGPL-3.0
#include "ui/HomeTab.h"

#include "analytics/Analytics.h"
#include "analytics/History.h"
#include "core/Format.h"
#include "core/Theme.h"
#include "data/Portfolio.h"
#include "data/Profiles.h"
#include "data/Universe.h"
#include "ui/kit/Charts.h"
#include "ui/kit/Kit.h"

#include <QDesktopServices>
#include <QGridLayout>
#include <QHeaderView>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QSet>
#include <QResizeEvent>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

namespace {
const QStringList kRanges = {"1d", "5d", "1mo", "6mo", "1y", "5y"};

// A row that opens something when clicked or when Enter is pressed on it.
class ClickRow : public QFrame {
  public:
    explicit ClickRow(std::function<void()> fn) : fn_(std::move(fn)) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }

  protected:
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && rect().contains(e->pos()))
            fn_();
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space)
            fn_();
        else
            QFrame::keyPressEvent(e);
    }

  private:
    std::function<void()> fn_;
};

bool nseOpen(const QDateTime& nowIst) {
    const int dow = nowIst.date().dayOfWeek();
    const QTime t = nowIst.time();
    return dow <= 5 && t >= QTime(9, 15) && t <= QTime(15, 30);
}

QString signedMoney(double v) {
    return minusSign((v > 0 ? "+" : v < 0 ? "-" : "") + fmt::currencySymbol("INR") + fmt::number(std::abs(v), 0));
}

QLabel* statValue(QHash<QString, QLabel*>& map, const QString& key, QGridLayout* g, int col) {
    auto* k = new QLabel(key);
    k->setObjectName("kpiLabel");
    auto* v = new QLabel(QStringLiteral("—"));
    v->setStyleSheet("font-weight: 600;");
    g->addWidget(k, 0, col);
    g->addWidget(v, 1, col);
    map.insert(key, v);
    return v;
}
} // namespace

HomeTab::HomeTab(QWidget* parent) : TabBase(parent) {
    const QDateTime ist = QDateTime::currentDateTime().toTimeZone(QTimeZone("Asia/Kolkata"));
    auto* v = pageLayout(this, "Today", ist.toString("dddd, d MMMM") + (nseOpen(ist) ? " · Market open" : " · Market closed"));
    if (auto* tb = toolbar()) {
        auto* st = chip(nseOpen(ist) ? QString("● NSE open · closes 15:30") : QString("● NSE closed · opens 09:15"),
                        nseOpen(ist) ? ChipKind::Up : ChipKind::Plain);
        tb->center()->addWidget(st);
    }

    // Insight line: one sentence, numbers coloured, and a way to ask why.
    auto* ic = new KCard;
    auto* ir = new QHBoxLayout;
    ir->setSpacing(10);
    auto* sparkIcon = new QLabel;
    sparkIcon->setPixmap(iconPixmap("spark", color(Accent), 18));
    insight_ = new QLabel(QStringLiteral("Reading the market…"));
    insight_->setTextFormat(Qt::RichText);
    insight_->setWordWrap(true);
    auto* why = button("Ask why");
    connect(why, &QPushButton::clicked, this,
            [this] { emit askAiRequested("What moved the Indian market today, which sectors led and lagged, and how did that affect my holdings?"); });
    ir->addWidget(sparkIcon, 0, Qt::AlignTop);
    ir->addWidget(insight_, 1);
    ir->addWidget(why, 0, Qt::AlignVCenter);
    ic->body()->addLayout(ir);
    v->addWidget(ic);

    // Index tiles.
    tilesGrid_ = new QGridLayout;
    tilesGrid_->setSpacing(10);
    for (const auto& d : universe::todayStrip()) {
        auto* f = new ClickRow([this, s = d.symbol] { emit openStockRequested(s); });
        f->setObjectName("card");
        f->setAccessibleName(d.label);
        auto* fl = new QGridLayout(f);
        fl->setContentsMargins(12, 9, 12, 10);
        fl->setVerticalSpacing(2);
        Tile t;
        t.symbol = d.symbol;
        t.name = new QLabel(d.label);
        t.name->setObjectName("kpiLabel");
        t.value = new QLabel(QStringLiteral("—"));
        t.value->setStyleSheet(QString("font-size: %1px; font-weight: 600;").arg(baseFontPx() + 3));
        t.change = new QLabel;
        t.change->setTextFormat(Qt::RichText);
        t.change->setObjectName("cardSub");
        t.spark = new Sparkline;
        t.spark->setFixedSize(58, 26);
        fl->addWidget(t.name, 0, 0, 1, 2);
        fl->addWidget(t.value, 1, 0);
        fl->addWidget(t.change, 2, 0);
        fl->addWidget(t.spark, 1, 1, 2, 1, Qt::AlignRight | Qt::AlignBottom);
        tiles_ << t;
        tilesGrid_->addWidget(f, 0, tiles_.size() - 1);
    }
    v->addLayout(tilesGrid_);

    grid_ = new QGridLayout;
    grid_->setSpacing(14);

    // ── NIFTY 50 chart ──
    auto* cc = new KCard("NIFTY 50");
    chartCard_ = cc;
    range_ = new Segmented({"1D", "5D", "1M", "6M", "1Y", "5Y"}, 0);
    mode_ = new Segmented({"Line", "Candles"}, 0);
    cc->addHeaderWidget(range_);
    cc->addHeaderWidget(mode_);
    auto* pr = new QHBoxLayout;
    pr->setSpacing(10);
    nPrice_ = new QLabel(QStringLiteral("—"));
    nPrice_->setObjectName("bigValue");
    nChange_ = new QLabel;
    nChange_->setTextFormat(Qt::RichText);
    nChange_->setStyleSheet(QString("font-size: %1px; font-weight: 500;").arg(baseFontPx() + 1));
    nWhen_ = new QLabel;
    nWhen_->setObjectName("cardSub");
    legend_ = new QLabel;
    legend_->setObjectName("cardSub");
    legend_->setTextFormat(Qt::RichText);
    pr->addWidget(nPrice_, 0, Qt::AlignBaseline);
    pr->addWidget(nChange_, 0, Qt::AlignBaseline);
    pr->addWidget(nWhen_, 0, Qt::AlignBaseline);
    pr->addStretch();
    pr->addWidget(legend_, 0, Qt::AlignBaseline);
    cc->body()->addLayout(pr);
    chart_ = new PriceChart;
    chart_->setName("NIFTY 50");
    chart_->setMinimumHeight(250);
    chart_->setMessage("Loading…");
    cc->body()->addWidget(chart_, 1);
    auto* sg = new QGridLayout;
    sg->setHorizontalSpacing(18);
    sg->setVerticalSpacing(1);
    int col = 0;
    for (const char* k : {"Open", "High", "Low", "Prev close", "52W high", "52W low"})
        statValue(stats_, k, sg, col++);
    cc->body()->addLayout(sg);
    breadth_ = new StackBar;
    breadthText_ = new QLabel;
    breadthText_->setObjectName("cardSub");
    breadthText_->setTextFormat(Qt::RichText);
    auto* br = new QHBoxLayout;
    br->addWidget(breadthText_);
    br->addWidget(breadth_, 1);
    cc->body()->addLayout(br);
    connect(range_, &Segmented::changed, this, [this](int) { loadChart(); });
    connect(mode_, &Segmented::changed, this, [this](int m) { chart_->setMode(m == 1 ? PriceChart::Candles : PriceChart::Line); });

    // ── Portfolio ──
    auto* pc = new KCard("Portfolio");
    pfCard_ = pc;
    pCount_ = new QLabel;
    pCount_->setObjectName("cardSub");
    pc->addHeaderWidget(pCount_);
    pBody_ = new QWidget;
    auto* pb = new QVBoxLayout(pBody_);
    pb->setContentsMargins(0, 0, 0, 0);
    pb->setSpacing(8);
    pValue_ = new QLabel(QStringLiteral("—"));
    pValue_->setObjectName("bigValue");
    pb->addWidget(pValue_);
    auto* kr = new QGridLayout;
    kr->setHorizontalSpacing(18);
    kr->setVerticalSpacing(1);
    auto* l1 = new QLabel("Day P&L");
    auto* l2 = new QLabel("Unrealised");
    for (auto* l : {l1, l2})
        l->setObjectName("kpiLabel");
    pDay_ = new QLabel;
    pUnreal_ = new QLabel;
    for (auto* l : {pDay_, pUnreal_}) {
        l->setTextFormat(Qt::RichText);
        l->setStyleSheet("font-weight: 600;");
    }
    kr->addWidget(l1, 0, 0);
    kr->addWidget(l2, 0, 1);
    kr->addWidget(pDay_, 1, 0);
    kr->addWidget(pUnreal_, 1, 1);
    kr->setColumnStretch(2, 1);
    pb->addLayout(kr);
    pb->addSpacing(4);
    pb->addWidget(sectionHead("Day attribution"));
    attrib_ = new BarList;
    pb->addWidget(attrib_);
    pb->addSpacing(4);
    sectorsBar_ = new StackBar;
    pb->addWidget(sectorsBar_);
    pChips_ = new QHBoxLayout;
    pChips_->setSpacing(6);
    pChips_->addStretch();
    pb->addLayout(pChips_);
    pb->addStretch();
    pc->body()->addWidget(pBody_);
    pEmpty_ = label("No holdings yet.", "note", true);
    auto* imp = prominent("Import holdings");
    connect(imp, &QPushButton::clicked, this, &TabBase::importRequested);
    auto* emptyBox = new QWidget;
    auto* eb = new QVBoxLayout(emptyBox);
    eb->setContentsMargins(0, 0, 0, 0);
    eb->addWidget(pEmpty_);
    eb->addWidget(imp, 0, Qt::AlignLeft);
    eb->addStretch();
    pc->body()->addWidget(emptyBox);
    connect(&Portfolio::instance(), &Portfolio::changed, emptyBox,
            [emptyBox] { emptyBox->setVisible(Portfolio::instance().holdings().isEmpty()); });
    emptyBox->setVisible(Portfolio::instance().holdings().isEmpty());

    // ── Sectors ──
    auto* sc = new KCard("Sectors");
    secCard_ = sc;
    secMode_ = new Segmented({"NIFTY", "Holdings"}, 0);
    sc->addHeaderWidget(secMode_);
    heat_ = new Treemap;
    heat_->setMinimumHeight(220);
    sc->body()->addWidget(heat_, 1);
    auto* lg = new QHBoxLayout;
    lg->addWidget(label(minusSign("-2%"), "cardSub"));
    auto* scale = new StackBar;
    scale->setSegments({{"", 1, heat(-2)}, {"", 1, heat(-0.7)}, {"", 1, heat(0.7)}, {"", 1, heat(2)}}, false);
    lg->addWidget(scale, 1);
    lg->addWidget(label("+2%", "cardSub"));
    sc->body()->addLayout(lg);
    connect(secMode_, &Segmented::changed, this, [this](int) { renderSectors(); });
    connect(heat_, &Treemap::activated, this, [this](const QString& id) {
        if (secMode_->current() == 1)
            emit openStockRequested(id);
    });

    // ── Movers ──
    auto* mc = new KCard("NIFTY 50 movers");
    movCard_ = mc;
    movMode_ = new Segmented({"Gainers", "Losers", "Volume"}, 0);
    mc->addHeaderWidget(movMode_);
    movers_ = table({"Symbol", "LTP", "Chg", "Vol"});
    movers_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    movers_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    movers_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (int c = 1; c < 4; ++c)
        movers_->horizontalHeaderItem(c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    movers_->horizontalHeaderItem(3)->setToolTip("Today's volume against the 20-day average");
    mc->body()->addWidget(movers_);
    auto* mnote = label("", "cardSub");
    mnote->setTextFormat(Qt::RichText);
    mnote->setText(QString("<span style='color:%1'>●</span> In your portfolio · Vol × 20-day average").arg(hex(Accent)));
    mc->body()->addWidget(mnote);
    mc->body()->addStretch();
    connect(movMode_, &Segmented::changed, this, [this](int) { renderMovers(); });
    connect(movers_, &QTableWidget::cellActivated, this,
            [this](int r, int) { emit openStockRequested(movers_->item(r, 0)->data(Qt::UserRole).toString()); });
    connect(movers_, &QTableWidget::cellClicked, this,
            [this](int r, int) { emit openStockRequested(movers_->item(r, 0)->data(Qt::UserRole).toString()); });

    // ── News ──
    auto* nc = new KCard("News");
    newsCard_ = nc;
    newsMode_ = new Segmented({"My holdings", "All"}, 0);
    nc->addHeaderWidget(newsMode_);
    newsBox_ = new QVBoxLayout;
    newsBox_->setSpacing(0);
    nc->body()->addLayout(newsBox_);
    nc->body()->addStretch();
    connect(newsMode_, &Segmented::changed, this, [this](int) { renderNews(); });

    v->addLayout(grid_);
    v->addStretch();
    relayout();

    connect(&Portfolio::instance(), &Portfolio::changed, this, [this] { refreshCards(); });
    connect(&Portfolio::instance(), &Portfolio::pricesUpdated, this, [this] {
        refreshCards();
        renderInsight();
        renderSectors();
        renderMovers();
    });
    connect(&Profiles::instance(), &Profiles::updated, this, [this] {
        refreshCards();
        renderSectors();
    });
    auto* t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] {
        if (isVisible()) {
            loadStrip();
            loadSectors();
        }
    });
    t->start(60000);
}

void HomeTab::resizeEvent(QResizeEvent* e) {
    TabBase::resizeEvent(e);
    relayout();
}

void HomeTab::relayout() {
    const bool narrow = width() < 1180;
    if (narrow == narrow_ && grid_->count() > 0)
        return;
    narrow_ = narrow;
    for (QWidget* w : {chartCard_, pfCard_, secCard_, movCard_, newsCard_})
        grid_->removeWidget(w);
    for (int c = 0; c < 6; ++c)
        grid_->setColumnStretch(c, 0);
    if (narrow) {
        // Two columns: chart over everything, then pairs.
        grid_->addWidget(chartCard_, 0, 0, 1, 2);
        grid_->addWidget(pfCard_, 1, 0);
        grid_->addWidget(secCard_, 1, 1);
        grid_->addWidget(movCard_, 2, 0);
        grid_->addWidget(newsCard_, 2, 1);
        grid_->setColumnStretch(0, 1);
        grid_->setColumnStretch(1, 1);
    } else {
        grid_->addWidget(chartCard_, 0, 0, 1, 2);
        grid_->addWidget(pfCard_, 0, 2);
        grid_->addWidget(secCard_, 1, 0);
        grid_->addWidget(movCard_, 1, 1);
        grid_->addWidget(newsCard_, 1, 2);
        for (int c = 0; c < 3; ++c)
            grid_->setColumnStretch(c, 1);
    }
    // Index tiles: six across when there is room, otherwise three by two.
    const int perRow = width() < 1180 ? 3 : 6;
    QList<QWidget*> tiles;
    for (int i = 0; i < tilesGrid_->count(); ++i)
        tiles << tilesGrid_->itemAt(i)->widget();
    for (auto* w : tiles)
        tilesGrid_->removeWidget(w);
    for (int c = 0; c < 6; ++c)
        tilesGrid_->setColumnStretch(c, 0);
    for (int i = 0; i < tiles.size(); ++i)
        tilesGrid_->addWidget(tiles[i], i / perRow, i % perRow);
    for (int c = 0; c < perRow; ++c)
        tilesGrid_->setColumnStretch(c, 1);
}

void HomeTab::activated() {
    refreshCards();
    if (QDateTime::currentSecsSinceEpoch() - lastLoad_ < 30)
        return;
    lastLoad_ = QDateTime::currentSecsSinceEpoch();
    loadStrip();
    loadChart();
    loadSectors();
    loadMovers();
    loadNews();
    Portfolio::instance().refreshPrices();
    QStringList syms;
    for (const auto& h : Portfolio::instance().holdings())
        syms << h.yahoo;
    Profiles::instance().ensure(syms, this, [] {});
    if (!Portfolio::instance().holdings().isEmpty())
        History::instance().load("1y", this, [this](const PortfolioSeries&) { refreshCards(); });
}

void HomeTab::loadStrip() {
    QStringList syms;
    for (const auto& t : tiles_)
        syms << t.symbol;
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        strip_ = q;
        for (auto& t : tiles_) {
            const auto it = q.find(t.symbol);
            if (it == q.end() || !it->valid) {
                t.value->setText(QStringLiteral("—"));
                t.change->setText(dim("No data"));
                continue;
            }
            t.value->setText(fmt::number(it->price, 2));
            t.change->setText(pctSpan(it->changePct()));
        }
        const auto n = q.value("^NSEI");
        if (n.valid) {
            stats_["Open"]->setText(n.open > 0 ? fmt::number(n.open) : QStringLiteral("—"));
            stats_["High"]->setText(n.dayHigh > 0 ? fmt::number(n.dayHigh) : QStringLiteral("—"));
            stats_["Low"]->setText(n.dayLow > 0 ? fmt::number(n.dayLow) : QStringLiteral("—"));
            stats_["Prev close"]->setText(fmt::number(n.prevClose));
            stats_["52W high"]->setText(fmt::number(n.high52));
            stats_["52W low"]->setText(fmt::number(n.low52));
            nPrice_->setText(fmt::number(n.price));
            nChange_->setText(signedSpan(n.change(), (n.change() > 0 ? "+" : "") + fmt::number(n.change())) + "&nbsp;&nbsp;" +
                              pctSpan(n.changePct()));
            if (n.time > 0)
                nWhen_->setText(QDateTime::fromSecsSinceEpoch(n.time).toTimeZone(QTimeZone("Asia/Kolkata")).toString("'Last ·' d MMM HH:mm 'IST'"));
        }
        renderInsight();
    });
    for (auto& t : tiles_) {
        MarketData::instance().history(t.symbol, "1d", this, [sp = t.spark](const Series& s) { sp->setValues(s.close); });
    }
}

void HomeTab::loadChart() {
    const QString range = kRanges.value(range_->current(), "1d");
    chart_->setMessage("Loading…");
    MarketData::instance().history("^NSEI", range, this, [this, range](const Series& s) {
        if (range != kRanges.value(range_->current()))
            return;
        if (s.close.size() < 2) {
            chart_->setMessage(s.error.isEmpty() ? QString("No data") : s.error);
            return;
        }
        chart_->setSeries(s.t, s.close, s.open, s.high, s.low);
        chart_->setTimeFormat(range == "1d" ? "HH:mm" : range == "5y" ? "MMM yy" : "d MMM");
        QVector<Overlay> ov;
        QString leg = QString("<span style='color:%1'>━</span> Price").arg(hex(s.close.last() >= s.close.first() ? Up : Down));
        if (range == "1d") {
            // VWAP from the session's bars, when the feed gives volume.
            double pv = 0, vv = 0;
            QVector<double> vwap;
            for (int i = 0; i < s.close.size(); ++i) {
                const double tp = (s.high.value(i) + s.low.value(i) + s.close[i]) / 3.0;
                pv += tp * s.volume.value(i);
                vv += s.volume.value(i);
                vwap << (vv > 0 ? pv / vv : std::nan(""));
            }
            if (vv > 0) {
                ov.push_back({"VWAP", vwap, color(Accent), true});
                leg += QString("&nbsp;&nbsp;<span style='color:%1'>╍</span> VWAP").arg(hex(Accent));
            }
            const auto n = strip_.value("^NSEI");
            chart_->setRefLine(n.valid ? n.prevClose : std::nan(""), "Prev close");
            if (n.valid)
                leg += QString("&nbsp;&nbsp;<span style='color:%1'>┄</span> Prev close %2").arg(hex(TextDim), fmt::number(n.prevClose));
        } else {
            chart_->setRefLine(std::nan(""), {});
        }
        chart_->setOverlays(ov);
        legend_->setText(leg);
    });
}

void HomeTab::loadSectors() {
    QStringList syms;
    for (const auto& s : universe::sectors())
        syms << s.symbol;
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        sectors_ = q;
        renderSectors();
        renderInsight();
    });
}

void HomeTab::loadMovers() {
    MarketData::instance().quotes(universe::nifty50(), this, [this](const QHash<QString, Quote>& q) {
        nifty_ = q;
        renderMovers();
    });
}

void HomeTab::loadNews() {
    News::instance().fetchAll(this, [this](const QVector<NewsItem>& items, const QStringList&) {
        news_ = items;
        renderNews();
    });
}

void HomeTab::refreshCards() {
    const auto& hs = Portfolio::instance().holdings();
    const bool any = !hs.isEmpty();
    pBody_->setVisible(any);
    const auto t = Portfolio::instance().totals();
    pCount_->setText(any ? QString("%1 holdings").arg(hs.size()) : QString());
    if (!any)
        return;
    pValue_->setText(fmt::money(t.value, "INR", 0));
    pDay_->setText(signedSpan(t.day, signedMoney(t.day)) + "&nbsp;" + pctSpan(t.dayPct()));
    pUnreal_->setText(signedSpan(t.pnl, signedMoney(t.pnl)) + "&nbsp;" + pctSpan(t.pnlPct()));

    auto sorted = hs;
    std::sort(sorted.begin(), sorted.end(), [](const Holding& a, const Holding& b) { return a.dayChange() > b.dayChange(); });
    QVector<BarRow> rows;
    for (int i = 0; i < sorted.size(); ++i) {
        if (sorted.size() > 6 && i >= 3 && i < sorted.size() - 3)
            continue; // best three and worst three
        const auto& h = sorted[i];
        rows.push_back({h.symbol, h.dayChange(), signedMoney(h.dayChange())});
    }
    attrib_->setRows(rows);

    // Sector split from company profiles.
    QMap<QString, double> bySector;
    for (const auto& h : hs) {
        const auto p = Profiles::instance().get(h.yahoo);
        bySector[p.sector.isEmpty() ? QString("Other") : p.sector] += h.value();
    }
    QVector<QPair<QString, double>> secs;
    for (auto it = bySector.begin(); it != bySector.end(); ++it)
        secs.push_back({it.key(), it.value()});
    std::sort(secs.begin(), secs.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    QVector<Slice> sl;
    for (int i = 0; i < secs.size(); ++i)
        sl.push_back({secs[i].first, secs[i].second, category(i)});
    sectorsBar_->setSegments(sl.mid(0, 4));

    while (pChips_->count() > 1) {
        auto* it = pChips_->takeAt(0);
        delete it->widget();
        delete it;
    }
    // Beta needs the year of history that activated() loads; the chip appears once it is in.
    if (const PortfolioSeries* ps = History::instance().peek("1y"); ps && ps->ok()) {
        const double b = an::beta(an::returns(ps->value), an::returns(ps->bench));
        if (std::isfinite(b)) {
            auto* c = chip(QString("Beta %1").arg(b, 0, 'f', 2));
            c->setToolTip("How much the holdings moved with NIFTY 50 over the last year (1.00 = in step)");
            pChips_->insertWidget(pChips_->count() - 1, c);
        }
    }
    const double x = History::xirr();
    if (std::isfinite(x))
        pChips_->insertWidget(pChips_->count() - 1, chip(QString("XIRR %1%").arg(x * 100, 0, 'f', 1)));
}

void HomeTab::renderInsight() {
    const auto n = strip_.value("^NSEI");
    if (!n.valid) {
        insight_->setText(dim("Market data is offline. Prices return when the connection does."));
        return;
    }
    QString s = QString("<b>NIFTY 50</b> %1").arg(pctSpan(n.changePct()));
    const auto defs = universe::sectors();
    QString best, worst;
    double bv = -1e9, wv = 1e9;
    for (const auto& d : defs) {
        const auto q = sectors_.value(d.symbol);
        if (!q.valid)
            continue;
        if (q.changePct() > bv) {
            bv = q.changePct();
            best = d.label;
        }
        if (q.changePct() < wv) {
            wv = q.changePct();
            worst = d.label;
        }
    }
    if (!best.isEmpty() && best != worst)
        s += QString(": <b>%1</b> %2 led, <b>%3</b> %4 lagged.").arg(best.toHtmlEscaped(), pctSpan(bv), worst.toHtmlEscaped(), pctSpan(wv));
    else
        s += ".";
    if (!Portfolio::instance().holdings().isEmpty()) {
        const auto t = Portfolio::instance().totals();
        const double diffBps = (t.dayPct() - n.changePct()) * 100;
        s += QString(" Your holdings %1, %2 NIFTY by %3 bps.")
                 .arg(pctSpan(t.dayPct()), diffBps >= 0 ? "ahead of" : "behind")
                 .arg(std::abs(diffBps), 0, 'f', 0);
    }
    insight_->setText(s);
}

void HomeTab::renderSectors() {
    QVector<TreeItem> items;
    if (secMode_->current() == 0) {
        for (const auto& d : universe::sectors()) {
            const auto q = sectors_.value(d.symbol);
            if (q.valid)
                items.push_back({d.symbol, d.label, 1.0, q.changePct()});
        }
    } else {
        for (const auto& h : Portfolio::instance().holdings()) {
            const double pct = h.prevClose > 0 && h.ltp > 0 ? (h.ltp / h.prevClose - 1) * 100 : 0;
            items.push_back({h.yahoo, h.symbol, std::max(1.0, h.value()), pct});
        }
    }
    heat_->setItems(items);
}

void HomeTab::renderMovers() {
    QVector<Quote> qs;
    for (const auto& q : nifty_)
        if (q.valid)
            qs << q;
    const int mode = movMode_->current();
    if (mode == 0)
        std::sort(qs.begin(), qs.end(), [](const Quote& a, const Quote& b) { return a.changePct() > b.changePct(); });
    else if (mode == 1)
        std::sort(qs.begin(), qs.end(), [](const Quote& a, const Quote& b) { return a.changePct() < b.changePct(); });
    else
        std::sort(qs.begin(), qs.end(), [](const Quote& a, const Quote& b) {
            const double ra = a.avgVolume > 0 ? a.volume / a.avgVolume : 0, rb = b.avgVolume > 0 ? b.volume / b.avgVolume : 0;
            return ra > rb;
        });
    QSet<QString> held;
    for (const auto& h : Portfolio::instance().holdings())
        held.insert(h.yahoo.toUpper());
    const int n = std::min<int>(qs.size(), 6);
    movers_->setRowCount(n);
    for (int r = 0; r < n; ++r) {
        const auto& q = qs[r];
        auto* s = cell(q.symbol.section('.', 0, 0), QColor(), false, true);
        s->setData(Qt::UserRole, q.symbol);
        if (held.contains(q.symbol.toUpper()))
            s->setData(DotRole, true);
        movers_->setItem(r, 0, s);
        movers_->setItem(r, 1, cell(fmt::number(q.price), QColor(), true));
        movers_->setItem(r, 2, cell(minusSign(fmt::percent(q.changePct())), fmt::changeColor(q.changePct()), true));
        const double ratio = q.avgVolume > 0 ? q.volume / q.avgVolume : 0;
        movers_->setItem(r, 3, cell(ratio > 0 ? QString::number(ratio, 'f', 1) + "×" : QStringLiteral("—"),
                                    ratio >= 1.5 ? color(Text) : color(TextMid), true));
    }
    fitTable(movers_);
    // Breadth: NIFTY 50 members up against down.
    int adv = 0, dec = 0;
    for (const auto& q : qs) {
        if (q.change() > 0)
            ++adv;
        else if (q.change() < 0)
            ++dec;
    }
    breadth_->setSegments({{"Advances", double(adv), color(Up)}, {"Declines", double(dec), color(Down)}}, false);
    breadthText_->setText(qs.isEmpty() ? QString()
                                       : QString("NIFTY 50 breadth&nbsp; <span style='color:%1'>%2 up</span> · "
                                                 "<span style='color:%3'>%4 down</span>")
                                             .arg(hex(Up))
                                             .arg(adv)
                                             .arg(hex(Down))
                                             .arg(dec));
}

void HomeTab::renderNews() {
    while (auto* it = newsBox_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    // Match headlines to holdings by symbol or the first word of the company name.
    QVector<QPair<QString, QString>> terms; // term, symbol
    for (const auto& h : Portfolio::instance().holdings()) {
        const QString sym = h.symbol.section('-', 0, 0);
        terms.push_back({sym, sym});
        const QString first = h.name.section(' ', 0, 0);
        if (first.size() >= 4 && !h.name.contains("Industries and Holdings"))
            terms.push_back({first, sym});
    }
    const bool mine = newsMode_->current() == 0;
    int shown = 0;
    for (const auto& n : news_) {
        QStringList tags;
        for (const auto& [term, sym] : terms) {
            const QRegularExpression re("\\b" + QRegularExpression::escape(term) + "\\b", QRegularExpression::CaseInsensitiveOption);
            if (re.match(n.title).hasMatch() && !tags.contains(sym))
                tags << sym;
        }
        if (mine && tags.isEmpty())
            continue;
        auto* row = new ClickRow([link = n.link] { QDesktopServices::openUrl(QUrl(link)); });
        row->setAccessibleName(n.title);
        auto* rl = new QVBoxLayout(row);
        rl->setContentsMargins(0, 7, 0, 7);
        rl->setSpacing(3);
        auto* t = new QLabel(n.title);
        t->setWordWrap(true);
        t->setStyleSheet("font-weight: 500;");
        auto* meta = new QHBoxLayout;
        meta->setSpacing(6);
        auto* m = label(QString("%1 · %2").arg(n.published.toLocalTime().toString("HH:mm"), n.source), "cardSub");
        meta->addWidget(m);
        meta->addStretch();
        for (const auto& tag : tags.mid(0, 3))
            meta->addWidget(chip(tag, ChipKind::Accent));
        rl->addWidget(t);
        rl->addLayout(meta);
        if (shown > 0) {
            auto* sep = new QFrame;
            sep->setFixedHeight(1);
            sep->setStyleSheet(QString("background: %1;").arg(hex(RowBorder)));
            newsBox_->addWidget(sep);
        }
        newsBox_->addWidget(row);
        if (++shown >= 5)
            break;
    }
    if (shown == 0)
        newsBox_->addWidget(label(news_.isEmpty() ? "Loading headlines…" : "No headlines about your holdings in the latest feeds.", "note", true));
}

} // namespace tickora::ui
