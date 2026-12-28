// Tickora — AGPL-3.0
#include "ui/HomeTab.h"

#include "ai/Llm.h"
#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/News.h"
#include "data/Portfolio.h"

#include <QDesktopServices>
#include <QGridLayout>
#include <QHeaderView>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace tickora::ui {

HomeTab::HomeTab(QWidget* parent) : TabBase(parent) {
    QWidget* right = nullptr;
    auto* v = pageLayout(this, "Home", "Your portfolio and the market today. Prices are delayed.", &right);
    auto* refresh = button("Refresh prices");
    right->layout()->addWidget(refresh);
    connect(refresh, &QPushButton::clicked, this, [this] {
        lastLoad_ = 0;
        activated();
    });

    auto* cards = new QGridLayout;
    cards->setSpacing(16);
    value_ = new Card("Portfolio value");
    day_ = new Card("Today");
    pnl_ = new Card("Total profit");
    ai_ = new Card("AI engine");
    cards->addWidget(value_, 0, 0);
    cards->addWidget(day_, 0, 1);
    cards->addWidget(pnl_, 0, 2);
    cards->addWidget(ai_, 0, 3);
    v->addLayout(cards);

    auto* grid = new QGridLayout;
    grid->setSpacing(20);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);

    auto* mp = new Panel("Markets");
    mp->setMeta("DELAYED");
    markets_ = table({"Index", "Last", "Change", "%"});
    connect(markets_, &QTableWidget::cellDoubleClicked, this, [this](int r, int) {
        emit openStockRequested(markets_->item(r, 0)->data(Qt::UserRole).toString());
    });
    mp->body()->addWidget(markets_);
    grid->addWidget(mp, 0, 0, 2, 1);

    auto* wp = new Panel("Watchlist");
    watch_ = table({"Symbol", "Name", "Last", "%"});
    watch_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    watch_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(watch_, &QTableWidget::cellDoubleClicked, this,
            [this](int r, int) { emit openStockRequested(watch_->item(r, 0)->text()); });
    wp->body()->addWidget(watch_);
    addWatch_ = new QLineEdit;
    addWatch_->setPlaceholderText("Add symbol, e.g. TCS.NS or AAPL");
    auto* addBtn = button("Add");
    auto* remBtn = button("Remove symbol");
    auto* row = new QHBoxLayout;
    row->addWidget(addWatch_, 1);
    row->addWidget(addBtn);
    row->addWidget(remBtn);
    wp->body()->addLayout(row);
    auto add = [this] {
        const QString s = addWatch_->text().trimmed();
        if (s.isEmpty())
            return;
        addWatch_->clear();
        if (s.contains('.') || s.startsWith('^') || s.contains('=')) {
            Portfolio::instance().addWatch(s);
            refreshWatchlist();
            return;
        }
        // Resolve a plain name or code ("tcs", "Infosys") to its market symbol.
        MarketData::instance().search(s, this, [this, s](const QVector<SearchHit>& hits, const QVector<NewsHit>&, const QString&) {
            QString sym = s.toUpper();
            for (const auto& h : hits)
                if (h.symbol.endsWith(".NS")) { sym = h.symbol; break; }
            if (sym == s.toUpper() && !hits.isEmpty())
                sym = hits.first().symbol;
            Portfolio::instance().addWatch(sym);
            refreshWatchlist();
        });
    };
    connect(addBtn, &QPushButton::clicked, this, add);
    connect(addWatch_, &QLineEdit::returnPressed, this, add);
    connect(remBtn, &QPushButton::clicked, this, [this] {
        const int r = watch_->currentRow();
        if (r >= 0) {
            Portfolio::instance().removeWatch(watch_->item(r, 0)->text());
            refreshWatchlist();
        }
    });
    grid->addWidget(wp, 0, 1);

    auto* mv = new Panel("My movers today");
    movers_ = table({"Symbol", "Last", "Day %", "Day change"});
    moversNote_ = label("No holdings yet. Import a holdings file in Portfolio, or connect a broker in Settings.", "note", true);
    mv->body()->addWidget(movers_);
    mv->body()->addWidget(moversNote_);
    connect(movers_, &QTableWidget::cellDoubleClicked, this,
            [this](int r, int) { emit openStockRequested(movers_->item(r, 0)->data(Qt::UserRole).toString()); });
    grid->addWidget(mv, 1, 1);

    auto* np = new Panel("Latest news");
    news_ = new QListWidget;
    news_->setWordWrap(true);
    news_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // long headlines wrap, never scroll sideways
    news_->setResizeMode(QListView::Adjust);
    news_->setTextElideMode(Qt::ElideRight);
    news_->setMinimumHeight(260);
    connect(news_, &QListWidget::itemActivated, this,
            [](QListWidgetItem* it) { QDesktopServices::openUrl(QUrl(it->data(Qt::UserRole).toString())); });
    np->body()->addWidget(news_);
    grid->addWidget(np, 2, 0, 1, 2);

    v->addLayout(grid);
    v->addStretch();

    connect(&Portfolio::instance(), &Portfolio::changed, this, [this] { refreshCards(); refreshMovers(); });
    connect(&Portfolio::instance(), &Portfolio::pricesUpdated, this, [this] { refreshCards(); refreshMovers(); });
    auto* t = new QTimer(this);
    connect(t, &QTimer::timeout, this, [this] {
        if (isVisible()) {
            refreshMarkets();
            refreshWatchlist();
        }
    });
    t->start(60000);
}

void HomeTab::activated() {
    refreshCards();
    if (QDateTime::currentSecsSinceEpoch() - lastLoad_ < 30)
        return;
    lastLoad_ = QDateTime::currentSecsSinceEpoch();
    refreshMarkets();
    refreshWatchlist();
    Portfolio::instance().refreshPrices();
    refreshMovers();
    refreshNews();
}

void HomeTab::refreshCards() {
    const auto t = Portfolio::instance().totals();
    const bool any = !Portfolio::instance().holdings().isEmpty();
    value_->set(any ? fmt::money(t.value, "INR", 0) : "NO HOLDINGS", any ? QColor() : theme::color(theme::Accent),
                any ? "Invested " + fmt::money(t.invested, "INR", 0) : "Import in Portfolio");
    day_->set(any ? fmt::signedNumber(t.day, 0) : "—", fmt::changeColor(t.day), any ? fmt::percent(t.dayPct()) : "");
    pnl_->set(any ? fmt::signedNumber(t.pnl, 0) : "—", fmt::changeColor(t.pnl), any ? fmt::percent(t.pnlPct()) : "");
    const auto p = Llm::provider(Llm::defaultProvider());
    if (p.id.isEmpty())
        ai_->set(dotOff("NOT SET UP"), theme::color(theme::Accent), "Choose one in Settings");
    else
        ai_->set(dotOn(p.name.toUpper()), theme::color(theme::Up), Llm::defaultModel());
}

void HomeTab::refreshMarkets() {
    QStringList syms;
    for (const auto& i : marketOverview())
        syms << i.symbol;
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        const auto defs = marketOverview();
        markets_->setRowCount(defs.size());
        for (int r = 0; r < defs.size(); ++r) {
            const auto it = q.find(defs[r].symbol);
            auto* name = cell(defs[r].label, QColor(), false, true);
            name->setData(Qt::UserRole, defs[r].symbol);
            markets_->setItem(r, 0, name);
            if (it == q.end() || !it->valid) {
                markets_->setItem(r, 1, cell("—", theme::color(theme::TextDim), true));
                markets_->setItem(r, 2, cell("", QColor(), true));
                markets_->setItem(r, 3, cell("", QColor(), true));
                continue;
            }
            const QColor c = fmt::changeColor(it->change());
            markets_->setItem(r, 1, cell(fmt::number(it->price), QColor(), true));
            markets_->setItem(r, 2, cell(fmt::signedNumber(it->change()), c, true));
            markets_->setItem(r, 3, cell(fmt::percent(it->changePct()), c, true));
        }
        fitTable(markets_);
    });
}

void HomeTab::refreshWatchlist() {
    const auto syms = Portfolio::instance().watchlist();
    watch_->setRowCount(syms.size());
    for (int r = 0; r < syms.size(); ++r)
        watch_->setItem(r, 0, cell(syms[r], QColor(), false, true));
    fitTable(watch_);
    MarketData::instance().quotes(syms, this, [this, syms](const QHash<QString, Quote>& q) {
        if (watch_->rowCount() != syms.size())
            return;
        for (int r = 0; r < syms.size(); ++r) {
            const auto it = q.find(syms[r]);
            if (it == q.end() || !it->valid) {
                watch_->setItem(r, 1, cell("no price (check symbol or connection)", theme::color(theme::TextDim)));
                continue;
            }
            watch_->setItem(r, 1, cell(it->name.left(28), theme::color(theme::TextMid)));
            watch_->setItem(r, 2, cell(fmt::number(it->price), QColor(), true));
            watch_->setItem(r, 3, cell(fmt::percent(it->changePct()), fmt::changeColor(it->changePct()), true));
        }
    });
}

void HomeTab::refreshMovers() {
    auto hs = Portfolio::instance().holdings();
    std::sort(hs.begin(), hs.end(), [](const Holding& a, const Holding& b) {
        const double pa = a.prevClose > 0 ? std::abs(a.ltp / a.prevClose - 1) : 0;
        const double pb = b.prevClose > 0 ? std::abs(b.ltp / b.prevClose - 1) : 0;
        return pa > pb;
    });
    const int n = std::min<int>(hs.size(), 6);
    movers_->setRowCount(n);
    for (int r = 0; r < n; ++r) {
        const auto& h = hs[r];
        const double pct = h.prevClose > 0 ? (h.ltp / h.prevClose - 1) * 100 : 0;
        auto* s = cell(h.symbol, QColor(), false, true);
        s->setData(Qt::UserRole, h.yahoo);
        movers_->setItem(r, 0, s);
        movers_->setItem(r, 1, cell(h.ltp > 0 ? fmt::number(h.ltp) : "—", QColor(), true));
        movers_->setItem(r, 2, cell(fmt::percent(pct), fmt::changeColor(pct), true));
        movers_->setItem(r, 3, cell(fmt::signedNumber(h.dayChange(), 0), fmt::changeColor(h.dayChange()), true));
    }
    fitTable(movers_);
    movers_->setVisible(n > 0);
    moversNote_->setVisible(n == 0);
}

void HomeTab::refreshNews() {
    news_->clear();
    news_->addItem("Loading headlines…");
    News::instance().fetchAll(this, [this](const QVector<NewsItem>& items, const QStringList& errors) {
        news_->clear();
        if (items.isEmpty()) {
            news_->addItem(errors.isEmpty() ? "No headlines yet. Check your news feeds in Settings." : errors.first());
            return;
        }
        for (int i = 0; i < items.size() && i < 8; ++i) {
            auto* it = new QListWidgetItem(items[i].title + "\n" + items[i].source.toUpper() + " · " + ago(items[i].published));
            it->setData(Qt::UserRole, items[i].link);
            it->setToolTip(items[i].summary);
            news_->addItem(it);
        }
    });
}

} // namespace tickora::ui
