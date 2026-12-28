// Tickora — AGPL-3.0
#include "ui/PortfolioTab.h"

#include "brokers/Brokers.h"
#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/Portfolio.h"

#include <QChart>
#include <QComboBox>
#include <QChartView>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPieSeries>
#include <QPieSlice>
#include <QSharedPointer>
#include <QStandardPaths>
#include <algorithm>

namespace tickora::ui {

PortfolioTab::PortfolioTab(QWidget* parent) : TabBase(parent) {
    QWidget* right = nullptr;
    auto* v = pageLayout(this, "Portfolio", "What you own, what it cost and what it is worth now. Tickora only reads your holdings.",
                         &right);
    auto* refresh = button("Refresh prices");
    auto* sync = button("Sync brokers");
    auto* imp = button("Import holdings");
    auto* add = button("Add holding");
    for (auto* b : {refresh, sync, imp, add})
        right->layout()->addWidget(b);
    connect(refresh, &QPushButton::clicked, this, [this] {
        status_->setText("Refreshing prices…");
        Portfolio::instance().refreshPrices();
    });
    connect(sync, &QPushButton::clicked, this, &PortfolioTab::syncBrokers);
    connect(imp, &QPushButton::clicked, this, &PortfolioTab::importCsv);
    connect(add, &QPushButton::clicked, this, &PortfolioTab::addManual);

    auto* cards = new QGridLayout;
    cards->setSpacing(16);
    invested_ = new Card("Invested");
    value_ = new Card("Current value");
    pnl_ = new Card("Total profit");
    day_ = new Card("Today");
    count_ = new Card("Holdings");
    int c = 0;
    for (auto* w : {invested_, value_, pnl_, day_, count_})
        cards->addWidget(w, 0, c++);
    v->addLayout(cards);

    status_ = label("", "note", true);
    v->addWidget(status_);

    auto* hp = new Panel("Holdings");
    hp->setMeta("DOUBLE-CLICK OR PRESS ENTER TO OPEN A STOCK");
    table_ = table({"Symbol", "Name", "Qty", "Avg cost", "Last", "Value", "Profit", "Profit %", "Day %", "Weight", "Source"},
                   false);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->setSortingEnabled(true);
    connect(table_, &QTableWidget::cellActivated, this,
            [this](int r, int) { emit openStockRequested(table_->item(r, 0)->data(Qt::UserRole).toString()); });
    hp->body()->addWidget(table_);
    auto* rm = button("Remove holding");
    auto* ask = button("Ask AI about my portfolio", true);
    hp->body()->addWidget(hbox({rm, ask}));
    connect(rm, &QPushButton::clicked, this, [this] {
        const int r = table_->currentRow();
        if (r < 0)
            return;
        const int idx = table_->item(r, 0)->data(Qt::UserRole + 1).toInt();
        Portfolio::instance().removeAt(idx);
    });
    connect(ask, &QPushButton::clicked, this, [this] {
        emit askAiRequested("Look at my portfolio. How concentrated is it, which holdings drive most of the profit or "
                            "loss, and what risks stand out?");
    });
    v->addWidget(hp);

    auto* ap = new Panel("Allocation");
    pie_ = new QPieSeries;
    pie_->setHoleSize(0.45);
    auto* chart = new QChart;
    chart->addSeries(pie_);
    chart->setBackgroundBrush(theme::color(theme::Panel));
    chart->setBackgroundRoundness(0);
    chart->legend()->setAlignment(Qt::AlignBottom);
    chart->legend()->setLabelColor(theme::color(theme::TextMid));
    chart->legend()->setFont(QFont(theme::monoFamily(), theme::baseFontPx() - 2));
    chart->setMargins(QMargins(0, 0, 0, 0));
    chart_ = new QChartView(chart);
    chart_->setRenderHint(QPainter::Antialiasing);
    chart_->setMinimumSize(320, 300);
    chart_->setStyleSheet("background: transparent;");
    concentration_ = label("", "note", true);
    concentration_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto* arow = new QHBoxLayout;
    arow->setSpacing(24);
    arow->addWidget(chart_, 2);
    arow->addWidget(concentration_, 1);
    ap->body()->addLayout(arow);
    v->addWidget(ap);
    v->addWidget(label(Brokers::readOnlyNotice(), "note"));
    v->addStretch();

    connect(&Portfolio::instance(), &Portfolio::changed, this, &PortfolioTab::rebuild);
    connect(&Portfolio::instance(), &Portfolio::pricesUpdated, this, [this] {
        status_->setText("Prices updated " + QTime::currentTime().toString("HH:mm") + " (delayed).");
        rebuild();
    });
    rebuild();
}

void PortfolioTab::activated() {
    rebuild();
    Portfolio::instance().refreshPrices();
}

void PortfolioTab::rebuild() {
    auto& p = Portfolio::instance();
    const auto t = p.totals();
    const auto& hs = p.holdings();
    invested_->set(fmt::money(t.invested, "INR", 0));
    value_->set(fmt::money(t.value, "INR", 0));
    pnl_->set(fmt::signedNumber(t.pnl, 0), fmt::changeColor(t.pnl), fmt::percent(t.pnlPct()));
    day_->set(fmt::signedNumber(t.day, 0), fmt::changeColor(t.day), fmt::percent(t.dayPct()));
    count_->set(QString::number(hs.size()), QColor(), p.sources().size() == 1 ? QString("from 1 source") : QString("from %1 sources").arg(p.sources().size()));

    fitColumns();
    table_->setSortingEnabled(false);
    table_->setRowCount(hs.size());
    for (int r = 0; r < hs.size(); ++r) {
        const auto& h = hs[r];
        auto* sym = cell(h.symbol, QColor(), false, true);
        sym->setData(Qt::UserRole, h.yahoo);
        sym->setData(Qt::UserRole + 1, r);
        sym->setToolTip(h.name);
        table_->setItem(r, 0, sym);
        table_->setItem(r, 1, cell(h.name.left(32), theme::color(theme::TextMid)));
        table_->setItem(r, 2, numCell(h.qty, fmt::number(h.qty, h.qty == std::floor(h.qty) ? 0 : 2)));
        table_->setItem(r, 3, numCell(h.avg, fmt::number(h.avg)));
        table_->setItem(r, 4, numCell(h.ltp, h.ltp > 0 ? fmt::number(h.ltp) : "—"));
        table_->setItem(r, 5, numCell(h.value(), fmt::number(h.value(), 0)));
        table_->setItem(r, 6, numCell(h.pnl(), fmt::signedNumber(h.pnl(), 0), fmt::changeColor(h.pnl())));
        table_->setItem(r, 7, numCell(h.pnlPct(), fmt::percent(h.pnlPct()), fmt::changeColor(h.pnlPct())));
        const double dp = h.prevClose > 0 && h.ltp > 0 ? (h.ltp / h.prevClose - 1) * 100 : 0;
        table_->setItem(r, 8, numCell(dp, fmt::percent(dp), fmt::changeColor(dp)));
        const double w = t.value > 0 ? h.value() / t.value * 100 : 0;
        table_->setItem(r, 9, numCell(w, QString::number(w, 'f', 1) + "%"));
        table_->setItem(r, 10, cell(h.source.toUpper(), theme::color(theme::TextDim)));
    }
    table_->setSortingEnabled(true);
    fitTable(table_, 14); // as tall as its rows (up to 14), no empty block below

    // Allocation: top 7 by value + the rest.
    pie_->clear();
    auto sorted = hs;
    std::sort(sorted.begin(), sorted.end(), [](const Holding& a, const Holding& b) { return a.value() > b.value(); });
    static const char* palette[] = {"#f5a623", "#4aa3ff", "#2fd07a", "#c879ff", "#ff7a59", "#29c7c7", "#e5d36b", "#8c8c8c"};
    double rest = 0, top1 = 0, top5 = 0;
    for (int i = 0; i < sorted.size(); ++i) {
        const double val = sorted[i].value();
        if (i == 0)
            top1 = val;
        if (i < 5)
            top5 += val;
        if (i < 7) {
            auto* s = pie_->append(sorted[i].symbol, val);
            s->setColor(QColor(palette[i]));
            s->setBorderColor(theme::color(theme::Panel));
            s->setLabelColor(theme::color(theme::TextMid));
        } else
            rest += val;
    }
    if (rest > 0) {
        auto* s = pie_->append("OTHERS", rest);
        s->setColor(QColor(palette[7]));
        s->setBorderColor(theme::color(theme::Panel));
    }
    if (t.value > 0 && !sorted.isEmpty()) {
        concentration_->setText(QString("Largest holding: %1 at %2%. Top 5: %3% of the portfolio.")
                                    .arg(sorted.first().symbol)
                                    .arg(top1 / t.value * 100, 0, 'f', 1)
                                    .arg(top5 / t.value * 100, 0, 'f', 1));
    } else {
        concentration_->setText("Import holdings to see how your money is spread.");
    }
    if (hs.isEmpty() && status_->text().isEmpty())
        status_->setText("No holdings yet. Import a holdings file from your broker, sync a broker you connected in Settings, "
                         "or add a holding by hand.");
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
            status_->setText(QString("%1: imported %2 holdings.").arg(b->name()).arg(list.size()));
            Portfolio::instance().refreshPrices();
        });
    }
    QString msg;
    if (!started.isEmpty())
        msg = "Syncing " + started.join(", ") + "… ";
    if (!ended.isEmpty())
        msg += "Sign in again in Settings for: " + ended.join(", ") + ".";
    if (msg.isEmpty())
        msg = "No broker connected. Add one in Settings → Brokers.";
    status_->setText(msg);
}

void PortfolioTab::importCsv() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Import holdings", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        "Holdings or tradebook (*.csv *.txt *.tsv)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        status_->setText("Could not open that file. Check that it still exists and try again.");
        return;
    }
    const auto res = Portfolio::parseCsv(f.readAll(), "csv");
    if (!res.error.isEmpty()) {
        QMessageBox::warning(this, "Import", res.error +
                                                 "\n\nTickora reads CSV exports from Zerodha Console/Kite, Groww, Upstox and "
                                                 "others. PDF statements (CDSL/NSDL CAS) are not supported yet: export a "
                                                 "CSV from your broker instead.");
        return;
    }
    if (!res.transactions.isEmpty())
        Portfolio::instance().addTransactions(res.transactions);
    status_->setText(res.summary + ". Matching names to market symbols…");
    resolveNames(res.holdings, 0, res.summary);
}

void PortfolioTab::resolveNames(QVector<Holding> list, int i, const QString& summary) {
    while (i < list.size() && !list[i].yahoo.isEmpty())
        ++i;
    if (i >= list.size()) {
        Portfolio::instance().replaceSource("csv", list);
        Portfolio::instance().refreshPrices();
        status_->setText(summary + ". Earlier file imports were replaced.");
        return;
    }
    MarketData::instance().search(list[i].name, this,
                                  [this, list, i, summary](const QVector<SearchHit>& hits, const QVector<NewsHit>&, const QString&) mutable {
                                      for (const auto& h : hits)
                                          if (h.symbol.endsWith(".NS") || h.symbol.endsWith(".BO")) {
                                              list[i].yahoo = h.symbol;
                                              list[i].symbol = h.symbol.section('.', 0, 0);
                                              break;
                                          }
                                      if (list[i].yahoo.isEmpty())
                                          list[i].yahoo = list[i].symbol; // left as is; shows "—" price
                                      resolveNames(list, i + 1, summary);
                                  });
}

void PortfolioTab::addManual() {
    QDialog d(this);
    d.setWindowTitle("Add a holding");
    auto* f = new QFormLayout(&d);
    auto* sym = new QLineEdit;
    sym->setPlaceholderText("e.g. INFY or INFY.NS or AAPL");
    auto* ex = new QComboBox;
    ex->addItems({"NSE", "BSE", "OTHER (symbol as typed)"});
    auto* qty = new QDoubleSpinBox;
    qty->setRange(0, 1e9);
    qty->setDecimals(3);
    auto* avg = new QDoubleSpinBox;
    avg->setRange(0, 1e9);
    avg->setDecimals(2);
    f->addRow("SYMBOL", sym);
    f->addRow("EXCHANGE", ex);
    f->addRow("QUANTITY", qty);
    f->addRow("AVERAGE PRICE", avg);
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

void PortfolioTab::resizeEvent(QResizeEvent* e) {
    TabBase::resizeEvent(e);
    fitColumns();
}

// Keep the holdings table inside the window: SOURCE only shows with 2+ brokers or files, and
// NAME and WEIGHT (also in the chart below) are dropped when the window is narrow.
void PortfolioTab::fitColumns() {
    if (!table_)
        return;
    table_->setColumnHidden(10, Portfolio::instance().sources().size() <= 1);
    const bool narrow = width() < 1100;
    table_->setColumnHidden(1, narrow); // NAME: the symbol's tooltip still shows it
    table_->setColumnHidden(9, narrow);
    table_->horizontalHeader()->setStretchLastSection(narrow); // NAME normally takes the spare width
}

} // namespace tickora::ui
