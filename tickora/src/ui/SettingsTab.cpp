// Tickora — AGPL-3.0
#include "ui/SettingsTab.h"

#include "ui/kit/Kit.h"
#include <QKeySequence>
#include <QScrollArea>
#include <QStackedWidget>

#include "update/Updater.h"

#include "ai/Llm.h"
#include "ai/Mcp.h"
#include "brokers/Brokers.h"
#include "core/AppSettings.h"
#include "core/SecretStore.h"
#include "core/Theme.h"
#include "data/MarketData.h"
#include "data/News.h"
#include "data/Portfolio.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSharedPointer>
#include <QUrl>

namespace tickora::ui {

static QColor up() { return theme::color(theme::Up); }
static QColor dim() { return theme::color(theme::TextDim); }
static QColor acc() { return theme::color(theme::Accent); }
static QColor down() { return theme::color(theme::Down); }

// ── ConnectEditor ────────────────────────────────────────────────────────────

ConnectEditor::ConnectEditor(QWidget* parent) : Panel("Add", parent) {
    form_ = new QWidget;
    formLayout_ = new QVBoxLayout(form_);
    formLayout_->setContentsMargins(0, 0, 0, 0);
    formLayout_->setSpacing(12);
    body()->addWidget(form_);
    help_ = label("", "note", true);
    body()->addWidget(help_);
    test_ = button("Test");
    result_ = label("", nullptr, true);
    auto* r1 = new QHBoxLayout;
    r1->addWidget(test_);
    r1->addWidget(result_, 1);
    body()->addLayout(r1);
    save_ = button("Save & continue", true);
    cancel_ = button("Cancel");
    remove_ = button("Remove");
    link_ = linkButton("Where do I get this?");
    body()->addWidget(hbox({save_, cancel_, remove_, link_}));
    connect(cancel_, &QPushButton::clicked, this, [this] {
        hide();
        emit closed();
    });
    connect(link_, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(helpUrl_)); });
    connect(test_, &QPushButton::clicked, this, [this] {
        if (!testFn_)
            return;
        result_->setStyleSheet(QString("color: %1;").arg(dim().name()));
        result_->setText("Testing…");
        test_->setEnabled(false);
        QPointer<ConnectEditor> self(this);
        testFn_(values(), [self](bool ok, QString msg) {
            if (!self)
                return;
            self->test_->setEnabled(true);
            self->result_->setStyleSheet(QString("color: %1;").arg((ok ? up() : down()).name()));
            self->result_->setText((ok ? "✓ Works: " : "✗ Failed: ") + msg);
        });
    });
    connect(save_, &QPushButton::clicked, this, [this] {
        if (!saveFn_)
            return;
        save_->setEnabled(false);
        result_->setStyleSheet(QString("color: %1;").arg(dim().name()));
        result_->setText("Saving…");
        QPointer<ConnectEditor> self(this);
        saveFn_(values(), [self](bool ok, QString msg) {
            if (!self)
                return;
            self->save_->setEnabled(true);
            self->result_->setStyleSheet(QString("color: %1;").arg((ok ? up() : down()).name()));
            self->result_->setText((ok ? "✓ Saved: " : "✗ Not saved: ") + msg);
            if (ok) {
                self->hide();
                emit self->closed();
            }
        });
    });
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (removeFn_)
            removeFn_();
        hide();
        emit closed();
    });
    hide();
}

void ConnectEditor::open(const QString& title, const QString& step, const QVector<EditorField>& fields,
                         const QString& help, const QString& helpUrl, TestFn test, SaveFn save, const QString& saveText,
                         std::function<void()> remove) {
    setTitle(title);
    setMeta(step);
    while (auto* item = formLayout_->takeAt(0)) {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
    edits_.clear();
    for (const auto& f : fields) {
        auto* l = new QLabel(f.label);
        l->setObjectName("cardLabel");
        auto* e = new QLineEdit;
        e->setPlaceholderText(f.placeholder);
        e->setText(f.value);
        if (f.secret)
            e->setEchoMode(QLineEdit::Password);
        l->setBuddy(e);
        formLayout_->addWidget(l);
        formLayout_->addWidget(e);
        edits_ << qMakePair(f.key, e);
    }
    help_->setText(help);
    help_->setVisible(!help.isEmpty());
    helpUrl_ = helpUrl;
    link_->setVisible(!helpUrl.isEmpty());
    testFn_ = std::move(test);
    saveFn_ = std::move(save);
    removeFn_ = std::move(remove);
    test_->setVisible(bool(testFn_));
    remove_->setVisible(bool(removeFn_));
    save_->setText(saveText);
    result_->clear();
    show();
    if (!edits_.isEmpty())
        edits_.first().second->setFocus();
}

ConnectEditor::Values ConnectEditor::values() const {
    Values v;
    for (const auto& p : edits_)
        v.insert(p.first, p.second->text().trimmed());
    return v;
}

// ── SettingsTab ──────────────────────────────────────────────────────────────

SettingsTab::SettingsTab(QWidget* parent) : TabBase(parent) {
    kit::Toolbar* tb = nullptr;
    auto* outer = pageLayoutFixed(this, "Settings", QString(), &tb);
    setup_ = label("", "cardSub");
    setup_->setTextFormat(Qt::RichText);
    tb->right()->addWidget(setup_);

    auto* h = new QHBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    auto* nav = new QWidget;
    nav->setObjectName("settingsNav");
    nav->setFixedWidth(196);
    auto* nl = new QVBoxLayout(nav);
    nl->setContentsMargins(10, 14, 6, 12);
    nl->setSpacing(1);
    pages_ = new QStackedWidget;
    const QVector<QPair<QString, QString>> defs = {{"gear", "General"}, {"cpu", "AI Models"},  {"chart", "Data Feeds"},
                                                   {"link", "Brokers"}, {"news", "News"},     {"shield", "Privacy"},
                                                   {"kbd", "Shortcuts"}};
    for (int i = 0; i < defs.size(); ++i) {
        auto* b = new QPushButton(defs[i].second);
        b->setObjectName("navItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setIcon(kit::icon(defs[i].first, theme::color(theme::Accent), 16));
        b->setIconSize(QSize(16, 16));
        connect(b, &QPushButton::clicked, this, [this, i] { showSection(i); });
        nl->addWidget(b);
        sectionNav_ << b;
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // pages never scroll sideways
        auto* content = new QWidget;
        auto* v = new QVBoxLayout(content);
        v->setContentsMargins(18, 16, 22, 24);
        v->setSpacing(14);
        auto* title = new QLabel(defs[i].second);
        title->setStyleSheet(QString("font-size: %1px; font-weight: 700;").arg(theme::baseFontPx() + 7));
        v->addWidget(title);
        scroll->setWidget(content);
        pages_->addWidget(scroll);
        sections_ << v;
    }
    nl->addStretch();
    nl->addWidget(kit::chip("Telemetry off"), 0, Qt::AlignLeft);
    nl->addSpacing(4);
    nl->addWidget(kit::chip(SecretStore::backendName() == "Keychain" ? QString("Keys in Keychain") : QString("Keys in a local file")), 0, Qt::AlignLeft);
    h->addWidget(nav);
    auto* sep = new QFrame;
    sep->setFixedWidth(1);
    sep->setStyleSheet(QString("background: %1;").arg(theme::hex(theme::Border)));
    h->addWidget(sep);
    h->addWidget(pages_, 1);
    outer->addLayout(h, 1);

    auto* cards = cards_ = new QGridLayout;
    cards->setSpacing(10);
    cAi_ = new Card("AI engine");
    cBroker_ = new Card("Broker");
    cNews_ = new Card("News feeds");
    cKeys_ = new Card("Key storage");
    cards->addWidget(cAi_, 0, 0);
    cards->addWidget(cBroker_, 0, 1);
    cards->addWidget(cNews_, 1, 0);
    cards->addWidget(cKeys_, 1, 1);

    editor_ = new ConnectEditor;
    connect(editor_, &ConnectEditor::closed, this, [this] {
        refreshProviders();
        refreshBrokers();
        refreshMarketData();
        refreshMcp();
        refreshCards();
        emit configChanged();
    });

    sections_[0]->addLayout(cards);
    sections_[0]->addWidget(buildPrivacy());
    sections_[0]->addWidget(buildAbout());
    sections_[1]->addWidget(buildProviders());
    sections_[2]->addWidget(buildMarketData());
    sections_[2]->addWidget(buildMcp());
    sections_[3]->addWidget(buildBrokers());
    sections_[4]->addWidget(buildNews());
    sections_[5]->addWidget(buildAiSees());
    sections_[6]->addWidget(buildShortcuts());
    for (auto* s : sections_)
        s->addStretch();
    showSection(0);

    connect(&McpManager::instance(), &McpManager::toolsChanged, this, &SettingsTab::refreshMcp);
    connect(&Portfolio::instance(), &Portfolio::changed, this, &SettingsTab::refreshCards);
}

void SettingsTab::showSection(int i) {
    pages_->setCurrentIndex(i);
    for (int k = 0; k < sectionNav_.size(); ++k)
        sectionNav_[k]->setChecked(k == i);
}

Panel* SettingsTab::buildShortcuts() {
    auto* p = new Panel("Keyboard");
    auto* g = new QGridLayout;
    g->setHorizontalSpacing(24);
    g->setVerticalSpacing(8);
    auto ks = [](const QKeySequence& k) { return k.toString(QKeySequence::NativeText); };
    const QVector<QPair<QString, QString>> rows = {
        {ks(QKeySequence(Qt::CTRL | Qt::Key_1)) + " – " + ks(QKeySequence(Qt::CTRL | Qt::Key_5)), "Today, Portfolio, Markets, News, Ask Tickora"},
        {ks(QKeySequence(Qt::CTRL | Qt::Key_K)), "Search a stock or ask a question"},
        {ks(QKeySequence(QKeySequence::Preferences)), "Settings"},
        {"F1 · F2 · F3 · F4 · F5 · F9", "Today, Portfolio, Stock, News, Ask Tickora, Settings"},
        {"⏎ · ⇧⏎", "Send a question · new line"},
    };
    for (int r = 0; r < rows.size(); ++r) {
        auto* k = label(rows[r].first, "chip");
        g->addWidget(k, r, 0, Qt::AlignLeft);
        g->addWidget(label(rows[r].second), r, 1);
    }
    g->setColumnStretch(1, 1);
    p->body()->addLayout(g);
    return p;
}

void SettingsTab::clearGrid(QGridLayout* g) {
    while (auto* item = g->takeAt(0)) {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
}

void SettingsTab::showEditorAfter(QWidget* panel) {
    for (auto* l : sections_)
        l->removeWidget(editor_);
    for (int k = 0; k < sections_.size(); ++k) {
        const int i = sections_[k]->indexOf(panel);
        if (i >= 0) {
            sections_[k]->insertWidget(i + 1, editor_);
            showSection(k);
            return;
        }
    }
}

void SettingsTab::activated() {
    refreshProviders();
    for (const auto& p : Llm::providers())
        if (p.local && (p.id != "custom" || AppSettings::instance().value("ai/base_url/custom").isValid()))
            detectLocal(p.id);
    refreshModels();
    refreshBrokers();
    refreshMarketData();
    refreshNews();
    refreshMcp();
    refreshCards();
}

void SettingsTab::refreshCards() {
    const auto p = Llm::provider(Llm::defaultProvider());
    const bool aiDone = !p.id.isEmpty() && !Llm::defaultModel().isEmpty();
    if (aiDone)
        cAi_->set(dotOn((p.local ? "Local · " : "Cloud · ") + p.name), up());
    else
        cAi_->set(dotOff("Not set up"), acc());
    QString broker;
    for (auto* b : Brokers::all())
        if (b->configured()) {
            broker = b->name() + (b->sessionActive() ? " linked" : " · sign in");
            break;
        }
    const bool holdings = !Portfolio::instance().holdings().isEmpty();
    if (!broker.isEmpty())
        cBroker_->set(dotOn(broker), broker.endsWith("linked") ? up() : acc());
    else if (holdings)
        cBroker_->set(dotOn("File import"), up());
    else
        cBroker_->set(dotOff("Not set up"), acc());
    const int feeds = News::activeFeeds().size();
    cNews_->set(feeds ? dotOn(QString("%1 feeds on").arg(feeds)) : dotOff("Not set up"), feeds ? up() : acc());
    cKeys_->set(SecretStore::backendName());
    const int done = int(aiDone) + int(holdings || !broker.isEmpty()) + int(feeds > 0);
    setup_->setText(QString("Setup <span style='color:%1;font-weight:600'>%2 of 3</span>").arg(acc().name()).arg(done));
}

// ── AI providers ─────────────────────────────────────────────────────────────

Panel* SettingsTab::buildProviders() {
    auto* p = new Panel("AI engine · providers");
    p->setMeta("6 Cloud · 3 local");
    auto* gw = new QWidget;
    provGrid_ = new QGridLayout(gw);
    provGrid_->setContentsMargins(0, 0, 0, 0);
    provGrid_->setHorizontalSpacing(16);
    provGrid_->setVerticalSpacing(10);
    provGrid_->setColumnStretch(0, 3);
    provGrid_->setColumnStretch(2, 3);
    p->body()->addWidget(gw);
    auto* l = new QLabel("Default model");
    l->setObjectName("cardLabel");
    defaultModel_ = new QComboBox;
    defaultModel_->setMinimumWidth(260);
    auto* reload = button("Reload");
    auto* row = new QHBoxLayout;
    row->addWidget(l);
    row->addWidget(defaultModel_, 1);
    row->addWidget(reload);
    p->body()->addLayout(row);
    p->body()->addWidget(label("Models marked “tools ✓” can read your portfolio, quotes and news. Small local models "
                               "without it can still chat. A tested default: qwen2.5:7b or llama3.1:8b in Ollama.",
                               "note", true));
    connect(reload, &QPushButton::clicked, this, &SettingsTab::activated);
    connect(defaultModel_, &QComboBox::activated, this, [this](int i) {
        const QStringList pm = defaultModel_->itemData(i).toStringList();
        if (pm.size() != 2)
            return;
        AppSettings::instance().setValue(keys::kDefaultProvider, pm[0]);
        AppSettings::instance().setValue(keys::kDefaultModel, pm[1]);
        refreshCards();
        emit configChanged();
    });
    refreshProviders();
    return p;
}

void SettingsTab::refreshProviders() {
    clearGrid(provGrid_);
    int r = 0;
    for (const char* h : {"Provider", "Runs", "Status", ""}) {
        auto* x = label(h, "cardLabel");
        provGrid_->addWidget(x, 0, r++);
    }
    r = 1;
    for (const auto& p : Llm::providers()) {
        provGrid_->addWidget(label(p.name, nullptr), r, 0);
        provGrid_->addWidget(label(p.local ? "Local" : "Cloud", "mid"), r, 1);
        QString status;
        QColor color = dim();
        QPushButton* btn;
        if (p.local) {
            const bool customUnset = p.id == "custom" && !AppSettings::instance().value("ai/base_url/custom").isValid();
            status = customUnset ? dotOff("Not set up") : localStatus_.value(p.id, dotOff("Not checked"));
            if (status.startsWith("●"))
                color = up();
            btn = button(customUnset ? "Set up" : "Check");
            connect(btn, &QPushButton::clicked, this, [this, id = p.id, customUnset] {
                if (customUnset)
                    editProvider(id);
                else
                    detectLocal(id);
            });
            auto* addr = button("Address");
            connect(addr, &QPushButton::clicked, this, [this, id = p.id] { editProvider(id); });
            if (!customUnset)
                provGrid_->addWidget(hbox({btn, addr}, 8, false), r, 3);
            else
                provGrid_->addWidget(btn, r, 3);
        } else {
            const bool has = !Llm::apiKey(p.id).isEmpty();
            status = has ? dotOn("Key saved") : dotOff("No key");
            if (has)
                color = up();
            btn = button(has ? "Edit" : "Add");
            connect(btn, &QPushButton::clicked, this, [this, id = p.id] { editProvider(id); });
            provGrid_->addWidget(btn, r, 3);
        }
        if (Llm::defaultProvider() == p.id)
            status += "  · Default";
        provGrid_->addWidget(statusLabel(status, color), r, 2);
        ++r;
    }
}

void SettingsTab::detectLocal(const QString& id) {
    localStatus_[id] = dotOff("Checking…");
    refreshProviders();
    Llm::instance().listModels(id, this, [this, id](bool ok, const QVector<ModelInfo>& models, const QString& err) {
        AppSettings::instance().setValue("ai/local_ok/" + id, ok && !models.isEmpty());
        if (ok)
            localStatus_[id] = models.isEmpty() ? dotOn("Found · no models") : dotOn(QString("Found · %1 models").arg(models.size()));
        else
            localStatus_[id] = dotOff(err.contains("refused") || err.contains("Timed") ? "Not running" : err.left(40));
        refreshProviders();
        refreshModels();
    });
}

void SettingsTab::refreshModels() {
    // Collect models from every usable provider, then rebuild the combo once.
    auto list = QSharedPointer<QVector<QPair<QString, ModelInfo>>>::create();
    QStringList ids;
    for (const auto& p : Llm::providers())
        if (Llm::isConfigured(p.id))
            ids << p.id;
    const QString curP = Llm::defaultProvider(), curM = Llm::defaultModel();
    auto finish = [this, list, curP, curM] {
        defaultModel_->clear();
        int sel = -1;
        for (const auto& [pid, m] : *list) {
            const QString text = QString("%1 · %2%3").arg(Llm::provider(pid).name, m.id, m.tools ? " · tools ✓" : "");
            defaultModel_->addItem(text, QStringList{pid, m.id});
            if (pid == curP && m.id == curM)
                sel = defaultModel_->count() - 1;
        }
        if (defaultModel_->count() == 0) {
            defaultModel_->addItem("No models yet: start Ollama or LM Studio, or add a cloud key");
            defaultModel_->setEnabled(false);
        } else {
            defaultModel_->setEnabled(true);
            if (sel < 0 && !curM.isEmpty()) {
                defaultModel_->insertItem(0, QString("%1 · %2 (not reachable now)").arg(Llm::provider(curP).name, curM),
                                          QStringList{curP, curM});
                sel = 0;
            }
            if (sel < 0) {
                // Nothing chosen yet: pick the first model that supports tools.
                for (int i = 0; i < defaultModel_->count(); ++i)
                    if (defaultModel_->itemText(i).contains("tools ✓")) {
                        sel = i;
                        break;
                    }
                if (sel < 0)
                    sel = 0;
                const QStringList pm = defaultModel_->itemData(sel).toStringList();
                AppSettings::instance().setValue(keys::kDefaultProvider, pm[0]);
                AppSettings::instance().setValue(keys::kDefaultModel, pm[1]);
                emit configChanged();
            }
            defaultModel_->setCurrentIndex(sel);
        }
        refreshCards();
        refreshProviders();
    };
    if (ids.isEmpty()) {
        finish();
        return;
    }
    auto left = QSharedPointer<int>::create(ids.size());
    for (const auto& id : ids) {
        Llm::instance().listModels(id, this, [list, left, id, finish](bool ok, const QVector<ModelInfo>& models, const QString&) {
            if (ok)
                for (const auto& m : models)
                    list->push_back({id, m});
            if (--*left == 0)
                finish();
        });
    }
}

void SettingsTab::editProvider(const QString& id) {
    const auto p = Llm::provider(id);
    showEditorAfter(provGrid_->parentWidget()->parentWidget()->parentWidget());
    if (p.local) {
        const QString cur = AppSettings::instance().str("ai/base_url/" + id, p.baseUrl);
        editor_->open(
            "Local server · " + p.name, "Address",
            {{"url", "Address", p.baseUrl, cur, false}},
            "Any server that speaks the OpenAI chat API on this computer or your network, e.g. llama.cpp, vLLM, Jan.",
            p.keyUrl,
            [id](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
                const QString old = AppSettings::instance().str("ai/base_url/" + id);
                AppSettings::instance().setValue("ai/base_url/" + id, v.value("url"));
                Llm::instance().listModels(id, nullptr, [id, old, done](bool ok, const QVector<ModelInfo>& m, const QString& err) {
                    if (old.isEmpty())
                        AppSettings::instance().remove("ai/base_url/" + id);
                    else
                        AppSettings::instance().setValue("ai/base_url/" + id, old);
                    done(ok, ok ? QString("Works: %1 models available").arg(m.size()) : err);
                });
            },
            [this, id](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
                AppSettings::instance().setValue("ai/base_url/" + id, v.value("url"));
                detectLocal(id);
                done(true, "Saved");
            },
            "Save", id == "custom" ? std::function<void()>([id] {
                AppSettings::instance().remove("ai/base_url/" + id);
                AppSettings::instance().remove("ai/local_ok/" + id);
            }) : std::function<void()>());
        return;
    }
    const bool has = !Llm::apiKey(id).isEmpty();
    editor_->open(
        "Add provider · " + p.name, has ? "Edit key" : "Step 2 / 3",
        {{"key", "API key", has ? "Saved. Paste a new key to replace it" : "Paste key", QString(), true}},
        "The key is kept in " + SecretStore::backendName() + " and sent only to " + p.name + ".", p.keyUrl,
        [id](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            const QString key = v.value("key");
            Llm::instance().listModels(id, nullptr, [done](bool ok, const QVector<ModelInfo>& m, const QString& err) {
                done(ok, ok ? QString("Works · key can reach %1 models").arg(m.size()) : err);
            }, key);
        },
        [this, id, has](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            const QString key = v.value("key");
            if (key.isEmpty()) {
                done(has, has ? "Kept the saved key" : "Paste a key first");
                return;
            }
            Llm::instance().listModels(id, this, [this, id, key, done](bool ok, const QVector<ModelInfo>&, const QString& err) {
                if (!ok) {
                    done(false, "Not saved: " + err);
                    return;
                }
                Llm::setApiKey(id, key);
                refreshModels();
                done(true, "Saved");
            }, key);
        },
        "Save & continue", has ? std::function<void()>([this, id] {
            Llm::setApiKey(id, QString());
            if (Llm::defaultProvider() == id) {
                AppSettings::instance().remove(keys::kDefaultProvider);
                AppSettings::instance().remove(keys::kDefaultModel);
            }
            refreshModels();
        }) : std::function<void()>());
}

// ── Brokers ──────────────────────────────────────────────────────────────────

Panel* SettingsTab::buildBrokers() {
    auto* p = new Panel("Brokers · accounts");
    p->setMeta("Reads holdings only");
    auto* gw = new QWidget;
    brokerGrid_ = new QGridLayout(gw);
    brokerGrid_->setContentsMargins(0, 0, 0, 0);
    brokerGrid_->setHorizontalSpacing(16);
    brokerGrid_->setVerticalSpacing(10);
    brokerGrid_->setColumnStretch(0, 2);
    brokerGrid_->setColumnStretch(2, 3);
    p->body()->addWidget(gw);
    p->body()->addWidget(label("Indian broker sign-ins end each day. One click signs you back in.", "note", true));
    auto* add = button("+ Add broker");
    auto* file = button("Import holdings file");
    p->body()->addWidget(hbox({add, file}));
    p->body()->addWidget(label(Brokers::readOnlyNotice(), "note", true));
    connect(add, &QPushButton::clicked, this, [this, add] {
        QMenu m;
        for (auto* b : Brokers::all())
            m.addAction(b->name(), this, [this, id = b->id()] { editBroker(id); });
        m.exec(add->mapToGlobal(QPoint(0, add->height())));
    });
    connect(file, &QPushButton::clicked, this, [this] {
        emit importFileRequested();
    });
    refreshBrokers();
    return p;
}

void SettingsTab::refreshBrokers() {
    clearGrid(brokerGrid_);
    int c = 0;
    for (const char* h : {"Broker", "Client", "Status", ""})
        brokerGrid_->addWidget(label(h, "cardLabel"), 0, c++);
    int r = 1;
    for (auto* b : Brokers::all()) {
        if (!b->configured())
            continue;
        brokerGrid_->addWidget(label(b->name()), r, 0);
        brokerGrid_->addWidget(label(b->clientLabel(), "mid"), r, 1);
        QString status;
        QColor color;
        const QDateTime last = QDateTime::fromString(b->lastSync(), Qt::ISODate);
        if (b->sessionActive()) {
            status = dotOn(last.isValid() ? "Synced " + ago(last) : "Signed in");
            color = up();
        } else {
            status = dotOff("Session ended · sign in again");
            color = down();
        }
        brokerGrid_->addWidget(statusLabel(status, color), r, 2);
        auto* act = b->sessionActive() ? button("Sync") : button("Sign in", true);
        auto* edit = button("Edit");
        connect(edit, &QPushButton::clicked, this, [this, id = b->id()] { editBroker(id); });
        connect(act, &QPushButton::clicked, this, [this, b, act] {
            act->setEnabled(false);
            auto fetch = [this, b] {
                b->fetchHoldings([this, b](const QVector<Holding>& list, const QString& err) {
                    if (err.isEmpty())
                        Portfolio::instance().replaceSource(b->id(), list);
                    else
                        QMessageBox::warning(this, b->name(), err);
                    Portfolio::instance().refreshPrices();
                    refreshBrokers();
                    refreshCards();
                });
            };
            if (b->sessionActive())
                fetch();
            else
                b->signIn([this, b, fetch](bool ok, const QString& msg) {
                    if (ok)
                        fetch();
                    else {
                        QMessageBox::warning(this, b->name(), msg);
                        refreshBrokers();
                    }
                });
        });
        brokerGrid_->addWidget(hbox({act, edit}, 8, false), r, 3);
        ++r;
    }
    if (r == 1)
        brokerGrid_->addWidget(label("No broker connected yet.", "note"), 1, 0, 1, 4);
}

void SettingsTab::editBroker(const QString& id) {
    auto* b = Brokers::byId(id);
    if (!b)
        return;
    QWidget* panel = brokerGrid_->parentWidget()->parentWidget()->parentWidget();
    showEditorAfter(panel);
    QVector<EditorField> fields;
    for (const auto& f : b->fields()) {
        const QString cur = b->field(f.key);
        fields.push_back({f.key, f.label, f.secret && !cur.isEmpty() ? "Saved. Type to replace" : f.placeholder,
                          f.secret ? QString() : cur, f.secret});
    }
    editor_->open(
        "Add broker · " + b->name(), b->usesBrowser() ? "Signs in on the broker's page" : "Reads holdings only", fields,
        b->help() + (b->usesBrowser() ? "\nSign-in opens " + b->name() + "'s own page in your browser." : QString()),
        b->helpUrl(), {},
        [this, b](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            for (auto it = v.begin(); it != v.end(); ++it)
                if (!it.value().isEmpty())
                    b->setField(it.key(), it.value());
            if (!b->configured()) {
                done(false, "Fill in every detail");
                return;
            }
            b->signIn([this, b, done](bool ok, const QString& msg) {
                if (!ok) {
                    done(false, msg);
                    refreshBrokers();
                    return;
                }
                b->fetchHoldings([this, b, done, msg](const QVector<Holding>& list, const QString& err) {
                    if (err.isEmpty()) {
                        Portfolio::instance().replaceSource(b->id(), list);
                        Portfolio::instance().refreshPrices();
                        done(true, QString("%1 · imported %2 holdings").arg(msg).arg(list.size()));
                    } else
                        done(false, msg + ", but holdings failed: " + err);
                    refreshBrokers();
                });
            });
        },
        b->usesBrowser() ? "Save & sign in" : "Save & import",
        b->configured() ? std::function<void()>([this, b] {
            b->forget();
            refreshBrokers();
        }) : std::function<void()>());
}

// ── Market data ──────────────────────────────────────────────────────────────

Panel* SettingsTab::buildMarketData() {
    auto* p = new Panel("Market data");
    auto* gw = new QWidget;
    dataGrid_ = new QGridLayout(gw);
    dataGrid_->setContentsMargins(0, 0, 0, 0);
    dataGrid_->setHorizontalSpacing(16);
    dataGrid_->setVerticalSpacing(10);
    dataGrid_->setColumnStretch(0, 2);
    dataGrid_->setColumnStretch(2, 2);
    p->body()->addWidget(gw);
    p->body()->addWidget(label("The free feed covers NSE, BSE, US and global markets with a delay of about 15 minutes. "
                               "Keys are optional and are checked with TEST.",
                               "note", true));
    refreshMarketData();
    return p;
}

void SettingsTab::refreshMarketData() {
    clearGrid(dataGrid_);
    int r = 0;
    dataGrid_->addWidget(label("Free feed"), r, 0);
    dataGrid_->addWidget(label("NSE · BSE · US", "mid"), r, 1);
    dataGrid_->addWidget(statusLabel(dataStatus_.value("free", dotOn("On · delayed")),
                                     dataStatus_.value("free").contains("✗") ? down() : up()),
                         r, 2);
    auto* t = button("Test");
    connect(t, &QPushButton::clicked, this, [this] {
        dataStatus_["free"] = "Testing…";
        refreshMarketData();
        MarketData::instance().testFree(this, [this](bool ok, QString msg) {
            dataStatus_["free"] = (ok ? "● " : "✗ ") + msg.left(42);
            refreshMarketData();
        });
    });
    dataGrid_->addWidget(t, r, 3);
    for (const auto& s : MarketData::optionalSources()) {
        ++r;
        const bool has = SecretStore::has("data/" + s.id);
        dataGrid_->addWidget(label(s.name), r, 0);
        dataGrid_->addWidget(label("API key", "mid"), r, 1);
        dataGrid_->addWidget(statusLabel(has ? dotOn("Key saved") : dotOff("Off"), has ? up() : dim()), r, 2);
        auto* b = button(has ? "Edit" : "Add");
        connect(b, &QPushButton::clicked, this, [this, id = s.id] { editDataSource(id); });
        dataGrid_->addWidget(b, r, 3);
    }
}

void SettingsTab::editDataSource(const QString& id) {
    DataSource src;
    for (const auto& s : MarketData::optionalSources())
        if (s.id == id)
            src = s;
    showEditorAfter(dataGrid_->parentWidget()->parentWidget()->parentWidget());
    const bool has = SecretStore::has("data/" + id);
    editor_->open(
        "Market data · " + src.name, "Optional key",
        {{"key", "API key", has ? "Saved. Paste a new key to replace it" : "Paste key", QString(), true}}, src.keyHint,
        src.docsUrl,
        [this, id](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            const QString key = v.value("key").isEmpty() ? SecretStore::get("data/" + id) : v.value("key");
            MarketData::instance().testSource(id, key, this, done);
        },
        [id](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            if (!v.value("key").isEmpty())
                SecretStore::set("data/" + id, v.value("key"));
            done(true, "Saved");
        },
        "Save", has ? std::function<void()>([id] { SecretStore::remove("data/" + id); }) : std::function<void()>());
}

// ── What the AI can see ──────────────────────────────────────────────────────

Panel* SettingsTab::buildAiSees() {
    auto* p = new Panel("What the AI can see");
    p->setMeta("Only what you tick", up());
    struct Item {
        const char* key;
        const char* text;
        bool def;
    };
    for (const Item& it : {Item{keys::kSeeHoldings, "Holdings", true}, Item{keys::kSeeWatchlist, "Watchlist", true},
                           Item{keys::kSeeTransactions, "Order and transaction history", false}}) {
        auto* c = new QCheckBox(it.text);
        c->setChecked(AppSettings::instance().flag(it.key, it.def));
        connect(c, &QCheckBox::toggled, this, [this, k = QString(it.key)](bool on) {
            AppSettings::instance().setValue(k, on);
            emit configChanged();
        });
        p->body()->addWidget(c);
    }
    aiNote_ = label("With a cloud AI as default, ticked data is sent to that company when the AI uses it. With a local "
                    "model it stays on this computer.",
                    "note", true);
    p->body()->addWidget(aiNote_);
    return p;
}

// ── News feeds ───────────────────────────────────────────────────────────────

Panel* SettingsTab::buildNews() {
    auto* p = new Panel("News feeds");
    const QStringList on = AppSettings::instance().value(keys::kNewsPresets, QStringList{"india"}).toStringList();
    for (const auto& preset : News::presets()) {
        auto* c = new QCheckBox(preset.name + "\n" + preset.description);
        c->setChecked(on.contains(preset.id));
        c->setProperty("preset", preset.id);
        connect(c, &QCheckBox::toggled, this, [this] {
            QStringList ids;
            for (auto* x : presetChecks_)
                if (x->isChecked())
                    ids << x->property("preset").toString();
            AppSettings::instance().setValue(keys::kNewsPresets, ids);
            refreshCards();
            emit configChanged();
        });
        presetChecks_ << c;
        p->body()->addWidget(c);
    }
    auto* gw = new QWidget;
    customFeeds_ = new QGridLayout(gw);
    customFeeds_->setContentsMargins(0, 0, 0, 0);
    customFeeds_->setColumnStretch(0, 1);
    p->body()->addWidget(gw);
    auto* l = label("Add RSS feed", "cardLabel");
    feedUrl_ = new QLineEdit;
    feedUrl_->setPlaceholderText("https://");
    auto* test = button("Test");
    auto* add = button("Add");
    feedResult_ = label("", nullptr, true);
    p->body()->addWidget(l);
    auto* row = new QHBoxLayout;
    row->addWidget(feedUrl_, 1);
    row->addWidget(test);
    row->addWidget(add);
    p->body()->addLayout(row);
    p->body()->addWidget(feedResult_);
    connect(test, &QPushButton::clicked, this, [this] {
        feedResult_->setText("Testing…");
        News::instance().testFeed(feedUrl_->text(), this, [this](bool ok, QString msg) {
            feedResult_->setStyleSheet(QString("color: %1;").arg((ok ? up() : down()).name()));
            feedResult_->setText((ok ? "✓ Works: " : "✗ Failed: ") + msg);
        });
    });
    connect(add, &QPushButton::clicked, this, [this] {
        const QString url = feedUrl_->text().trimmed();
        News::instance().testFeed(url, this, [this, url](bool ok, QString msg) {
            if (!ok) {
                feedResult_->setStyleSheet(QString("color: %1;").arg(down().name()));
                feedResult_->setText("✗ Not added: " + msg);
                return;
            }
            auto arr = AppSettings::instance().jsonArray(keys::kNewsCustom);
            arr << QJsonObject{{"url", url}, {"enabled", true}};
            AppSettings::instance().setJsonArray(keys::kNewsCustom, arr);
            feedUrl_->clear();
            feedResult_->setStyleSheet(QString("color: %1;").arg(up().name()));
            feedResult_->setText("✓ Added · " + msg);
            refreshNews();
            refreshCards();
        });
    });
    refreshNews();
    return p;
}

void SettingsTab::refreshNews() {
    clearGrid(customFeeds_);
    const auto arr = AppSettings::instance().jsonArray(keys::kNewsCustom);
    for (int i = 0; i < arr.size(); ++i) {
        const QString url = arr[i].toObject().value("url").toString();
        auto* l = label(QUrl(url).host() + QUrl(url).path(), "mid");
        l->setToolTip(url);
        customFeeds_->addWidget(l, i, 0);
        auto* rm = button("Remove");
        connect(rm, &QPushButton::clicked, this, [this, i] {
            auto a = AppSettings::instance().jsonArray(keys::kNewsCustom);
            a.removeAt(i);
            AppSettings::instance().setJsonArray(keys::kNewsCustom, a);
            refreshNews();
            refreshCards();
        });
        customFeeds_->addWidget(rm, i, 1);
    }
}

// ── MCP ──────────────────────────────────────────────────────────────────────

Panel* SettingsTab::buildMcp() {
    auto* p = new Panel("AI tools · MCP servers");
    auto* sw = new QWidget;
    mcpServers_ = new QGridLayout(sw);
    mcpServers_->setContentsMargins(0, 0, 0, 0);
    mcpServers_->setHorizontalSpacing(16);
    mcpServers_->setColumnStretch(0, 2);
    mcpServers_->setColumnStretch(1, 3);
    p->body()->addWidget(sw);
    auto* tw = new QWidget;
    mcpTools_ = new QGridLayout(tw);
    mcpTools_->setContentsMargins(0, 0, 0, 0);
    mcpTools_->setHorizontalSpacing(16);
    mcpTools_->setVerticalSpacing(8);
    mcpTools_->setColumnStretch(0, 3);
    p->body()->addWidget(tw);
    auto* web = button("+ Web address");
    auto* local = button("+ Local program");
    p->body()->addWidget(hbox({web, local}));
    p->body()->addWidget(label("Only tools that read are offered to the AI. Any tool that could place an order, move "
                               "money or change data is blocked and cannot be switched on.",
                               "note", true));
    connect(web, &QPushButton::clicked, this, [this] { editMcp("http"); });
    connect(local, &QPushButton::clicked, this, [this] { editMcp("stdio"); });
    refreshMcp();
    return p;
}

void SettingsTab::refreshMcp() {
    clearGrid(mcpServers_);
    clearGrid(mcpTools_);
    const auto servers = McpManager::instance().servers();
    int r = 0;
    for (const auto& s : servers) {
        mcpServers_->addWidget(label(s.name), r, 0);
        const QString st = McpManager::connectionState(s.id);
        mcpServers_->addWidget(statusLabel(st.left(48), st.startsWith("CONNECTED") ? up() : st.startsWith("ERROR") ? down() : dim()), r, 1);
        auto* e = button("Edit");
        connect(e, &QPushButton::clicked, this, [this, s] { editMcp(s.type, s.id); });
        mcpServers_->addWidget(e, r, 2);
        ++r;
    }
    if (servers.isEmpty()) {
        mcpServers_->addWidget(label("No MCP servers added. Built-in tools (holdings, quotes, news) are always "
                                     "available to the AI.",
                                     "note", true),
                               0, 0, 1, 3);
        return;
    }
    const auto& tools = McpManager::instance().tools();
    int c = 0;
    for (const char* h : {"Tool", "Server", "Permission", ""})
        mcpTools_->addWidget(label(h, "cardLabel"), 0, c++);
    r = 1;
    for (const auto& t : tools) {
        auto* n = label(t.plainName());
        n->setToolTip(t.name + "\n" + t.description.left(300));
        mcpTools_->addWidget(n, r, 0);
        mcpTools_->addWidget(label(t.serverName, "mid"), r, 1);
        if (t.permission == ToolPermission::Blocked) {
            mcpTools_->addWidget(statusLabel(t.blockReason, down()), r, 2);
        } else {
            const bool on = t.permission == ToolPermission::Allowed;
            mcpTools_->addWidget(statusLabel(on ? "AI may use" : "Off", on ? up() : dim()), r, 2);
            auto* cb = new QCheckBox;
            cb->setChecked(on);
            cb->setAccessibleName("Allow " + t.plainName());
            connect(cb, &QCheckBox::toggled, this, [sid = t.serverId, name = t.name](bool v) {
                McpManager::instance().setToolEnabled(sid, name, v);
            });
            mcpTools_->addWidget(cb, r, 3);
        }
        ++r;
    }
}

void SettingsTab::editMcp(const QString& type, const QString& id) {
    McpServerConfig cfg;
    for (const auto& s : McpManager::instance().servers())
        if (s.id == id)
            cfg = s;
    cfg.type = type;
    showEditorAfter(mcpServers_->parentWidget()->parentWidget()->parentWidget());
    QVector<EditorField> fields{{"name", "Name", "e.g. Kite", cfg.name, false}};
    if (type == "http") {
        fields.push_back({"url", "Web address", "https://…/mcp", cfg.url, false});
        fields.push_back({"token", "Access token (optional)",
                          SecretStore::has("mcp/" + id + "/token") ? "Saved. Type to replace" : "Bearer token, if the server needs one",
                          QString(), true});
    } else {
        fields.push_back({"command", "Program", "e.g. npx or uvx or /path/to/server", cfg.command, false});
        fields.push_back({"args", "Arguments", "e.g. -y @modelcontextprotocol/server-filesystem ~/Documents", cfg.args, false});
    }
    auto build = [type, cfg](const ConnectEditor::Values& v) {
        McpServerConfig c = cfg;
        c.type = type;
        c.name = v.value("name").isEmpty() ? (type == "http" ? QUrl(v.value("url")).host() : v.value("command")) : v.value("name");
        c.url = v.value("url");
        c.command = v.value("command");
        c.args = v.value("args");
        return c;
    };
    editor_->open(
        type == "http" ? "Add MCP server · web address" : "Add MCP server · local program", "Read-only tools", fields,
        type == "http" ? "Streamable HTTP MCP servers. Servers that need a browser sign-in (OAuth) are not supported yet; "
                         "use one that accepts an access token."
                       : "Tickora starts the program and talks to it over standard input/output.",
        "https://modelcontextprotocol.io/examples",
        [this, build](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            auto c = build(v);
            if (c.id.isEmpty())
                c.id = "test" + QString::number(QRandomGenerator::global()->bounded(100000));
            if (c.type == "http" && !v.value("token").isEmpty())
                SecretStore::set("mcp/" + c.id + "/token", v.value("token"));
            McpManager::instance().test(c, this, [done, c, v](bool ok, QString msg) {
                if (c.id.startsWith("test"))
                    SecretStore::remove("mcp/" + c.id + "/token");
                done(ok, msg);
            });
        },
        [build](const ConnectEditor::Values& v, std::function<void(bool, QString)> done) {
            auto c = build(v);
            if (c.type == "http" && !QUrl(c.url).isValid()) {
                done(false, "Enter the server's web address");
                return;
            }
            if (c.type == "stdio" && c.command.isEmpty()) {
                done(false, "Enter the program to run");
                return;
            }
            McpManager::instance().saveServer(c);
            // saveServer assigns an id for new servers; find it to store the token.
            for (const auto& s : McpManager::instance().servers())
                if (s.name == c.name && s.url == c.url && s.command == c.command && !v.value("token").isEmpty())
                    SecretStore::set("mcp/" + s.id + "/token", v.value("token"));
            McpManager::instance().refresh();
            done(true, "Saved · connecting");
        },
        "Save", id.isEmpty() ? std::function<void()>() : std::function<void()>([id] { McpManager::instance().removeServer(id); }));
}

// ── Privacy, appearance, about ───────────────────────────────────────────────

Panel* SettingsTab::buildPrivacy() {
    auto* p = new Panel("Privacy and appearance");
    auto& s = AppSettings::instance();
    auto addCombo = [&](const QString& title, const QStringList& labels, const QStringList& values, const char* key,
                        const QString& def, bool restart) {
        auto* l = label(title, "cardLabel");
        auto* c = new QComboBox;
        c->addItems(labels);
        c->setCurrentIndex(std::max<int>(0, values.indexOf(s.str(key, def))));
        connect(c, &QComboBox::activated, this, [this, c, values, key = QString(key), restart](int i) {
            AppSettings::instance().setValue(key, values[i]);
            if (restart)
                QMessageBox::information(this, "Tickora", "This takes full effect the next time Tickora starts.");
            emit configChanged();
        });
        auto* row = new QHBoxLayout;
        row->addWidget(l);
        row->addStretch();
        row->addWidget(c);
        p->body()->addLayout(row);
    };
    addCombo("Look", {"Dark", "Light"}, {"dark", "light"}, keys::kTheme, "dark", true);
    addCombo("Text size", {"Small", "Medium", "Large"}, {"small", "medium", "large"}, keys::kTextSize, "medium", true);
    addCombo("Numbers", {"Lakh / crore (12,34,567)", "Million (1,234,567)"}, {"indian", "western"}, keys::kNumberFormat,
             "indian", false);

    auto* pin = button(SecretStore::has("app/pin") ? "Remove app PIN" : "Set app PIN");
    connect(pin, &QPushButton::clicked, this, [this, pin] {
        if (SecretStore::has("app/pin")) {
            SecretStore::remove("app/pin");
            pin->setText("Set app PIN");
            return;
        }
        bool ok = false;
        const QString a = QInputDialog::getText(this, "App PIN", "Choose a PIN (4–8 digits):", QLineEdit::Password, {}, &ok);
        if (!ok || a.size() < 4 || a.size() > 8 || !a.toULongLong(&ok) || !ok) {
            if (!a.isEmpty())
                QMessageBox::warning(this, "App PIN", "Use 4 to 8 digits.");
            return;
        }
        const QString salt = QString::number(QRandomGenerator::global()->generate64(), 16);
        SecretStore::set("app/pin", salt + ":" + QCryptographicHash::hash((salt + a).toUtf8(), QCryptographicHash::Sha256).toHex());
        pin->setText("Remove app PIN");
    });
    auto* wipe = button("Delete all data");
    connect(wipe, &QPushButton::clicked, this, [this] {
        if (QMessageBox::warning(this, "Delete all data",
                                 "Delete every key, broker sign-in, holding, watchlist and setting stored by Tickora on "
                                 "this computer? Tickora will close.",
                                 QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        SecretStore::removeAll();
        Portfolio::instance().clear();
        AppSettings::instance().wipeAll();
        qApp->quit();
    });
    p->body()->addWidget(hbox({pin, wipe}));
    p->body()->addWidget(label("Keys are stored in " + SecretStore::backendName() +
                                   ". Tickora has no account, no telemetry and no servers of its own.",
                               "note", true));
    return p;
}

Panel* SettingsTab::buildAbout() {
    auto* p = new Panel("About");
    p->setMeta("v" TICKORA_VERSION);
    auto* l = label(QString("Tickora is free software under the GNU Affero General Public License v3. It is built from "
                            "FinceptTerminal by Fincept Corporation (AGPL-3.0) and is not affiliated with Fincept.<br><br>"
                            "Source code: <a href='%1' style='color:%2'>%1</a>")
                        .arg(TICKORA_SOURCE_URL, acc().name()),
                    nullptr, true);
    l->setTextFormat(Qt::RichText);
    l->setOpenExternalLinks(true);
    p->body()->addWidget(l);
    p->body()->addWidget(label("Analysis only: Tickora never places orders. Not investment advice.", "note", true));

    // Updates: one request to this repository's GitHub releases, nothing about you is sent.
    auto* updStatus = label(QString("Version %1. Not checked yet.").arg(TICKORA_VERSION), "mid", true);
    auto* checkBtn = button("Check for updates");
    auto* installBtn = button("Install update", true);
    installBtn->hide();
    p->body()->addWidget(updStatus);
    p->body()->addWidget(hbox({checkBtn, installBtn}));
    auto* autoBox = new QCheckBox("Check for updates when Tickora starts");
    autoBox->setChecked(Updater::autoCheck());
    connect(autoBox, &QCheckBox::toggled, this, [](bool on) { Updater::setAutoCheck(on); });
    auto* testBox = new QCheckBox("Include test builds");
    testBox->setChecked(Updater::includeTestBuilds());
    p->body()->addWidget(autoBox);
    p->body()->addWidget(testBox);
    p->body()->addWidget(label(QString("Checks github.com/%1 for new versions. Sends nothing about you or your "
                                       "portfolio. Your settings, keys and holdings stay as they are.")
                                   .arg(Updater::repo()),
                               "note", true));
    auto showAvailable = [updStatus, installBtn](const Release& r) {
        installBtn->setVisible(r.valid);
        if (r.valid) {
            updStatus->setStyleSheet(QString("color: %1;").arg(acc().name()));
            updStatus->setText(QString("Update available: version %1%2. You have %3.")
                                   .arg(r.version, r.prerelease ? " (test build)" : "", TICKORA_VERSION));
            installBtn->setText(QString("Install %1").arg(r.version));
        }
    };
    connect(&Updater::instance(), &Updater::availableChanged, this, showAvailable);
    showAvailable(Updater::instance().available());
    auto doCheck = [updStatus, checkBtn, installBtn, showAvailable] {
        checkBtn->setEnabled(false);
        updStatus->setStyleSheet(QString("color: %1;").arg(dim().name()));
        updStatus->setText("Checking for updates…");
        Updater::instance().check([updStatus, checkBtn, installBtn, showAvailable](bool ok, const Release& r, const QString& msg) {
            checkBtn->setEnabled(true);
            if (r.valid)
                return showAvailable(r);
            installBtn->hide();
            updStatus->setStyleSheet(QString("color: %1;").arg((ok ? up() : down()).name()));
            updStatus->setText((ok ? "✓ " : "✗ Failed: ") + msg);
        });
    };
    connect(checkBtn, &QPushButton::clicked, this, doCheck);
    connect(testBox, &QCheckBox::toggled, this, [doCheck](bool on) {
        Updater::setIncludeTestBuilds(on);
        doCheck();
    });
    connect(installBtn, &QPushButton::clicked, this, [this, updStatus, checkBtn, installBtn] {
        const Release r = Updater::instance().available();
        if (!r.valid)
            return;
        if (QMessageBox::question(this, "Install update",
                                  QString("Download and install Tickora %1, then restart? Your settings, keys and "
                                          "holdings stay as they are.")
                                      .arg(r.version)) != QMessageBox::Yes)
            return;
        checkBtn->setEnabled(false);
        installBtn->setEnabled(false);
        updStatus->setStyleSheet(QString("color: %1;").arg(dim().name()));
        Updater::instance().install(
            r,
            [updStatus](const QString& stage) {
                updStatus->setText(stage);
                QCoreApplication::processEvents();
            },
            [updStatus, checkBtn, installBtn](bool ok, const QString& msg) {
                checkBtn->setEnabled(true);
                installBtn->setEnabled(true);
                updStatus->setStyleSheet(QString("color: %1;").arg((ok ? up() : down()).name()));
                updStatus->setText((ok ? "✓ " : "✗ ") + msg);
            });
    });
    return p;
}

void SettingsTab::resizeEvent(QResizeEvent* e) {
    TabBase::resizeEvent(e);
    relayout();
}

void SettingsTab::relayout() {}

} // namespace tickora::ui
