// Tickora — AGPL-3.0
#include "ui/MainWindow.h"

#include "update/Updater.h"

#include "ai/Llm.h"
#include "ai/Mcp.h"
#include "core/AppSettings.h"
#include "core/Format.h"
#include "core/SecretStore.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "ui/AskAiTab.h"
#include "ui/HomeTab.h"
#include "ui/NewsTab.h"
#include "ui/PortfolioTab.h"
#include "ui/SettingsTab.h"
#include "ui/StockTab.h"
#include "ui/Widgets.h"

#include <QHBoxLayout>
#include <QKeySequence>
#include <QShortcut>
#include <QApplication>
#include <QTimer>
#include <QVBoxLayout>

namespace tickora::ui {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Tickora");
    setMinimumSize(1120, 720);
    resize(1440, 900);

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* v = new QVBoxLayout(root);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addWidget(buildHeader());

    auto* mid = new QHBoxLayout;
    mid->setSpacing(0);
    mid->addWidget(buildSidebar());
    stack_ = new QStackedWidget;
    home_ = new HomeTab;
    portfolio_ = new PortfolioTab;
    stock_ = new StockTab;
    news_ = new NewsTab;
    ai_ = new AskAiTab;
    settings_ = new SettingsTab;
    for (QWidget* w : {static_cast<QWidget*>(home_), static_cast<QWidget*>(portfolio_), static_cast<QWidget*>(stock_),
                       static_cast<QWidget*>(news_), static_cast<QWidget*>(ai_), static_cast<QWidget*>(settings_)})
        stack_->addWidget(w);
    mid->addWidget(stack_, 1);
    v->addLayout(mid, 1);
    v->addWidget(buildFooter());
    setCentralWidget(root);

    // Cross-tab navigation.
    for (TabBase* t : {static_cast<TabBase*>(home_), static_cast<TabBase*>(portfolio_), static_cast<TabBase*>(news_),
                       static_cast<TabBase*>(stock_), static_cast<TabBase*>(ai_), static_cast<TabBase*>(settings_)}) {
        connect(t, &TabBase::openStockRequested, this, &MainWindow::openStock);
        connect(t, &TabBase::askAiRequested, this, &MainWindow::askAi);
        connect(t, &TabBase::settingsRequested, this, &MainWindow::openSettings);
    }
    connect(settings_, &SettingsTab::configChanged, this, &MainWindow::refreshFooter);
    connect(settings_, &SettingsTab::configChanged, ai_, &AskAiTab::refreshModel);
    connect(settings_, &SettingsTab::configChanged, home_, &HomeTab::refreshCards);
    connect(settings_, &SettingsTab::importFileRequested, this, [this] {
        showTab(TabPortfolio);
        portfolio_->importCsv();
    });

    // Keyboard: F1–F5, F9 as in the mockup; Cmd/Ctrl+1–5 and Cmd/Ctrl+, too.
    const int fkeys[] = {Qt::Key_F1, Qt::Key_F2, Qt::Key_F3, Qt::Key_F4, Qt::Key_F5, Qt::Key_F9};
    for (int i = 0; i < 6; ++i) {
        auto* s = new QShortcut(QKeySequence(fkeys[i]), this);
        connect(s, &QShortcut::activated, this, [this, i] { showTab(i); });
        if (i < 5) {
            auto* c = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + i)), this);
            connect(c, &QShortcut::activated, this, [this, i] { showTab(i); });
        }
    }
    auto* pref = new QShortcut(QKeySequence::Preferences, this);
    connect(pref, &QShortcut::activated, this, [this] { showTab(TabSettings); });
    auto* find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this] { search_->setFocus(); search_->selectAll(); });

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::refreshIndices);
    timer->start(60 * 1000);
    QTimer::singleShot(200, this, &MainWindow::refreshIndices);
    QTimer::singleShot(300, this, [] { McpManager::instance().refresh(); });
    // Optional update check (Settings › About). Quiet: only the footer changes when a newer version exists.
    if (Updater::autoCheck() && !qApp->arguments().contains("--screenshots"))
        QTimer::singleShot(5000, this, [] { Updater::instance().check([](bool, const Release&, const QString&) {}); });

    refreshFooter();
    // First run: no AI chosen yet → start on Settings.
    showTab(Llm::defaultModel().isEmpty() ? TabSettings : TabHome);
}

QWidget* MainWindow::buildHeader() {
    auto* w = new QWidget;
    w->setObjectName("header");
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(24, 10, 24, 10);
    l->setSpacing(20);
    auto* logo = new QLabel("TICKORA");
    logo->setObjectName("logo");
    l->addWidget(logo);
    search_ = new QLineEdit;
    search_->setPlaceholderText("> Search a stock or ask the AI…");
    search_->setAccessibleName("Search a stock or ask the AI");
    search_->setClearButtonEnabled(true);
    search_->setMaximumWidth(520);
    search_->setMinimumWidth(300);
    connect(search_, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    l->addWidget(search_, 1);
    l->addStretch();
    for (const auto& idx : headerIndices()) {
        auto* lab = new QLabel;
        lab->setTextFormat(Qt::RichText);
        lab->setText(QString("<span style='color:%1'>%2</span>&nbsp; —").arg(theme::hex(theme::TextDim), idx.label));
        indexLabels_.insert(idx.symbol, lab);
        l->addWidget(lab);
    }
    return w;
}

QWidget* MainWindow::buildSidebar() {
    auto* w = new QWidget;
    w->setObjectName("sidebar");
    w->setFixedWidth(200);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 20, 0, 20);
    l->setSpacing(2);
    const QStringList names = {"F1  HOME", "F2  PORTFOLIO", "F3  STOCK", "F4  NEWS", "F5  ASK AI", "F9  SETTINGS"};
    for (int i = 0; i < names.size(); ++i) {
        if (i == 5)
            l->addStretch();
        auto* b = new QPushButton(names[i]);
        b->setObjectName("navItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, i] { showTab(i); });
        nav_ << b;
        l->addWidget(b);
    }
    if (names.size() < 6)
        l->addStretch();
    return w;
}

QWidget* MainWindow::buildFooter() {
    auto* w = new QWidget;
    w->setObjectName("footer");
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(24, 7, 24, 7);
    l->setSpacing(28);
    fMarket_ = label("", "footerItem");
    fAi_ = label("", "footerItem");
    fKeys_ = label("", "footerItem");
    fMarket_->setTextFormat(Qt::RichText);
    l->addWidget(fMarket_);
    l->addWidget(fAi_);
    l->addWidget(fKeys_);
    l->addWidget(label("TELEMETRY: OFF", "footerItem"));
    l->addWidget(label("ANALYSIS ONLY · NO TRADING", "footerItem"));
    l->addStretch();
    auto* upd = linkButton("");
    upd->hide();
    connect(upd, &QPushButton::clicked, this, [this] { showTab(TabSettings); });
    connect(&Updater::instance(), &Updater::availableChanged, upd, [upd](const Release& r) {
        upd->setVisible(r.valid);
        upd->setText(QString("UPDATE %1 READY · INSTALL IN SETTINGS").arg(r.version));
    });
    l->addWidget(upd);
    l->addWidget(label("v" TICKORA_VERSION, "footerItem"));
    return w;
}

void MainWindow::refreshFooter() {
    const QString prov = Llm::defaultProvider();
    const auto p = Llm::provider(prov);
    fAi_->setText(p.id.isEmpty() ? "AI: NOT SET UP"
                                 : QString("AI: %1 (%2)").arg(p.name.toUpper(), p.local ? "LOCAL" : "CLOUD"));
    fKeys_->setText("KEYS: " + SecretStore::backendName());
}

void MainWindow::refreshIndices() {
    QStringList syms;
    for (const auto& i : headerIndices())
        syms << i.symbol;
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        int ok = 0;
        for (const auto& idx : headerIndices()) {
            const auto it = q.find(idx.symbol);
            auto* lab = indexLabels_.value(idx.symbol);
            if (!lab)
                continue;
            if (it == q.end() || !it->valid) {
                lab->setText(QString("<span style='color:%1'>%2</span>&nbsp; —").arg(theme::hex(theme::TextDim), idx.label));
                continue;
            }
            ++ok;
            const bool fx = idx.symbol.endsWith("=X");
            lab->setText(QString("<span style='color:%1'>%2</span>&nbsp; %3 %4")
                             .arg(theme::hex(theme::TextDim), idx.label, fmt::number(it->price, 2),
                                  fx ? QString()
                                     : QString("<span style='color:%1'>%2</span>")
                                           .arg(fmt::changeColor(it->changePct()).name(), fmt::percent(it->changePct()))));
        }
        fMarket_->setText(ok ? QString("<span style='color:%1'>●</span> MARKET DATA · DELAYED").arg(theme::hex(theme::Up))
                             : QString("<span style='color:%1'>●</span> MARKET DATA OFFLINE").arg(theme::hex(theme::Down)));
    });
}

void MainWindow::showTab(int i) {
    if (i < 0 || i >= stack_->count())
        return;
    stack_->setCurrentIndex(i);
    for (int k = 0; k < nav_.size(); ++k)
        nav_[k]->setChecked(k == i);
    if (auto* w = qobject_cast<TabBase*>(stack_->widget(i)))
        QTimer::singleShot(0, w, &TabBase::activated);
}

void MainWindow::openStock(const QString& symbol) {
    showTab(TabStock);
    stock_->load(symbol);
}

void MainWindow::askAi(const QString& question) {
    showTab(TabAskAi);
    ai_->ask(question);
}

void MainWindow::openSettings() { showTab(TabSettings); }

void MainWindow::onSearch() {
    const QString q = search_->text().trimmed();
    if (q.isEmpty())
        return;
    search_->clear();
    // A question goes to the AI; anything else is a stock search.
    const bool question = q.endsWith('?') || q.split(' ', Qt::SkipEmptyParts).size() >= 4 ||
                          q.startsWith("ask ", Qt::CaseInsensitive);
    if (question)
        askAi(q.startsWith("ask ", Qt::CaseInsensitive) ? q.mid(4) : q);
    else {
        showTab(TabStock);
        stock_->search(q);
    }
}

} // namespace tickora::ui
