// Tickora — AGPL-3.0
#include "ui/StockTab.h"

#include "core/Format.h"
#include "core/Theme.h"
#include "data/News.h"
#include "data/Portfolio.h"
#include "data/Profiles.h"
#include "ui/kit/Charts.h"
#include "ui/kit/Kit.h"

#include <QDesktopServices>
#include <QGridLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QTimeZone>
#include <QUrl>
#include <cmath>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

namespace {
const QStringList kRanges = {"1d", "1mo", "6mo", "1y", "5y", "max"};

double raw(const QJsonObject& f, const char* mod, const char* key) {
    const auto v = f.value(mod).toObject().value(key);
    if (v.isObject())
        return v.toObject().contains("raw") ? v.toObject().value("raw").toDouble() : std::nan("");
    return v.isDouble() ? v.toDouble() : std::nan("");
}
QString fx(double v, int dec = 1) { return std::isfinite(v) ? minusSign(fmt::number(v, dec)) : QStringLiteral("—"); }
QString pc(double frac, int dec = 1) {
    return std::isfinite(frac) ? minusSign(QString::number(frac * 100, 'f', dec) + "%") : QStringLiteral("—");
}
QString moneyCompact(double v, const QString& cur) { return bigMoney(v, cur); }

struct StatDef {
    const char* key;
    const char* tip;
};
const StatDef kStats[] = {
    {"Market cap", "Share price × shares outstanding"},
    {"P/E (TTM)", "Price ÷ earnings per share over the last four quarters"},
    {"P/B", "Price ÷ book value (net assets) per share"},
    {"EPS (TTM)", "Profit per share over the last four quarters"},
    {"ROE", "Profit as a share of shareholders' equity"},
    {"Debt / Equity", "Borrowings for each rupee of shareholders' equity"},
    {"Div. yield", "Dividends over the last year ÷ price"},
    {"Beta", "How much the stock moves when the market moves 1% (from the data provider)"},
    {"Op. margin", "Operating profit as a share of revenue"},
    {"FCF yield", "Free cash flow ÷ market cap"},
    {"EV/EBITDA", "Enterprise value ÷ earnings before interest, tax, depreciation and amortisation"},
    {"Payout", "Share of profit paid out as dividends"},
};
} // namespace

StockTab::StockTab(QWidget* parent) : TabBase(parent) {
    auto* v = pageLayout(this, "Stock", QString());
    section_ = new Segmented({"Overview", "Financials", "News"}, 0);
    section_->hide();
    toolbar()->center()->addWidget(section_);
    connect(section_, &Segmented::changed, this, &StockTab::showSection);

    // ── Empty state: search and the stocks you follow ──
    empty_ = new KCard("Look up a company");
    auto* ec = static_cast<KCard*>(empty_);
    query_ = new QLineEdit;
    query_->setPlaceholderText("Infosys, TCS.NS, AAPL");
    query_->addAction(icon("search", color(TextDim), 14), QLineEdit::LeadingPosition);
    auto* go = prominent("Search");
    auto* row = new QHBoxLayout;
    row->addWidget(query_, 1);
    row->addWidget(go);
    ec->body()->addLayout(row);
    connect(go, &QPushButton::clicked, this, [this] { search(query_->text()); });
    connect(query_, &QLineEdit::returnPressed, this, [this] { search(query_->text()); });
    results_ = new QListWidget;
    results_->setMaximumHeight(260);
    results_->hide();
    auto pick = [this](QListWidgetItem* it) {
        const QString s = it->data(Qt::UserRole).toString();
        if (s.isEmpty())
            return;
        results_->hide();
        load(s);
    };
    connect(results_, &QListWidget::itemActivated, this, pick);
    connect(results_, &QListWidget::itemClicked, this, pick);
    ec->body()->addWidget(results_);
    ec->body()->addWidget(sectionHead("You follow"));
    picks_ = new QHBoxLayout;
    picks_->setSpacing(6);
    ec->body()->addLayout(picks_);
    v->addWidget(empty_);

    // ── Detail ──
    detail_ = new QWidget;
    auto* d = new QVBoxLayout(detail_);
    d->setContentsMargins(0, 0, 0, 0);
    d->setSpacing(14);

    auto* head = new KCard;
    auto* hl = new QHBoxLayout;
    hl->setSpacing(14);
    avatar_ = new QLabel("?");
    avatar_->setObjectName("avatar");
    avatar_->setFixedSize(44, 44);
    avatar_->setAlignment(Qt::AlignCenter);
    hl->addWidget(avatar_, 0, Qt::AlignTop);
    auto* names = new QVBoxLayout;
    names->setSpacing(3);
    name_ = new QLabel;
    name_->setStyleSheet(QString("font-size: %1px; font-weight: 700;").arg(baseFontPx() + 6));
    meta_ = label("", "cardSub");
    chips_ = new QHBoxLayout;
    chips_->setSpacing(6);
    auto* metaRow = new QHBoxLayout;
    metaRow->setSpacing(8);
    metaRow->addWidget(meta_);
    metaRow->addLayout(chips_);
    metaRow->addStretch();
    names->addWidget(name_);
    names->addLayout(metaRow);
    hl->addLayout(names, 1);
    auto* px = new QVBoxLayout;
    px->setSpacing(2);
    price_ = new QLabel(QStringLiteral("—"));
    price_->setObjectName("bigValue");
    change_ = new QLabel;
    change_->setTextFormat(Qt::RichText);
    when_ = label("", "cardSub");
    px->addWidget(price_, 0, Qt::AlignRight);
    px->addWidget(change_, 0, Qt::AlignRight);
    px->addWidget(when_, 0, Qt::AlignRight);
    hl->addLayout(px);
    head->body()->addLayout(hl);
    auto* facts = new QGridLayout;
    facts->setHorizontalSpacing(24);
    facts->setVerticalSpacing(2);
    auto lab = [](const QString& t) {
        auto* l = new QLabel(t);
        l->setObjectName("kpiLabel");
        return l;
    };
    dayRange_ = new RangeBar;
    yearRange_ = new RangeBar;
    volume_ = new QLabel(QStringLiteral("—"));
    volume_->setStyleSheet("font-weight: 600;");
    volume_->setTextFormat(Qt::RichText);
    position_ = new QLabel(QStringLiteral("—"));
    position_->setTextFormat(Qt::RichText);
    position_->setStyleSheet("font-weight: 600;");
    facts->addWidget(lab("Day range"), 0, 0);
    facts->addWidget(dayRange_, 1, 0);
    facts->addWidget(lab("Volume"), 0, 1);
    facts->addWidget(volume_, 1, 1);
    facts->addWidget(lab("52-week range"), 0, 2);
    facts->addWidget(yearRange_, 1, 2);
    facts->addWidget(lab("Your position"), 0, 3);
    facts->addWidget(position_, 1, 3);
    facts->setColumnStretch(0, 2);
    facts->setColumnStretch(2, 2);
    facts->setColumnStretch(3, 2);
    auto* actions = new QHBoxLayout;
    watch_ = button("Watchlist");
    watch_->setCheckable(true);
    auto* ask = prominent("Ask Tickora");
    ask->setIcon(icon("spark", color(AccentText), 14));
    actions->addWidget(watch_);
    actions->addWidget(ask);
    facts->addLayout(actions, 0, 4, 2, 1, Qt::AlignRight | Qt::AlignVCenter);
    head->body()->addLayout(facts);
    connect(watch_, &QPushButton::clicked, this, [this](bool on) {
        if (on)
            Portfolio::instance().addWatch(symbol_);
        else
            Portfolio::instance().removeWatch(symbol_);
        watch_->setIcon(icon("star", on ? color(Accent) : color(TextMid), 14));
    });
    connect(ask, &QPushButton::clicked, this, [this] {
        emit askAiRequested(QString("Give me a balanced overview of %1 (%2): what the business does, recent price "
                                    "performance, valuation against its history and peers, key risks, and recent news.")
                                .arg(display_, symbol_));
    });
    d->addWidget(head);

    auto* grid = new QGridLayout;
    grid->setSpacing(14);
    grid->setColumnStretch(0, 2);
    grid->setColumnStretch(1, 1);

    priceCard_ = new KCard("Price");
    range_ = new Segmented({"1D", "1M", "6M", "1Y", "5Y", "Max"}, 3);
    mode_ = new Segmented({"Line", "Candles"}, 0);
    sma_ = button("SMA 20");
    sma_->setCheckable(true);
    sma_->setToolTip("Average of the last 20 closes");
    priceCard_->addHeaderWidget(range_);
    priceCard_->addHeaderWidget(mode_);
    priceCard_->addHeaderWidget(sma_);
    chart_ = new PriceChart;
    chart_->setMinimumHeight(300);
    priceCard_->body()->addWidget(chart_, 1);
    connect(range_, &Segmented::changed, this, [this](int) { loadChart(); });
    connect(mode_, &Segmented::changed, this, [this](int m) { chart_->setMode(m == 1 ? PriceChart::Candles : PriceChart::Line); });
    connect(sma_, &QPushButton::toggled, this, [this](bool) { loadChart(); });
    grid->addWidget(priceCard_, 0, 0, 2, 1);

    statsCard_ = new KCard("Key stats");
    statsCard_->setSub("Hover a label to define it");
    auto* sg = new QGridLayout;
    sg->setHorizontalSpacing(14);
    sg->setVerticalSpacing(2);
    int i = 0;
    for (const auto& s : kStats) {
        auto* k = lab(s.key);
        k->setToolTip(s.tip);
        k->setCursor(Qt::WhatsThisCursor);
        auto* val = new QLabel(QStringLiteral("—"));
        val->setStyleSheet("font-weight: 600;");
        val->setTextFormat(Qt::RichText);
        sg->addWidget(k, (i / 3) * 2, i % 3);
        sg->addWidget(val, (i / 3) * 2 + 1, i % 3);
        sg->setRowMinimumHeight((i / 3) * 2 + 1, 24);
        stats_.insert(s.key, val);
        ++i;
    }
    statsCard_->body()->addLayout(sg);
    grid->addWidget(statsCard_, 0, 1);

    holdCard_ = new KCard("Ownership and events");
    holders_ = new StackBar;
    holdCard_->body()->addWidget(holders_);
    events_ = new QVBoxLayout;
    events_->setSpacing(6);
    holdCard_->body()->addLayout(events_);
    holdCard_->body()->addStretch();
    grid->addWidget(holdCard_, 1, 1);

    finCard_ = new KCard("Financials");
    finMode_ = new Segmented({"Quarterly", "Annual"}, 0);
    finCard_->addHeaderWidget(finMode_);
    auto* fk = new QGridLayout;
    fk->setHorizontalSpacing(24);
    fk->setVerticalSpacing(1);
    finRev_ = new QLabel(QStringLiteral("—"));
    finProfit_ = new QLabel(QStringLiteral("—"));
    finMargin_ = new QLabel(QStringLiteral("—"));
    fk->addWidget(lab("Revenue"), 0, 0);
    fk->addWidget(lab("Net profit"), 0, 1);
    fk->addWidget(lab("Net margin"), 0, 2);
    for (auto* l : {finRev_, finProfit_, finMargin_}) {
        l->setTextFormat(Qt::RichText);
        l->setStyleSheet("font-weight: 600;");
    }
    fk->addWidget(finRev_, 1, 0);
    fk->addWidget(finProfit_, 1, 1);
    fk->addWidget(finMargin_, 1, 2);
    fk->setColumnStretch(3, 1);
    finCard_->body()->addLayout(fk);
    fin_ = new ColumnChart;
    fin_->setMinimumHeight(170);
    finCard_->body()->addWidget(fin_, 1);
    auto* fl = label("", "cardSub");
    fl->setTextFormat(Qt::RichText);
    fl->setText(QString("<span style='color:%1'>■</span> Revenue&nbsp;&nbsp; <span style='color:%2'>■</span> Net profit")
                    .arg(hex(Accent), hex(Up)));
    finCard_->body()->addWidget(fl);
    connect(finMode_, &Segmented::changed, this, [this](int) { loadFinancials(); });
    grid->addWidget(finCard_, 2, 0);

    peerCard_ = new KCard("Peers");
    peers_ = table({"Company", "P/E", "1Y", "M. cap", "Price"});
    peers_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    peers_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    peers_->horizontalHeader()->setMinimumSectionSize(60);
    peers_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (int c = 1; c < 5; ++c)
        peers_->horizontalHeaderItem(c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(peers_, &QTableWidget::cellActivated, this, [this](int r, int) {
        const QString s = peers_->item(r, 0)->data(Qt::UserRole).toString();
        if (!s.isEmpty() && s != symbol_)
            load(s);
    });
    peerCard_->body()->addWidget(peers_);
    peerCard_->body()->addStretch();
    grid->addWidget(peerCard_, 2, 1);

    askCard_ = new KCard("Ask");
    askTitle_ = askCard_->titleLabel();
    askChips_ = new QGridLayout;
    askChips_->setHorizontalSpacing(6);
    askChips_->setVerticalSpacing(6);
    askCard_->body()->addLayout(askChips_);
    grid->addWidget(askCard_, 3, 0, 1, 2);

    newsCard_ = new KCard("News");
    news_ = new QListWidget;
    news_->setWordWrap(true);
    news_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // long headlines wrap, never scroll sideways
    news_->setResizeMode(QListView::Adjust);
    news_->setMinimumHeight(260);
    connect(news_, &QListWidget::itemActivated, this, [](QListWidgetItem* it) {
        const QString link = it->data(Qt::UserRole).toString();
        if (!link.isEmpty())
            QDesktopServices::openUrl(QUrl(link));
    });
    newsCard_->body()->addWidget(news_);
    grid->addWidget(newsCard_, 4, 0, 1, 2);

    d->addLayout(grid);
    detail_->hide();
    v->addWidget(detail_);
    v->addStretch();
    refreshPicks();
    connect(&Portfolio::instance(), &Portfolio::changed, this, [this] {
        refreshPicks();
        refreshPosition();
    });
}

void StockTab::showSection(int s) {
    priceCard_->setVisible(s == 0);
    statsCard_->setVisible(s == 0);
    holdCard_->setVisible(s == 0);
    askCard_->setVisible(s == 0);
    finCard_->setVisible(s != 2);
    peerCard_->setVisible(s != 2);
    newsCard_->setVisible(s != 1);
}

void StockTab::search(const QString& q0) {
    const QString q = q0.trimmed();
    if (q.isEmpty())
        return;
    detail_->hide();
    section_->hide();
    empty_->show();
    toolbar()->setTitle("Stock");
    toolbar()->setSub(QString());
    query_->setText(q);
    results_->clear();
    results_->addItem("Searching…");
    results_->show();
    MarketData::instance().search(q, this, [this, q](const QVector<SearchHit>& hits, const QVector<NewsHit>&, const QString& err) {
        results_->clear();
        if (hits.isEmpty()) {
            results_->addItem(err.isEmpty() ? "No matches for \"" + q + "\"" : "Search failed: " + err);
            return;
        }
        for (const auto& h : hits)
            if (h.symbol.compare(q, Qt::CaseInsensitive) == 0) {
                results_->hide();
                load(h.symbol);
                return;
            }
        for (const auto& h : hits) {
            auto* it = new QListWidgetItem(QString("%1  ·  %2  ·  %3 %4").arg(h.symbol, h.name, h.exchange, h.type));
            it->setData(Qt::UserRole, h.symbol);
            results_->addItem(it);
        }
    });
}

void StockTab::setStat(const QString& key, const QString& value) {
    if (auto* l = stats_.value(key))
        l->setText(value);
}

void StockTab::refreshPosition() {
    double qty = 0, inv = 0, val = 0;
    for (const auto& h : Portfolio::instance().holdings())
        if (h.yahoo.compare(symbol_, Qt::CaseInsensitive) == 0) {
            qty += h.qty;
            inv += h.invested();
            val += h.value();
        }
    if (qty <= 0)
        position_->setText(dim("Not held"));
    else
        position_->setText(QString("%1 %2 · %3").arg(fmt::money(val, "INR", 0),
                                                       signedSpan(val - inv, (val >= inv ? "+" : "-") + fmt::number(std::abs(val - inv), 0)),
                                                       dim(QString("%1 sh").arg(fmt::number(qty, 0)))));
    const bool watched = Portfolio::instance().watchlist().contains(symbol_, Qt::CaseInsensitive);
    watch_->setChecked(watched);
    watch_->setIcon(icon("star", watched ? color(Accent) : color(TextMid), 14));
}

void StockTab::load(const QString& symbol) {
    if (symbol.isEmpty())
        return;
    symbol_ = symbol.toUpper();
    display_ = symbol_;
    empty_->hide();
    detail_->show();
    section_->show();
    section_->setCurrent(0);
    showSection(0);
    toolbar()->setTitle(symbol_.section('.', 0, 0));
    toolbar()->setSub(QString());
    name_->setText(symbol_);
    avatar_->setText(symbol_.left(1));
    meta_->setText("Loading…");
    price_->setText(QStringLiteral("—"));
    change_->clear();
    when_->clear();
    while (auto* it = chips_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    for (auto* l : stats_)
        l->setText(QStringLiteral("—"));
    refreshPosition();
    holders_->setSegments({});
    while (auto* it = events_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    while (auto* it = askChips_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    const QString base = symbol_.section('.', 0, 0);
    askTitle_->setText(QString("Ask about %1").arg(base));
    int n = 0;
    for (const QString& q : {QString("Compare %1's margins with its peers over 8 quarters").arg(base),
                             QString("What drove %1's biggest move this year?").arg(base),
                             QString("Stress-test my portfolio for a 10% fall in %1").arg(base),
                             QString("Summarise %1's latest results").arg(base)}) {
        auto* b = chipButton(q);
        connect(b, &QPushButton::clicked, this, [this, q] { emit askAiRequested(q); });
        askChips_->addWidget(b, n / 2, n % 2, Qt::AlignLeft);
        ++n;
    }
    askChips_->setColumnStretch(2, 1);

    MarketData::instance().quote(symbol_, this, [this, sym = symbol_](const Quote& q) {
        if (sym != symbol_)
            return;
        if (!q.valid) {
            meta_->setText("No data: " + q.error);
            return;
        }
        currency_ = q.currency;
        display_ = q.name;
        name_->setText(q.name);
        toolbar()->setTitle(q.name);
        toolbar()->setSub(QString("%1 · %2").arg(q.symbol.section('.', 0, 0), q.exchange));
        avatar_->setText(q.name.left(1).toUpper());
        meta_->setText(QString("%1 · %2").arg(q.symbol.section('.', 0, 0), q.exchange));
        price_->setText(fmt::money(q.price, q.currency));
        change_->setText(signedSpan(q.change(), (q.change() > 0 ? "+" : "") + fmt::number(q.change())) + "&nbsp;&nbsp;" + pctSpan(q.changePct()));
        if (q.time > 0)
            when_->setText(QDateTime::fromSecsSinceEpoch(q.time).toLocalTime().toString("'Last ·' d MMM HH:mm"));
        dayRange_->set(q.dayLow, q.dayHigh, q.price, fmt::number(q.dayLow), fmt::number(q.dayHigh));
        yearRange_->set(q.low52, q.high52, q.price, fmt::number(q.low52), fmt::number(q.high52));
        const double ratio = q.avgVolume > 0 ? q.volume / q.avgVolume : 0;
        volume_->setText(fmt::compact(q.volume) + (ratio > 0 ? "&nbsp;" + dim(QString("%1× avg").arg(ratio, 0, 'f', 1)) : QString()));
        loadPeers();
    });
    MarketData::instance().fundamentals(symbol_, this, [this, sym = symbol_](const QJsonObject& f, const QString&) {
        if (sym != symbol_ || f.isEmpty())
            return;
        const auto p = f.value("assetProfile").toObject();
        if (!p.value("sector").toString().isEmpty())
            chips_->addWidget(chip(p.value("sector").toString()));
        const double mcap = raw(f, "price", "marketCap");
        const QString cur = f.value("price").toObject().value("currency").toString(currency_);
        if (cur == "INR" && std::isfinite(mcap))
            chips_->addWidget(chip(Profiles::capBucket(mcap)));
        setStat("Market cap", moneyCompact(mcap, cur));
        setStat("P/E (TTM)", fx(raw(f, "summaryDetail", "trailingPE")));
        setStat("P/B", fx(raw(f, "defaultKeyStatistics", "priceToBook")));
        const double eps = raw(f, "defaultKeyStatistics", "trailingEps");
        const double eg = raw(f, "financialData", "earningsGrowth");
        setStat("EPS (TTM)", std::isfinite(eps) ? fmt::currencySymbol(cur) + fx(eps, 2) +
                                                      (std::isfinite(eg) && eg != 0 ? "&nbsp;" + pctSpan(eg * 100, 1) : QString())
                                                : QStringLiteral("—"));
        // Some companies report in another currency than they trade in (Infosys reports in USD):
        // ratios that mix the two would be wrong, so they are left out.
        const QString finCur = f.value("financialData").toObject().value("financialCurrency").toString(cur);
        const bool mixed = !finCur.isEmpty() && !cur.isEmpty() && finCur != cur;
        setStat("ROE", pc(raw(f, "financialData", "returnOnEquity")));
        const double de = raw(f, "financialData", "debtToEquity");
        setStat("Debt / Equity", std::isfinite(de) ? fx(de / 100.0, 2) : QStringLiteral("—"));
        setStat("Div. yield", pc(raw(f, "summaryDetail", "dividendYield")));
        setStat("Beta", fx(raw(f, "summaryDetail", "beta"), 2));
        setStat("Op. margin", pc(raw(f, "financialData", "operatingMargins")));
        const double fcf = raw(f, "financialData", "freeCashflow");
        setStat("FCF yield", std::isfinite(fcf) && mcap > 0 && !mixed ? pc(fcf / mcap) : QStringLiteral("—"));
        setStat("EV/EBITDA", mixed ? QStringLiteral("—") : fx(raw(f, "defaultKeyStatistics", "enterpriseToEbitda")));
        if (mixed) {
            stats_.value("FCF yield")->setToolTip(QString("Reports in %1, trades in %2").arg(finCur, cur));
            stats_.value("EV/EBITDA")->setToolTip(QString("Reports in %1, trades in %2").arg(finCur, cur));
        }
        setStat("Payout", pc(raw(f, "summaryDetail", "payoutRatio"), 0));

        const double ins = raw(f, "majorHoldersBreakdown", "insidersPercentHeld");
        const double inst = raw(f, "majorHoldersBreakdown", "institutionsPercentHeld");
        if (std::isfinite(ins) || std::isfinite(inst)) {
            const double a = std::isfinite(ins) ? ins : 0, b = std::isfinite(inst) ? inst : 0;
            holders_->setSegments({{"Insiders", a, category(0)}, {"Institutions", b, category(2)}, {"Others", std::max(0.0, 1 - a - b), category(7)}});
        }
        // Upcoming and recent events.
        const auto cal = f.value("calendarEvents").toObject();
        auto addEvent = [this](const QDate& d, const QString& what) {
            if (!d.isValid())
                return;
            const qint64 days = QDate::currentDate().daysTo(d);
            auto* row = new QHBoxLayout;
            auto* date = new QLabel(d.toString("d MMM"));
            date->setFixedWidth(56);
            date->setStyleSheet("font-weight: 600;");
            row->addWidget(date);
            row->addWidget(new QLabel(what), 1);
            if (days >= 0)
                row->addWidget(chip(days == 0 ? QString("Today") : QString("In %1 days").arg(days), ChipKind::Accent));
            auto* w = new QWidget;
            row->setContentsMargins(0, 0, 0, 0);
            w->setLayout(row);
            events_->addWidget(w);
        };
        const auto ed = cal.value("earnings").toObject().value("earningsDate").toArray();
        if (!ed.isEmpty())
            addEvent(QDateTime::fromSecsSinceEpoch(ed.first().toObject().value("raw").toVariant().toLongLong()).date(), "Results");
        const double exd = raw(f, "calendarEvents", "exDividendDate");
        if (std::isfinite(exd))
            addEvent(QDateTime::fromSecsSinceEpoch(qint64(exd)).date(), "Ex-dividend");
    });
    loadChart();
    loadFinancials();
    news_->clear();
    news_->addItem("Loading news…");
    News::instance().forQuery(base, this, [this, sym = symbol_](const QVector<NewsItem>& items) {
        if (sym != symbol_)
            return;
        news_->clear();
        if (items.isEmpty())
            news_->addItem("No recent headlines found.");
        for (const auto& n : items) {
            auto* it = new QListWidgetItem(n.title + "\n" + n.source + " · " + ago(n.published));
            it->setData(Qt::UserRole, n.link);
            news_->addItem(it);
        }
    });
}

void StockTab::loadChart() {
    const QString range = kRanges.value(range_->current(), "1y");
    chart_->setMessage("Loading…");
    MarketData::instance().history(symbol_, range, this, [this, sym = symbol_, range](const Series& s) {
        if (sym != symbol_ || range != kRanges.value(range_->current()))
            return;
        if (s.close.size() < 2) {
            chart_->setMessage(s.error.isEmpty() ? QString("No data") : s.error);
            return;
        }
        lastSeries_ = s;
        chart_->setName(symbol_.section('.', 0, 0));
        chart_->setSeries(s.t, s.close, s.open, s.high, s.low);
        chart_->setTimeFormat(range == "1d" ? "HH:mm" : (range == "5y" || range == "max") ? "MMM yy" : "d MMM");
        QVector<Overlay> ov;
        if (sma_->isChecked() && s.close.size() > 20) {
            QVector<double> m(s.close.size(), std::nan(""));
            double sum = 0;
            for (int i = 0; i < s.close.size(); ++i) {
                sum += s.close[i];
                if (i >= 20)
                    sum -= s.close[i - 20];
                if (i >= 19)
                    m[i] = sum / 20.0;
            }
            ov.push_back({"SMA 20", m, category(2), false});
        }
        chart_->setOverlays(ov);
        QVector<Marker> mk;
        for (const auto& dv : s.dividends) {
            int best = -1;
            for (int i = 0; i < s.t.size(); ++i)
                if (s.t[i] >= dv.first) {
                    best = i;
                    break;
                }
            if (best >= 0)
                mk.push_back({best, "D", QString("Dividend %1%2").arg(fmt::currencySymbol(s.currency), fmt::number(dv.second))});
        }
        chart_->setMarkers(mk);
        chart_->setRefLine(std::nan(""), {});
    });
}

void StockTab::loadFinancials() {
    const bool quarterly = finMode_->current() == 0;
    fin_->setMessage("Loading…");
    MarketData::instance().financials(symbol_, quarterly, this,
                                      [this, sym = symbol_, quarterly](const QVector<MarketData::FinPoint>& pts, const QString& err) {
        if (sym != symbol_ || quarterly != (finMode_->current() == 0))
            return;
        if (pts.isEmpty()) {
            fin_->setMessage(err.isEmpty() ? QString("No results published") : err);
            finRev_->setText(QStringLiteral("—"));
            finProfit_->setText(QStringLiteral("—"));
            finMargin_->setText(QStringLiteral("—"));
            return;
        }
        const auto last = pts.mid(std::max<int>(0, pts.size() - (quarterly ? 8 : 5)));
        QStringList cats;
        QVector<double> rev, prof;
        const QString rc = pts.last().currency.isEmpty() ? currency_ : pts.last().currency; // reporting currency
        const bool inr = rc == "INR" || rc.isEmpty();
        const double scale = inr ? 1e7 : 1e6; // ₹ crore, or millions
        for (const auto& p : last) {
            cats << (quarterly ? QString("Q%1 %2").arg((p.date.month() + 2) / 3).arg(p.date.toString("yy")) : p.date.toString("yyyy"));
            rev << p.revenue / scale;
            prof << p.profit / scale;
        }
        fin_->setData(cats, {rev, prof}, {color(Accent), color(Up)}, [](double v) { return fmt::number(v, 0); });
        const auto& cur = pts.last();
        const int back = quarterly ? 4 : 1;
        const MarketData::FinPoint* prev = pts.size() > back ? &pts[pts.size() - 1 - back] : nullptr;
        const QString unit = inr ? " Cr" : " M";
        const QString csym = fmt::currencySymbol(inr ? QString("INR") : rc);
        auto yoy = [](double now, double then) {
            return then != 0 ? "&nbsp;" + pctSpan((now / std::abs(then) - (then < 0 ? -1 : 1)) * 100, 1) + dim(" YoY") : QString();
        };
        finRev_->setText(cur.revenue != 0 ? csym + fmt::number(cur.revenue / scale, 0) + unit + (prev ? yoy(cur.revenue, prev->revenue) : QString())
                                          : QStringLiteral("—"));
        finProfit_->setText(csym + minusSign(fmt::number(cur.profit / scale, 0)) + unit + (prev ? yoy(cur.profit, prev->profit) : QString()));
        finCard_->setSub(inr ? QString("₹ crore") : QString("%1 millions").arg(rc));
        finMargin_->setText(cur.revenue != 0 ? minusSign(QString::number(cur.profit / cur.revenue * 100, 'f', 1) + "%") : QStringLiteral("—"));
    });
}

void StockTab::loadPeers() {
    MarketData::instance().peers(symbol_, this, [this, sym = symbol_](const QStringList& p) {
        if (sym != symbol_)
            return;
        QStringList all = {symbol_};
        for (const auto& s : p.mid(0, 5))
            if (!all.contains(s, Qt::CaseInsensitive))
                all << s.toUpper();
        MarketData::instance().quoteDetails(all, this, [this, sym, all](const QHash<QString, QJsonObject>& q) {
            if (sym != symbol_)
                return;
            int rows = 0;
            peers_->setRowCount(all.size());
            for (const auto& s : all) {
                const auto o = q.value(s);
                if (o.isEmpty())
                    continue;
                auto* c = cell(s.section('.', 0, 0), QColor(), false, s == symbol_);
                c->setData(Qt::UserRole, s);
                c->setToolTip(o.value("longName").toString(o.value("shortName").toString()));
                peers_->setItem(rows, 0, c);
                const double pe = o.value("trailingPE").toDouble(std::nan(""));
                peers_->setItem(rows, 1, numCell(pe, fx(pe)));
                const double y = o.value("fiftyTwoWeekChangePercent").toDouble(std::nan(""));
                peers_->setItem(rows, 2, numCell(y, std::isfinite(y) ? minusSign(fmt::percent(y, 1)) : QStringLiteral("—"), fmt::changeColor(y)));
                const double mc = o.value("marketCap").toDouble(std::nan(""));
                peers_->setItem(rows, 3, numCell(mc, moneyCompact(mc, o.value("currency").toString())));
                const double px = o.value("regularMarketPrice").toDouble(std::nan(""));
                peers_->setItem(rows, 4, numCell(px, fx(px, 2)));
                ++rows;
            }
            peers_->setRowCount(rows);
            fitTable(peers_);
            peerCard_->setSub(rows <= 1 ? QString("No peers listed") : QString());
        });
    });
}

void StockTab::activated() { refreshPicks(); }

void StockTab::refreshPicks() {
    if (!picks_)
        return;
    while (auto* it = picks_->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    QStringList syms;
    for (const auto& h : Portfolio::instance().holdings())
        if (!h.yahoo.isEmpty() && !syms.contains(h.yahoo))
            syms << h.yahoo;
    for (const auto& w : Portfolio::instance().watchlist())
        if (!syms.contains(w))
            syms << w;
    if (syms.isEmpty())
        syms = {"^NSEI", "RELIANCE.NS", "INFY.NS", "HDFCBANK.NS"};
    for (const auto& sym : syms.mid(0, 8)) {
        auto* b = chipButton(sym.section('.', 0, 0));
        connect(b, &QPushButton::clicked, this, [this, sym] { load(sym); });
        picks_->addWidget(b);
    }
    picks_->addStretch();
}

} // namespace tickora::ui
