// Tickora — AGPL-3.0
#include "ui/markets/MarketsTab.h"

#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/Universe.h"
#include "ui/kit/Kit.h"

#include <QGridLayout>
#include <QHeaderView>
#include <QTimer>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

static QTableWidget* indexTable() {
    auto* t = table({"Name", "Last", "Change", "%", "1D"});
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    t->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for (int c = 1; c < 5; ++c)
        t->horizontalHeaderItem(c)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return t;
}

MarketsTab::MarketsTab(QWidget* parent) : TabBase(parent) {
    auto* v = pageLayout(this, "Markets", "Indices, currencies and commodities · delayed");
    auto* grid = new QGridLayout;
    grid->setSpacing(14);
    auto* wc = new KCard("World");
    world_ = indexTable();
    wc->body()->addWidget(world_);
    wc->body()->addStretch();
    auto* sc = new KCard("NSE sectors");
    sectors_ = indexTable();
    sc->body()->addWidget(sectors_);
    sc->body()->addStretch();
    grid->addWidget(wc, 0, 0);
    grid->addWidget(sc, 0, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    v->addLayout(grid);
    v->addStretch();
    for (auto* t : {world_, sectors_})
        connect(t, &QTableWidget::cellActivated, this,
                [this, t](int r, int) { emit openStockRequested(t->item(r, 0)->data(Qt::UserRole).toString()); });
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible()) {
            lastLoad_ = 0;
            activated();
        }
    });
    timer->start(60000);
}

void MarketsTab::fill(QTableWidget* t, const QVector<IndexRow>& rows) {
    t->setRowCount(rows.size());
    QStringList syms;
    for (int r = 0; r < rows.size(); ++r) {
        auto* n = cell(rows[r].label, QColor(), false, true);
        n->setData(Qt::UserRole, rows[r].symbol);
        t->setItem(r, 0, n);
        for (int c = 1; c < 5; ++c)
            t->setItem(r, c, cell(c == 1 ? QStringLiteral("—") : QString(), color(TextDim), true));
        syms << rows[r].symbol;
    }
    fitTable(t);
    MarketData::instance().quotes(syms, this, [t, rows](const QHash<QString, Quote>& q) {
        for (int r = 0; r < rows.size() && r < t->rowCount(); ++r) {
            const auto it = q.find(rows[r].symbol);
            if (it == q.end() || !it->valid)
                continue;
            const QColor c = fmt::changeColor(it->change());
            t->setItem(r, 1, cell(fmt::number(it->price), QColor(), true));
            t->setItem(r, 2, cell(minusSign(fmt::signedNumber(it->change())), c, true));
            t->setItem(r, 3, cell(minusSign(fmt::percent(it->changePct())), c, true));
        }
    });
    for (int r = 0; r < rows.size(); ++r)
        MarketData::instance().history(rows[r].symbol, "1d", this, [t, r](const Series& s) {
            if (r >= t->rowCount() || s.close.size() < 2)
                return;
            QVariantList vl;
            for (double x : s.close)
                vl << x;
            auto* it = new QTableWidgetItem;
            it->setData(SparkRole, vl);
            t->setItem(r, 4, it);
        });
}

void MarketsTab::activated() {
    if (QDateTime::currentSecsSinceEpoch() - lastLoad_ < 30)
        return;
    lastLoad_ = QDateTime::currentSecsSinceEpoch();
    QVector<IndexRow> w, s;
    for (const auto& d : marketOverview())
        w.push_back({d.symbol, d.label});
    for (const auto& d : universe::sectors())
        s.push_back({d.symbol, d.label});
    fill(world_, w);
    fill(sectors_, s);
}

} // namespace tickora::ui
