// Tickora — AGPL-3.0
#include "ui/StockTab.h"

#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/News.h"
#include "data/Portfolio.h"

#include <QChart>
#include <QChartView>
#include <QDateTimeAxis>
#include <QDesktopServices>
#include <QGridLayout>
#include <QHeaderView>
#include <QLineSeries>
#include <QValueAxis>
#include <cmath>

namespace tickora::ui {

StockTab::StockTab(QWidget* parent) : TabBase(parent) {
    auto* v = pageLayout(this, "Stock", "Look up a company: price, history, key numbers and news.");

    query_ = new QLineEdit;
    query_->setPlaceholderText("Company name or symbol, e.g. Infosys, TCS.NS, AAPL");
    auto* go = button("Search", true);
    auto* row = new QHBoxLayout;
    row->addWidget(query_, 1);
    row->addWidget(go);
    v->addLayout(row);
    connect(go, &QPushButton::clicked, this, [this] { search(query_->text()); });
    connect(query_, &QLineEdit::returnPressed, this, [this] { search(query_->text()); });

    results_ = new QListWidget;
    results_->setMaximumHeight(240);
    results_->hide();
    connect(results_, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        results_->hide();
        load(it->data(Qt::UserRole).toString());
    });
    connect(results_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
        results_->hide();
        load(it->data(Qt::UserRole).toString());
    });
    v->addWidget(results_);

    // Empty state starts inside the task: one click opens a stock you already follow.
    empty_ = new QWidget;
    auto* ev = new QVBoxLayout(empty_);
    ev->setContentsMargins(0, 0, 0, 0);
    ev->setSpacing(12);
    ev->addWidget(label("Search for a company above, or open one you follow:", "sub", true));
    picks_ = new QHBoxLayout;
    picks_->setSpacing(10);
    ev->addLayout(picks_);
    v->addWidget(empty_);
    refreshPicks();

    detail_ = new QWidget;
    auto* d = new QVBoxLayout(detail_);
    d->setContentsMargins(0, 0, 0, 0);
    d->setSpacing(20);

    auto* head = new QFrame;
    head->setObjectName("panel");
    auto* hl = new QHBoxLayout(head);
    hl->setContentsMargins(22, 18, 22, 18);
    auto* names = new QVBoxLayout;
    name_ = new QLabel;
    name_->setObjectName("h1");
    meta_ = label("", "sub");
    names->addWidget(name_);
    names->addWidget(meta_);
    hl->addLayout(names, 1);
    auto* px = new QVBoxLayout;
    price_ = new QLabel;
    price_->setStyleSheet(QString("font-size: %1px; font-weight: 700;").arg(theme::baseFontPx() + 13));
    change_ = new QLabel;
    px->addWidget(price_, 0, Qt::AlignRight);
    px->addWidget(change_, 0, Qt::AlignRight);
    hl->addLayout(px);
    auto* watch = button("+ Watchlist");
    auto* ask = button("Ask AI about this", true);
    hl->addSpacing(20);
    hl->addWidget(watch);
    hl->addWidget(ask);
    connect(watch, &QPushButton::clicked, this, [this] { Portfolio::instance().addWatch(symbol_); });
    connect(ask, &QPushButton::clicked, this, [this] {
        emit askAiRequested(QString("Give me a balanced overview of %1 (%2): what the business does, recent price "
                                    "performance, valuation versus its history, key risks, and recent news.")
                                .arg(name_->text(), symbol_));
    });
    d->addWidget(head);

    auto* grid = new QGridLayout;
    grid->setSpacing(20);
    grid->setColumnStretch(0, 2);
    grid->setColumnStretch(1, 1);

    auto* cp = new Panel("Price");
    auto* rangeRow = new QHBoxLayout;
    for (const auto& r : QStringList{"1d", "5d", "1mo", "6mo", "1y", "5y"}) {
        auto* b = button(r.toUpper().replace("MO", "M"));
        b->setCheckable(true);
        b->setProperty("range", r);
        connect(b, &QPushButton::clicked, this, [this, r] { loadChart(r); });
        ranges_ << b;
        rangeRow->addWidget(b);
    }
    rangeRow->addStretch();
    cp->body()->addLayout(rangeRow);
    series_ = new QLineSeries;
    QPen pen(theme::color(theme::Accent));
    pen.setWidth(2);
    series_->setPen(pen);
    auto* chart = new QChart;
    chart->addSeries(series_);
    chart->legend()->hide();
    chart->setBackgroundBrush(theme::color(theme::Panel));
    chart->setBackgroundRoundness(0);
    chart->setMargins(QMargins(0, 0, 0, 0));
    axisX_ = new QDateTimeAxis;
    axisY_ = new QValueAxis;
    for (QAbstractAxis* a : {static_cast<QAbstractAxis*>(axisX_), static_cast<QAbstractAxis*>(axisY_)}) {
        a->setLabelsColor(theme::color(theme::TextDim));
        a->setGridLineColor(theme::color(theme::RowBorder));
        a->setLinePenColor(theme::color(theme::Border));
        a->setLabelsFont(QFont(theme::monoFamily(), theme::baseFontPx() - 3));
    }
    axisY_->setLabelFormat("%.2f");
    chart->addAxis(axisX_, Qt::AlignBottom);
    chart->addAxis(axisY_, Qt::AlignRight);
    series_->attachAxis(axisX_);
    series_->attachAxis(axisY_);
    chartView_ = new QChartView(chart);
    chartView_->setRenderHint(QPainter::Antialiasing);
    chartView_->setMinimumHeight(360);
    cp->body()->addWidget(chartView_);
    grid->addWidget(cp, 0, 0);

    auto* sp = new Panel("Key numbers");
    stats_ = table({"Measure", "Value"});
    stats_->horizontalHeader()->hide();
    stats_->setRowCount(14);
    sp->body()->addWidget(stats_);
    grid->addWidget(sp, 0, 1, 2, 1);

    auto* pp = new Panel("About the company");
    profile_ = label("", nullptr, true);
    profile_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pp->body()->addWidget(profile_);
    grid->addWidget(pp, 1, 0);

    auto* np = new Panel("News about this company");
    news_ = new QListWidget;
    news_->setWordWrap(true);
    news_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // long headlines wrap, never scroll sideways
    news_->setResizeMode(QListView::Adjust);
    news_->setTextElideMode(Qt::ElideRight);
    news_->setMinimumHeight(280);
    connect(news_, &QListWidget::itemActivated, this,
            [](QListWidgetItem* it) { QDesktopServices::openUrl(QUrl(it->data(Qt::UserRole).toString())); });
    np->body()->addWidget(news_);
    grid->addWidget(np, 2, 0, 1, 2);

    d->addLayout(grid);
    detail_->hide();
    v->addWidget(detail_);
    v->addStretch();
}

void StockTab::search(const QString& q0) {
    const QString q = q0.trimmed();
    if (q.isEmpty())
        return;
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
        // An exact symbol match opens straight away.
        for (const auto& h : hits)
            if (h.symbol.compare(q, Qt::CaseInsensitive) == 0) {
                results_->hide();
                load(h.symbol);
                return;
            }
        for (const auto& h : hits) {
            auto* it = new QListWidgetItem(QString("%1   %2   · %3 · %4").arg(h.symbol, -12).arg(h.name, h.exchange, h.type));
            it->setData(Qt::UserRole, h.symbol);
            results_->addItem(it);
        }
    });
}

void StockTab::setStat(int row, const QString& k, const QString& v) {
    stats_->setItem(row, 0, cell(k, theme::color(theme::TextDim)));
    stats_->setItem(row, 1, cell(v, QColor(), true));
}

void StockTab::load(const QString& symbol) {
    if (symbol.isEmpty())
        return;
    symbol_ = symbol.toUpper();
    empty_->hide();
    detail_->show();
    name_->setText(symbol_);
    meta_->setText("Loading…");
    price_->setText("—");
    change_->clear();
    profile_->setText("Loading…");
    for (int r = 0; r < stats_->rowCount(); ++r)
        setStat(r, "", "");
    fitTable(stats_);

    MarketData::instance().quote(symbol_, this, [this, sym = symbol_](const Quote& q) {
        if (sym != symbol_)
            return;
        if (!q.valid) {
            meta_->setText("No data: " + q.error);
            return;
        }
        currency_ = q.currency;
        name_->setText(q.name);
        meta_->setText(QString("%1 · %2 · %3 · DELAYED").arg(q.symbol, q.exchange, q.currency));
        price_->setText(fmt::money(q.price, q.currency));
        change_->setText(fmt::signedNumber(q.change()) + "  " + fmt::percent(q.changePct()));
        change_->setStyleSheet(QString("color: %1;").arg(fmt::changeColor(q.change()).name()));
        setStat(0, "Previous close", fmt::number(q.prevClose));
        setStat(1, "Day range", fmt::number(q.dayLow) + " – " + fmt::number(q.dayHigh));
        setStat(2, "52-week range", fmt::number(q.low52) + " – " + fmt::number(q.high52));
        setStat(3, "Volume", fmt::compact(q.volume));
    });
    MarketData::instance().fundamentals(symbol_, this, [this, sym = symbol_](const QJsonObject& f, const QString& err) {
        if (sym != symbol_)
            return;
        if (f.isEmpty()) {
            profile_->setText("No company profile available (" + err + ").");
            return;
        }
        auto raw = [&](const char* mod, const char* key) {
            const auto v = f.value(mod).toObject().value(key);
            return v.isObject() ? v.toObject().value("raw").toDouble(NAN) : v.toDouble(NAN);
        };
        auto fx = [](double v, int dec = 2) { return std::isnan(v) ? QString("—") : fmt::number(v, dec); };
        auto pc = [](double v) { return std::isnan(v) ? QString("—") : QString::number(v * 100, 'f', 1) + "%"; };
        setStat(4, "Market cap", std::isnan(raw("price", "marketCap")) ? "—" : fmt::compact(raw("price", "marketCap")));
        setStat(5, "P/E (trailing)", fx(raw("summaryDetail", "trailingPE")));
        setStat(6, "P/E (forward)", fx(raw("summaryDetail", "forwardPE")));
        setStat(7, "Price / book", fx(raw("defaultKeyStatistics", "priceToBook")));
        setStat(8, "Dividend yield", pc(raw("summaryDetail", "dividendYield")));
        setStat(9, "Profit margin", pc(raw("financialData", "profitMargins")));
        setStat(10, "Return on equity", pc(raw("financialData", "returnOnEquity")));
        setStat(11, "Debt / equity", fx(raw("financialData", "debtToEquity")));
        setStat(12, "Beta", fx(raw("summaryDetail", "beta")));
        const QString rec = f.value("financialData").toObject().value("recommendationKey").toString();
        setStat(13, "Analyst consensus", rec.isEmpty() ? "—" : rec.toUpper().replace('_', ' '));
        fitTable(stats_);
        const auto p = f.value("assetProfile").toObject();
        QString txt;
        if (!p.value("sector").toString().isEmpty())
            txt += p.value("sector").toString() + " · " + p.value("industry").toString() + "\n\n";
        txt += p.value("longBusinessSummary").toString("No description available.");
        profile_->setText(txt);
    });
    loadChart("1y");
    news_->clear();
    news_->addItem("Loading news…");
    const QString q = symbol_.section('.', 0, 0);
    News::instance().forQuery(q, this, [this, sym = symbol_](const QVector<NewsItem>& items) {
        if (sym != symbol_)
            return;
        news_->clear();
        if (items.isEmpty())
            news_->addItem("No recent headlines found.");
        for (const auto& n : items) {
            auto* it = new QListWidgetItem(n.title + "\n" + n.source.toUpper() + " · " + ago(n.published));
            it->setData(Qt::UserRole, n.link);
            news_->addItem(it);
        }
    });
}

void StockTab::loadChart(const QString& range) {
    for (auto* b : ranges_)
        b->setChecked(b->property("range").toString() == range);
    MarketData::instance().history(symbol_, range, this, [this, sym = symbol_, range](const Series& s) {
        if (sym != symbol_)
            return;
        series_->clear();
        if (s.close.isEmpty())
            return;
        double lo = s.close.first(), hi = lo;
        QList<QPointF> pts;
        pts.reserve(s.close.size());
        for (int i = 0; i < s.close.size(); ++i) {
            pts << QPointF(double(s.t[i]) * 1000.0, s.close[i]);
            lo = std::min(lo, s.close[i]);
            hi = std::max(hi, s.close[i]);
        }
        series_->replace(pts);
        QPen pen(s.close.last() >= s.close.first() ? theme::color(theme::Up) : theme::color(theme::Down));
        pen.setWidth(2);
        series_->setPen(pen);
        const double pad = (hi - lo) * 0.05 + 0.01;
        axisY_->setRange(lo - pad, hi + pad);
        axisX_->setRange(QDateTime::fromSecsSinceEpoch(s.t.first()), QDateTime::fromSecsSinceEpoch(s.t.last()));
        axisX_->setFormat(range == "1d" ? "HH:mm" : range == "5d" ? "dd MMM HH:mm" : range == "5y" ? "MMM yyyy" : "dd MMM");
        axisX_->setTickCount(6);
    });
}

void StockTab::activated() { refreshPicks(); }

void StockTab::refreshPicks() {
    if (!picks_ || !empty_->isVisibleTo(this) && !symbol_.isEmpty())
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
    for (const auto& sym : syms.mid(0, 6)) {
        auto* b = button(sym);
        b->setText(sym);
        connect(b, &QPushButton::clicked, this, [this, sym] { load(sym); });
        picks_->addWidget(b);
    }
    picks_->addStretch();
}

} // namespace tickora::ui
