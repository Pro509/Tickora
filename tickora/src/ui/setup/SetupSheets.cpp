// Tickora — AGPL-3.0
#include "ui/setup/SetupSheets.h"

#include "ai/Llm.h"
#include "core/AppSettings.h"
#include "core/Format.h"
#include "core/SecretStore.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/News.h"
#include "ui/Widgets.h"
#include "ui/kit/Kit.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QStandardPaths>
#include <QUrl>
#include <cmath>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

namespace {
QWidget* sheetHead(const QString& title, const QString& sub, int step) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    auto* t = new QVBoxLayout;
    t->setSpacing(2);
    auto* h = new QLabel(title);
    h->setStyleSheet(QString("font-size: %1px; font-weight: 700;").arg(baseFontPx() + 7));
    t->addWidget(h);
    t->addWidget(label(sub, "cardSub"));
    l->addLayout(t, 1);
    for (int i = 1; i <= 2; ++i) {
        auto* s = chip(QString("%1  %2").arg(i).arg(i == 1 ? "Engine and feeds" : "Holdings"),
                       i == step ? ChipKind::Accent : ChipKind::Plain);
        l->addWidget(s);
    }
    return w;
}

// One row of a grouped list: icon, title and detail, and a control on the right.
QWidget* groupRow(const QString& iconName, const QString& title, QLabel* detail, QWidget* right) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 6, 0, 6);
    l->setSpacing(10);
    auto* ic = new QLabel;
    ic->setPixmap(iconPixmap(iconName, color(Accent), 18));
    l->addWidget(ic, 0, Qt::AlignTop);
    auto* t = new QVBoxLayout;
    t->setSpacing(1);
    auto* tl = new QLabel(title);
    tl->setStyleSheet("font-weight: 600;");
    t->addWidget(tl);
    detail->setObjectName("cardSub");
    detail->setWordWrap(true);
    t->addWidget(detail);
    l->addLayout(t, 1);
    if (right)
        l->addWidget(right, 0, Qt::AlignVCenter);
    return w;
}

const char* kSample = "Symbol,ISIN,Sector,Quantity Available,Quantity Discrepant,Average Price,Previous Closing Price\n"
                      "RELIANCE,INE002A01018,Energy,25,0,2410.00,0\n"
                      "TCS,INE467B01029,IT,8,0,3550.00,0\n"
                      "HDFCBANK,INE040A01034,Banks,40,0,1520.00,0\n"
                      "INFY,INE009A01021,IT,30,0,1450.50,0\n"
                      "ITC,INE154A01025,FMCG,150,0,410.00,0\n";
} // namespace

// ── WelcomeSheet ─────────────────────────────────────────────────────────────

WelcomeSheet::WelcomeSheet(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Set up Tickora");
    setModal(true);
    resize(720, 600);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(24, 20, 24, 18);
    v->setSpacing(14);
    v->addWidget(sheetHead("Set up Tickora", "Engine and feeds. Everything can change later in Settings.", 1));

    auto* ai = new KCard("AI engine");
    for (const QString& id : {QString("ollama"), QString("lmstudio")}) {
        const auto p = Llm::provider(id);
        auto* st = new QLabel("Checking…");
        auto* use = button("Use");
        use->setEnabled(false);
        ai->body()->addWidget(groupRow("cpu", p.name + " · on this Mac", st, use));
        detect(id, st, use);
    }
    auto* keyDetail = new QLabel("OpenAI, Anthropic, Gemini and others · key stored in " + SecretStore::backendName());
    auto* addKey = button("Add key…");
    connect(addKey, &QPushButton::clicked, this, [this] {
        emit settingsRequested();
        reject();
    });
    ai->body()->addWidget(groupRow("key", "API provider", keyDetail, addKey));
    picked_ = label("", "cardSub");
    picked_->setTextFormat(Qt::RichText);
    ai->body()->addWidget(picked_);
    v->addWidget(ai);

    auto* feeds = new KCard("Data feeds");
    auto onChip = [](const QString& t) { return chip(t, ChipKind::Up); };
    feeds->body()->addWidget(groupRow("chart", "NSE / BSE prices", new QLabel("Free delayed quotes and history"), onChip("On")));
    const int nf = News::activeFeeds().size();
    feeds->body()->addWidget(groupRow("feed", "News", new QLabel("RSS feeds, tagged to your holdings"),
                                      nf ? onChip(QString("%1 feeds").arg(nf)) : chip("Off")));
    feeds->body()->addWidget(groupRow("file", "Fundamentals", new QLabel("Results, ratios and ownership"), onChip("On")));
    auto* fred = button("Add key…");
    connect(fred, &QPushButton::clicked, this, [this] {
        emit settingsRequested();
        reject();
    });
    feeds->body()->addWidget(groupRow("globe", "Macro · FRED", new QLabel("Rates, inflation, FX · free API key"), fred));
    v->addWidget(feeds);

    auto* chips = new QHBoxLayout;
    chips->setSpacing(6);
    chips->addWidget(chip("Telemetry off"));
    chips->addWidget(chip("Read-only · no orders"));
    chips->addWidget(chip("Keys in " + SecretStore::backendName()));
    chips->addStretch();
    auto* skip = button("Skip");
    auto* next = prominent("Continue");
    chips->addWidget(skip);
    chips->addWidget(next);
    v->addStretch();
    v->addLayout(chips);
    connect(skip, &QPushButton::clicked, this, &QDialog::reject);
    connect(next, &QPushButton::clicked, this, &QDialog::accept);
}

void WelcomeSheet::detect(const QString& id, QLabel* status, QPushButton* use) {
    Llm::instance().listModels(id, this, [this, id, status, use](bool ok, const QVector<ModelInfo>& models, const QString&) {
        const auto p = Llm::provider(id);
        if (!ok || models.isEmpty()) {
            status->setText(QString("Not running at %1").arg(QUrl(Llm::baseUrl(id)).authority()));
            use->setText("Check again");
            use->setEnabled(true);
            disconnect(use, nullptr, this, nullptr);
            connect(use, &QPushButton::clicked, this, [this, id, status, use] {
                status->setText("Checking…");
                detect(id, status, use);
            });
            return;
        }
        status->setText(QString("Detected · %1 model%2 · %3").arg(models.size()).arg(models.size() == 1 ? "" : "s").arg(models.first().id));
        use->setText("Use");
        use->setEnabled(true);
        disconnect(use, nullptr, this, nullptr);
        const QString model = models.first().id;
        connect(use, &QPushButton::clicked, this, [this, id, model, p] {
            AppSettings::instance().setValue(keys::kDefaultProvider, id);
            AppSettings::instance().setValue(keys::kDefaultModel, model);
            picked_->setText(QString("<span style='color:%1'>✓</span> Using %2 on %3").arg(hex(Up), model.toHtmlEscaped(), p.name));
        });
        if (Llm::defaultModel().isEmpty())
            use->click(); // first engine found becomes the default; another can be picked
    });
}

// ── ImportSheet ──────────────────────────────────────────────────────────────

ImportSheet::ImportSheet(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Import holdings");
    setModal(true);
    resize(980, 740);
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(24, 20, 24, 18);
    v->setSpacing(14);
    v->addWidget(sheetHead("Import holdings", "Positions only. Tickora never sees order or fund permissions.", 2));

    auto* h = new QHBoxLayout;
    h->setSpacing(14);
    auto* src = new KCard("Source");
    src->setFixedWidth(200);
    auto* fileBtn = button("File · CSV");
    fileBtn->setIcon(icon("file", color(Accent), 15));
    auto* brokerBtn = button("Broker sign-in…");
    brokerBtn->setIcon(icon("link", color(Accent), 15));
    auto* manualBtn = button("Type positions…");
    manualBtn->setIcon(icon("pencil", color(Accent), 15));
    for (auto* b : {fileBtn, brokerBtn, manualBtn}) {
        b->setStyleSheet("text-align: left;");
        src->body()->addWidget(b);
    }
    src->body()->addWidget(label("Zerodha, Upstox, Groww, Angel One and most brokers export holdings as CSV.", "cardSub", true));
    src->body()->addStretch();
    h->addWidget(src);
    connect(fileBtn, &QPushButton::clicked, this, &ImportSheet::chooseFile);
    connect(brokerBtn, &QPushButton::clicked, this, [this] {
        emit settingsRequested();
        reject();
    });
    connect(manualBtn, &QPushButton::clicked, this, [this] {
        emit manualRequested();
        reject();
    });

    auto* right = new QVBoxLayout;
    right->setSpacing(12);
    empty_ = new KCard;
    auto* ec = static_cast<KCard*>(empty_);
    ec->body()->addWidget(label("Choose a holdings file to see how Tickora reads it before anything is saved.", "note", true));
    auto* choose = prominent("Choose file…");
    connect(choose, &QPushButton::clicked, this, &ImportSheet::chooseFile);
    ec->body()->addWidget(choose, 0, Qt::AlignLeft);
    right->addWidget(empty_);

    body_ = new QWidget;
    auto* bl = new QVBoxLayout(body_);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(12);
    auto* fc = new KCard;
    auto* fr = new QHBoxLayout;
    auto* fi = new QLabel;
    fi->setPixmap(iconPixmap("file", color(Accent), 20));
    fr->addWidget(fi);
    auto* ft = new QVBoxLayout;
    ft->setSpacing(1);
    file_ = new QLabel;
    file_->setStyleSheet("font-weight: 600;");
    fileMeta_ = label("", "cardSub");
    ft->addWidget(file_);
    ft->addWidget(fileMeta_);
    fr->addLayout(ft, 1);
    auto* replace = button("Replace…");
    connect(replace, &QPushButton::clicked, this, &ImportSheet::chooseFile);
    fr->addWidget(replace);
    fc->body()->addLayout(fr);
    bl->addWidget(fc);

    auto* mc = new KCard("Column mapping");
    mapping_ = table({"File column", "Sample", "Maps to", "Status"});
    mapping_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    mapping_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    mapping_->setMinimumHeight(5 * (baseFontPx() + 17) + 30);
    mapping_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    mc->body()->addWidget(mapping_);
    bl->addWidget(mc, 1);

    auto* pc = new KCard("Preview");
    preview_ = table({"Symbol", "Exch.", "Qty", "Avg price", "Invested", "Match"});
    preview_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    preview_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    preview_->setMinimumHeight(5 * (baseFontPx() + 17) + 30);
    preview_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pc->body()->addWidget(preview_);
    total_ = label("", "cardSub");
    total_->setTextFormat(Qt::RichText);
    pc->body()->addWidget(total_);
    bl->addWidget(pc, 1);
    right->addWidget(body_, 1);
    body_->hide();
    h->addLayout(right, 1);
    v->addLayout(h, 1);

    auto* foot = new QHBoxLayout;
    foot->addWidget(chip("Stored on this computer"));
    status_ = label("", "cardSub");
    foot->addWidget(status_);
    foot->addStretch();
    auto* back = button("Back");
    import_ = prominent("Import");
    import_->setEnabled(false);
    foot->addWidget(back);
    foot->addWidget(import_);
    v->addLayout(foot);
    connect(back, &QPushButton::clicked, this, &QDialog::reject);
    connect(import_, &QPushButton::clicked, this, &ImportSheet::importNow);
}

void ImportSheet::loadSample() { showResult(Portfolio::parseCsv(QByteArray(kSample), "csv"), "sample-holdings.csv"); }

void ImportSheet::chooseFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Import holdings",
                                                      QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                                                      "Holdings or tradebook (*.csv *.txt *.tsv)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        status_->setText("Could not open that file");
        return;
    }
    showResult(Portfolio::parseCsv(f.readAll(), "csv"), QFileInfo(path).fileName());
}

void ImportSheet::showResult(const CsvImportResult& r, const QString& fileName) {
    result_ = r;
    empty_->hide();
    body_->show();
    file_->setText(fileName);
    if (!r.error.isEmpty()) {
        fileMeta_->setText("Not read: " + r.error + " PDF statements (CAS) are not supported; export a CSV from your broker.");
        mapping_->setRowCount(0);
        preview_->setRowCount(0);
        import_->setEnabled(false);
        import_->setText("Import");
        total_->clear();
        return;
    }
    const int used = r.columns.size();
    fileMeta_->setText(QString("%1 rows · %2 columns · header found · %3 of %2 columns used")
                           .arg(r.rows)
                           .arg(r.header.size())
                           .arg(used));
    mapping_->setRowCount(r.header.size());
    for (int c = 0; c < r.header.size(); ++c) {
        QString to;
        for (auto it = r.columns.begin(); it != r.columns.end(); ++it)
            if (it.value() == c)
                to = it.key();
        mapping_->setItem(c, 0, cell(r.header[c], QColor(), false, true));
        mapping_->setItem(c, 1, cell(r.sample.value(c).trimmed().remove('"'), color(TextMid)));
        mapping_->setItem(c, 2, cell(to.isEmpty() ? QString("Ignore") : to, to.isEmpty() ? color(TextDim) : color(Text)));
        mapping_->setItem(c, 3, cell(to.isEmpty() ? QString("Skipped") : QString("✓ Mapped"), to.isEmpty() ? color(TextDim) : color(Up)));
    }

    preview_->setRowCount(r.holdings.size());
    double inv = 0;
    for (int i = 0; i < r.holdings.size(); ++i) {
        const auto& h = r.holdings[i];
        inv += h.invested();
        preview_->setItem(i, 0, cell(h.symbol, QColor(), false, true));
        preview_->setItem(i, 1, cell(h.exchange));
        preview_->setItem(i, 2, numCell(h.qty, fmt::number(h.qty, h.qty == std::floor(h.qty) ? 0 : 2)));
        preview_->setItem(i, 3, numCell(h.avg, fmt::number(h.avg)));
        preview_->setItem(i, 4, numCell(h.invested(), fmt::number(h.invested(), 0)));
        const bool known = !h.yahoo.isEmpty();
        preview_->setItem(i, 5, cell(known ? QString("✓ %1").arg(h.yahoo) : QString("Name lookup on import"),
                                     known ? color(Up) : color(TextMid)));
    }

    total_->setText(QString("<b>%1 holdings</b> · %2 invested%3")
                        .arg(r.holdings.size())
                        .arg(fmt::money(inv, "INR", 0))
                        .arg(r.transactions.isEmpty() ? QString() : QString(" · %1 trades").arg(r.transactions.size())));
    import_->setEnabled(!r.holdings.isEmpty());
    import_->setText(QString("Import %1 holding%2").arg(r.holdings.size()).arg(r.holdings.size() == 1 ? "" : "s"));
}

void ImportSheet::importNow() {
    if (result_.holdings.isEmpty())
        return;
    import_->setEnabled(false);
    status_->setText("Matching names to market symbols…");
    if (!result_.transactions.isEmpty())
        Portfolio::instance().addTransactions(result_.transactions);
    resolve(result_.holdings, 0);
}

void ImportSheet::resolve(QVector<Holding> list, int i) {
    while (i < list.size() && !list[i].yahoo.isEmpty())
        ++i;
    if (i >= list.size()) {
        Portfolio::instance().replaceSource("csv", list);
        accept();
        return;
    }
    MarketData::instance().search(list[i].name.isEmpty() ? list[i].symbol : list[i].name, this,
                                  [this, list, i](const QVector<SearchHit>& hits, const QVector<NewsHit>&, const QString&) mutable {
                                      for (const auto& h : hits)
                                          if (h.symbol.endsWith(".NS") || h.symbol.endsWith(".BO")) {
                                              list[i].yahoo = h.symbol;
                                              list[i].symbol = h.symbol.section('.', 0, 0);
                                              break;
                                          }
                                      if (list[i].yahoo.isEmpty())
                                          list[i].yahoo = list[i].symbol; // left as is; shows "—" price
                                      resolve(list, i + 1);
                                  });
}

} // namespace tickora::ui
