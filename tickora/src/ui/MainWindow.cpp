// Tickora — AGPL-3.0
#include "ui/MainWindow.h"

#include "ai/Llm.h"
#include "ai/Mcp.h"
#include "core/AppSettings.h"
#include "core/Format.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/Portfolio.h"
#include "ui/AskAiTab.h"
#include "ui/HomeTab.h"
#include "ui/NewsTab.h"
#include "ui/PortfolioTab.h"
#include "ui/SettingsTab.h"
#include "ui/StockTab.h"
#include "ui/Widgets.h"
#include "ui/kit/Kit.h"
#include "ui/markets/MarketsTab.h"
#include "ui/setup/SetupSheets.h"
#include "update/Updater.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QShortcut>
#include <QTimer>
#include <algorithm>

namespace tickora::ui {

using namespace tickora::theme;

namespace {
struct NavDef {
    int tab;
    const char* icon;
    const char* label;
};
const NavDef kNav[] = {{TabHome, "today", "Today"},        {TabPortfolio, "pie", "Portfolio"},
                       {TabMarkets, "globe", "Markets"},   {TabNews, "news", "News"},
                       {TabAskAi, "spark", "Ask Tickora"}};

QString shortSym(const QString& s) {
    static const QHash<QString, QString> idx = {{"^NSEI", "NIFTY 50"}, {"^NSEBANK", "BANK NIFTY"}, {"^BSESN", "SENSEX"},
                                                {"^CNXIT", "NIFTY IT"}, {"INR=X", "USD/INR"}};
    if (idx.contains(s))
        return idx.value(s);
    return s.section('.', 0, 0);
}
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Tickora");
    setMinimumSize(1120, 720);
    resize(1440, 900);

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* h = new QHBoxLayout(root);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    nav_ = QVector<QPushButton*>(TabSettings + 1, nullptr);
    h->addWidget(buildSidebar());

    stack_ = new QStackedWidget;
    home_ = new HomeTab;
    portfolio_ = new PortfolioTab;
    markets_ = new MarketsTab;
    news_ = new NewsTab;
    ai_ = new AskAiTab;
    stock_ = new StockTab;
    settings_ = new SettingsTab;
    const QList<TabBase*> pages = {home_, portfolio_, markets_, news_, ai_, stock_, settings_};
    for (TabBase* t : pages) {
        stack_->addWidget(t);
        connect(t, &TabBase::openStockRequested, this, &MainWindow::openStock);
        connect(t, &TabBase::askAiRequested, this, &MainWindow::askAi);
        connect(t, &TabBase::settingsRequested, this, &MainWindow::openSettings);
        connect(t, &TabBase::searchRequested, this, &MainWindow::onSearch);
        connect(t, &TabBase::importRequested, this, &MainWindow::importHoldings);
    }
    h->addWidget(stack_, 1);
    setCentralWidget(root);
    // Nothing shows a focus ring until the keyboard is used.
    root->setFocusPolicy(Qt::ClickFocus);
    QTimer::singleShot(0, root, [root] { root->setFocus(); });

    connect(settings_, &SettingsTab::configChanged, this, &MainWindow::refreshStatus);
    connect(settings_, &SettingsTab::configChanged, ai_, &AskAiTab::refreshModel);
    connect(settings_, &SettingsTab::configChanged, home_, &HomeTab::refreshCards);
    connect(settings_, &SettingsTab::importFileRequested, this, &MainWindow::importHoldings);
    connect(&Portfolio::instance(), &Portfolio::changed, this, &MainWindow::refreshWatchlist);

    // Keyboard: ⌘1–⌘5 for the sidebar pages, ⌘, Settings, ⌘K search; F1–F5 and F9 as before.
    for (int i = 0; i < 5; ++i) {
        auto* c = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + i)), this);
        connect(c, &QShortcut::activated, this, [this, i] { showTab(kNav[i].tab); });
    }
    const QPair<int, int> fkeys[] = {{Qt::Key_F1, TabHome}, {Qt::Key_F2, TabPortfolio}, {Qt::Key_F3, TabStock},
                                     {Qt::Key_F4, TabNews}, {Qt::Key_F5, TabAskAi},     {Qt::Key_F9, TabSettings}};
    for (const auto& [key, tab] : fkeys) {
        auto* s = new QShortcut(QKeySequence(key), this);
        connect(s, &QShortcut::activated, this, [this, tab = tab] { showTab(tab); });
    }
    auto* pref = new QShortcut(QKeySequence::Preferences, this);
    connect(pref, &QShortcut::activated, this, [this] { showTab(TabSettings); });
    for (const QKeySequence& ks : {QKeySequence(Qt::CTRL | Qt::Key_K), QKeySequence(QKeySequence::Find)}) {
        auto* find = new QShortcut(ks, this);
        connect(find, &QShortcut::activated, this, [this] {
            if (auto* t = qobject_cast<TabBase*>(stack_->currentWidget()); t && t->toolbar()) {
                t->toolbar()->search()->setFocus();
                t->toolbar()->search()->selectAll();
            }
        });
    }

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::refreshWatchlist);
    timer->start(60 * 1000);
    QTimer::singleShot(200, this, &MainWindow::refreshWatchlist);
    QTimer::singleShot(300, this, [] { McpManager::instance().refresh(); });
    // Optional update check (Settings › About). Quiet: only the sidebar changes when a newer version exists.
    if (Updater::autoCheck() && !qApp->arguments().contains("--screenshots"))
        QTimer::singleShot(5000, this, [] { Updater::instance().check([](bool, const Release&, const QString&) {}); });

    refreshStatus();
    showTab(TabHome);
    // First run: a short setup sheet instead of the full Settings page.
    if (Llm::defaultModel().isEmpty() && !AppSettings::instance().flag(keys::kFirstRunDone, false) &&
        !qApp->arguments().contains("--screenshots"))
        QTimer::singleShot(400, this, &MainWindow::showWelcome);
}

QWidget* MainWindow::buildSidebar() {
    auto* w = new QWidget;
    w->setObjectName("sidebar");
    w->setAttribute(Qt::WA_StyledBackground, true);
    w->setFixedWidth(224);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(10, 16, 10, 12);
    l->setSpacing(1);
    for (const auto& n : kNav) {
        auto* b = new QPushButton(n.label);
        b->setObjectName("navItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setIconSize(QSize(16, 16));
        const int tab = n.tab;
        connect(b, &QPushButton::clicked, this, [this, tab] { showTab(tab); });
        nav_[tab] = b;
        l->addWidget(b);
    }
    auto* wh = new QHBoxLayout;
    wh->setContentsMargins(9, 16, 9, 5);
    wh->addWidget(kit::sectionHead("Watchlist"));
    wh->addStretch();
    wh->addWidget(kit::sectionHead("Chg"));
    l->addLayout(wh);
    watchBox_ = new QVBoxLayout;
    watchBox_->setSpacing(1);
    l->addLayout(watchBox_);
    l->addStretch();

    auto* sep = new QFrame;
    sep->setFixedHeight(1);
    sep->setStyleSheet(QString("background: %1;").arg(hex(Border)));
    l->addWidget(sep);
    auto* status = new QVBoxLayout;
    status->setContentsMargins(9, 8, 9, 4);
    status->setSpacing(4);
    sMarket_ = new QLabel;
    sAi_ = new QLabel;
    for (auto* s : {sMarket_, sAi_}) {
        s->setObjectName("tbSub");
        s->setTextFormat(Qt::RichText);
        status->addWidget(s);
    }
    update_ = new QPushButton;
    update_->setProperty("flat", true);
    update_->hide();
    connect(update_, &QPushButton::clicked, this, [this] { showTab(TabSettings); });
    connect(&Updater::instance(), &Updater::availableChanged, this, [this](const Release& r) {
        update_->setVisible(r.valid);
        update_->setText(QString("Update %1 ready").arg(r.version));
    });
    status->addWidget(update_, 0, Qt::AlignLeft);
    l->addLayout(status);
    auto* set = new QPushButton("Settings");
    set->setObjectName("navItem");
    set->setCheckable(true);
    set->setCursor(Qt::PointingHandCursor);
    set->setIconSize(QSize(16, 16));
    set->setToolTip(QKeySequence(QKeySequence::Preferences).toString(QKeySequence::NativeText));
    connect(set, &QPushButton::clicked, this, [this] { showTab(TabSettings); });
    nav_[TabSettings] = set;
    l->addWidget(set);
    refreshNavIcons();
    return w;
}

void MainWindow::refreshNavIcons() {
    for (int i = 0; i < nav_.size(); ++i) {
        auto* b = nav_[i];
        if (!b)
            continue;
        QString name = "gear";
        for (const auto& n : kNav)
            if (n.tab == i)
                name = n.icon;
        const QColor c = b->isChecked() ? color(Text) : (i == TabSettings ? color(TextMid) : color(Accent));
        b->setIcon(kit::icon(name, c, 16));
    }
}

void MainWindow::refreshWatchlist() {
    QStringList syms = {"^NSEI", "^NSEBANK"};
    const auto watch = Portfolio::instance().watchlist();
    for (const auto& s : watch)
        if (!syms.contains(s.toUpper()))
            syms << s.toUpper();
    if (watch.isEmpty()) {
        auto hs = Portfolio::instance().holdings();
        std::sort(hs.begin(), hs.end(), [](const Holding& a, const Holding& b) { return a.value() > b.value(); });
        for (const auto& h : hs.mid(0, 6))
            if (!h.yahoo.isEmpty() && !syms.contains(h.yahoo.toUpper()))
                syms << h.yahoo.toUpper();
    }
    syms = syms.mid(0, 12);
    // Rebuild rows when the list changed.
    if (QStringList(watchRows_.keys()).size() != syms.size() || !std::all_of(syms.begin(), syms.end(), [this](const QString& s) { return watchRows_.contains(s); })) {
        while (auto* it = watchBox_->takeAt(0)) {
            delete it->widget();
            delete it;
        }
        watchRows_.clear();
        for (const auto& s : syms) {
            auto* b = new QPushButton;
            b->setObjectName("watchItem");
            b->setCursor(Qt::PointingHandCursor);
            b->setCheckable(true);
            b->setAccessibleName(shortSym(s));
            b->setMinimumHeight(26);
            auto* row = new QHBoxLayout(b);
            row->setContentsMargins(8, 0, 8, 0);
            row->setSpacing(4);
            auto* name = new QLabel(shortSym(s));
            name->setStyleSheet("font-weight: 500; background: transparent;");
            auto* px = new QLabel(QStringLiteral("—"));
            px->setStyleSheet(QString("color: %1; background: transparent;").arg(hex(TextMid)));
            auto* ch = new QLabel;
            ch->setFixedWidth(50);
            ch->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            ch->setTextFormat(Qt::RichText);
            ch->setStyleSheet("background: transparent;");
            for (auto* lab : {name, px, ch}) {
                lab->setAttribute(Qt::WA_TransparentForMouseEvents);
                lab->setFont(uiFont(baseFontPx() - 1, lab == name ? QFont::Medium : QFont::Normal));
            }
            name->setObjectName("wName");
            px->setObjectName("wPrice");
            ch->setObjectName("wChg");
            row->addWidget(name, 1);
            row->addWidget(px);
            row->addWidget(ch);
            connect(b, &QPushButton::clicked, this, [this, s] { openStock(s); });
            if (watch.contains(s, Qt::CaseInsensitive)) {
                b->setContextMenuPolicy(Qt::CustomContextMenu);
                connect(b, &QPushButton::customContextMenuRequested, this, [this, b, s](const QPoint& pt) {
                    QMenu m;
                    m.addAction("Remove from watchlist", [s] { Portfolio::instance().removeWatch(s); });
                    m.exec(b->mapToGlobal(pt));
                });
            }
            watchRows_.insert(s, b);
            watchBox_->addWidget(b);
        }
    }
    MarketData::instance().quotes(syms, this, [this](const QHash<QString, Quote>& q) {
        int ok = 0;
        for (auto it = watchRows_.begin(); it != watchRows_.end(); ++it) {
            const auto qi = q.find(it.key());
            if (qi == q.end() || !qi->valid)
                continue;
            ++ok;
            if (auto* px = it.value()->findChild<QLabel*>("wPrice"))
                px->setText(fmt::number(qi->price, qi->price >= 1000 ? 0 : 2));
            if (auto* ch = it.value()->findChild<QLabel*>("wChg"))
                ch->setText(kit::pctSpan(qi->changePct()));
        }
        sMarket_->setText(ok ? QString("<span style='color:%1'>●</span>&nbsp; NSE · delayed").arg(hex(Up))
                             : QString("<span style='color:%1'>●</span>&nbsp; Market data offline").arg(hex(Down)));
    });
}

void MainWindow::refreshStatus() {
    const auto p = Llm::provider(Llm::defaultProvider());
    const QString model = Llm::defaultModel();
    if (p.id.isEmpty() || model.isEmpty())
        sAi_->setText(QString("<span style='color:%1'>●</span>&nbsp; AI not set up").arg(hex(TextDim)));
    else
        sAi_->setText(QString("<span style='color:%1'>●</span>&nbsp; %2 · %3")
                          .arg(hex(Up), model.left(22).toHtmlEscaped(), p.local ? "on this Mac" : p.name.toHtmlEscaped()));
    if (sMarket_->text().isEmpty())
        sMarket_->setText(QString("<span style='color:%1'>●</span>&nbsp; NSE · delayed").arg(hex(TextDim)));
}

void MainWindow::showTab(int i) {
    if (i < 0 || i >= stack_->count())
        return;
    stack_->setCurrentIndex(i);
    for (int k = 0; k < nav_.size(); ++k)
        if (nav_[k])
            nav_[k]->setChecked(k == i);
    refreshNavIcons();
    if (i != TabStock)
        for (auto* b : watchRows_)
            b->setChecked(false);
    if (auto* w = qobject_cast<TabBase*>(stack_->widget(i)))
        QTimer::singleShot(0, w, &TabBase::activated);
}

void MainWindow::openStock(const QString& symbol) {
    showTab(TabStock);
    stock_->load(symbol);
    for (auto it = watchRows_.begin(); it != watchRows_.end(); ++it)
        it.value()->setChecked(it.key().compare(symbol, Qt::CaseInsensitive) == 0);
}

void MainWindow::askAi(const QString& question) {
    showTab(TabAskAi);
    ai_->ask(question);
}

void MainWindow::openSettings() { showTab(TabSettings); }

void MainWindow::onSearch(const QString& q) {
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

void MainWindow::importHoldings() {
    ImportSheet sheet(this);
    connect(&sheet, &ImportSheet::settingsRequested, this, [this] { showTab(TabSettings); });
    connect(&sheet, &ImportSheet::manualRequested, this, [this] {
        showTab(TabPortfolio);
        QTimer::singleShot(0, portfolio_, &PortfolioTab::addManual);
    });
    if (sheet.exec() == QDialog::Accepted) {
        showTab(TabPortfolio);
        Portfolio::instance().refreshPrices();
    }
}

void MainWindow::showWelcome() {
    WelcomeSheet w(this);
    connect(&w, &WelcomeSheet::settingsRequested, this, [this] { showTab(TabSettings); });
    const int r = w.exec();
    AppSettings::instance().setValue(keys::kFirstRunDone, true);
    refreshStatus();
    ai_->refreshModel();
    if (r == QDialog::Accepted)
        importHoldings();
}

void MainWindow::grabSheets(const QString& dir) {
    WelcomeSheet w(this);
    w.show();
    QApplication::processEvents();
    w.grab().save(dir + "/setup.png");
    w.hide();
    ImportSheet s(this);
    s.loadSample();
    s.show();
    QApplication::processEvents();
    s.grab().save(dir + "/import.png");
    s.hide();
}

} // namespace tickora::ui
