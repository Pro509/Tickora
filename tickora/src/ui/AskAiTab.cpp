// Tickora — AGPL-3.0
#include "ui/AskAiTab.h"

#include "ai/Llm.h"
#include "core/AppSettings.h"
#include "core/Theme.h"
#include "ui/AnswerFormat.h"
#include "ui/kit/Kit.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFile>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QScrollBar>
#include <QUuid>

namespace tickora::ui {

using namespace tickora::theme;
using namespace tickora::ui::kit;

namespace {
QString threadsPath() { return AppSettings::dataDir() + "/threads.json"; }

QFrame* paneCard(QVBoxLayout** body, const QString& title) {
    auto* f = new KCard(title);
    *body = f->body();
    return f;
}

QLabel* kv(QGridLayout* g, int row, const QString& k) {
    auto* kl = new QLabel(k);
    kl->setObjectName("kpiLabel");
    auto* v = new QLabel(QStringLiteral("—"));
    v->setWordWrap(true);
    v->setTextFormat(Qt::RichText);
    g->addWidget(kl, row, 0, Qt::AlignTop);
    g->addWidget(v, row, 1);
    return v;
}
} // namespace

AskAiTab::AskAiTab(QWidget* parent) : TabBase(parent), assistant_(new Assistant(this)) {
    kit::Toolbar* tb = nullptr;
    auto* outer = pageLayoutFixed(this, "Ask Tickora", QString(), &tb);
    auto* fresh = iconButton("plus", "New thread");
    tb->right()->addWidget(fresh);
    connect(fresh, &QPushButton::clicked, this, &AskAiTab::newThread);

    auto* panes = new QHBoxLayout;
    panes->setContentsMargins(16, 14, 16, 14);
    panes->setSpacing(14);

    // Threads.
    threadsPane_ = new QWidget;
    threadsPane_->setFixedWidth(210);
    auto* tl = new QVBoxLayout(threadsPane_);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(6);
    tl->addWidget(sectionHead("Threads"));
    threadList_ = new QListWidget;
    threadList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    threadList_->setTextElideMode(Qt::ElideRight);
    connect(threadList_, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0 && r != current_)
            openThread(r);
    });
    tl->addWidget(threadList_, 1);
    panes->addWidget(threadsPane_);

    // Conversation.
    auto* conv = new QVBoxLayout;
    conv->setSpacing(10);
    view_ = new QTextBrowser;
    view_->setOpenExternalLinks(true);
    view_->document()->setDocumentMargin(12); // room for hanging quote marks
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    conv->addWidget(view_, 1);
    actions_ = new QWidget;
    auto* al = new QHBoxLayout(actions_);
    al->setContentsMargins(0, 0, 0, 0);
    al->setSpacing(6);
    auto* copy = button("Copy");
    copy->setIcon(icon("copy", color(Text), 14));
    auto* retry = button("Retry");
    retry->setIcon(icon("retry", color(Text), 14));
    al->addWidget(copy);
    al->addWidget(retry);
    al->addWidget(chip("Analysis only · not advice"));
    al->addStretch();
    connect(copy, &QPushButton::clicked, this, [this] {
        for (int i = lines_.size() - 1; i >= 0; --i)
            if (lines_[i].kind == "ai") {
                QApplication::clipboard()->setText(lines_[i].text);
                return;
            }
    });
    connect(retry, &QPushButton::clicked, this, [this] {
        if (lastQuestion_.isEmpty() || assistant_->busy())
            return;
        // Drop the last answer and its question, then ask again.
        auto h = assistant_->history();
        while (!h.isEmpty() && h.last().role != "user")
            h.removeLast();
        if (!h.isEmpty())
            h.removeLast();
        assistant_->setHistory(h);
        while (!lines_.isEmpty() && lines_.last().kind != "you")
            lines_.removeLast();
        if (!lines_.isEmpty())
            lines_.removeLast();
        ask(lastQuestion_);
    });
    actions_->hide();
    conv->addWidget(actions_);

    starters_ = new QWidget;
    auto* sg = new QGridLayout(starters_);
    sg->setContentsMargins(0, 0, 0, 0);
    sg->setSpacing(6);
    int n = 0;
    for (const QString& s : {QString("How concentrated is my portfolio?"), QString("Explain today's NIFTY move"),
                             QString("Stress-test my portfolio for a 10% drop in NIFTY IT"), QString("What news affects my holdings?")}) {
        auto* b = chipButton(s);
        connect(b, &QPushButton::clicked, this, [this, s] { ask(s); });
        sg->addWidget(b, n / 2, n % 2, Qt::AlignLeft);
        ++n;
    }
    sg->setColumnStretch(2, 1);
    conv->addWidget(starters_);

    auto* composer = new QFrame;
    composer->setObjectName("composerFrame");
    auto* cl = new QVBoxLayout(composer);
    cl->setContentsMargins(12, 10, 10, 8);
    cl->setSpacing(6);
    input_ = new QPlainTextEdit;
    input_->setObjectName("composer");
    input_->setPlaceholderText("Ask about a stock, the market or your portfolio");
    input_->setFixedHeight(56);
    input_->installEventFilter(this);
    cl->addWidget(input_);
    auto* cr = new QHBoxLayout;
    cr->setSpacing(8);
    model_ = new QComboBox;
    model_->setAccessibleName("Model");
    model_->setMinimumWidth(160);
    connect(model_, &QComboBox::activated, this, [this](int i) {
        const QString m = model_->itemData(i).toString();
        if (m.isEmpty())
            return;
        AppSettings::instance().setValue(keys::kDefaultModel, m);
        renderInspector();
    });
    tools_ = chip("");
    auto* hint = label("⏎ to send · ⇧⏎ new line", "cardSub");
    send_ = prominent("");
    send_->setIcon(icon("send", color(AccentText), 15));
    send_->setAccessibleName("Send");
    send_->setToolTip("Send");
    cr->addWidget(model_);
    cr->addWidget(tools_);
    cr->addStretch();
    cr->addWidget(hint);
    cr->addWidget(send_);
    cl->addLayout(cr);
    conv->addWidget(composer);
    panes->addLayout(conv, 1);

    // Inspector: model, the data each answer used, the tools it may call.
    inspector_ = new QWidget;
    inspector_->setFixedWidth(250);
    auto* il = new QVBoxLayout(inspector_);
    il->setContentsMargins(0, 0, 0, 0);
    il->setSpacing(10);
    QVBoxLayout* b1 = nullptr;
    il->addWidget(paneCard(&b1, "Model"));
    auto* g1 = new QGridLayout;
    g1->setHorizontalSpacing(10);
    g1->setVerticalSpacing(6);
    iEngine_ = kv(g1, 0, "Engine");
    iModel_ = kv(g1, 1, "Model");
    iContext_ = kv(g1, 2, "Context");
    iLatency_ = kv(g1, 3, "Latency");
    g1->setColumnStretch(1, 1);
    b1->addLayout(g1);
    QVBoxLayout* b2 = nullptr;
    il->addWidget(paneCard(&b2, "Data used"));
    iData_ = label("", nullptr, true);
    iData_->setTextFormat(Qt::RichText);
    b2->addWidget(iData_);
    QVBoxLayout* b3 = nullptr;
    il->addWidget(paneCard(&b3, "Tools"));
    iTools_ = label("", nullptr, true);
    iTools_->setTextFormat(Qt::RichText);
    b3->addWidget(iTools_);
    privacy_ = label("", "cardSub", true);
    il->addWidget(privacy_);
    il->addStretch();
    panes->addWidget(inspector_);
    outer->addLayout(panes, 1);

    connect(send_, &QPushButton::clicked, this, [this] { ask(input_->toPlainText()); });
    connect(assistant_, &Assistant::event, this, [this](const AssistantEvent& e) {
        if (!lines_.isEmpty() && lines_.last().kind == "thinking")
            lines_.removeLast();
        switch (e.kind) {
        case AssistantEvent::Thinking:
            lines_.push_back({"thinking", e.text, {}});
            break;
        case AssistantEvent::ToolUse:
            lines_.push_back({"tool", e.text, e.tool});
            lines_.push_back({"thinking", "Thinking…", {}});
            break;
        case AssistantEvent::Answer:
            lines_.push_back({"ai", e.text, {}});
            break;
        case AssistantEvent::Error:
            lines_.push_back({"error", e.text, {}});
            break;
        }
        render();
    });
    connect(assistant_, &Assistant::finished, this, [this] {
        lastMs_ = clock_.isValid() ? clock_.elapsed() : 0;
        send_->setEnabled(true);
        storeCurrent();
        render();
        renderInspector();
    });
    loadThreads();
    renderThreads();
    render();
    refreshModel();
}

void AskAiTab::resizeEvent(QResizeEvent* e) {
    TabBase::resizeEvent(e);
    inspector_->setVisible(width() >= 1080);
    threadsPane_->setVisible(width() >= 820);
}

bool AskAiTab::eventFilter(QObject* o, QEvent* e) {
    if (o == input_ && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && !(k->modifiers() & Qt::ShiftModifier)) {
            ask(input_->toPlainText());
            return true;
        }
    }
    return TabBase::eventFilter(o, e);
}

void AskAiTab::refreshModel() {
    const auto p = Llm::provider(Llm::defaultProvider());
    model_->clear();
    if (p.id.isEmpty() || Llm::defaultModel().isEmpty()) {
        model_->addItem("No model · open Settings");
    } else {
        model_->addItem(Llm::defaultModel() + (p.local ? " · Local" : " · " + p.name), Llm::defaultModel());
        // Other models on the same engine, for a quick switch.
        Llm::instance().listModels(p.id, this, [this, p](bool ok, const QVector<ModelInfo>& models, const QString&) {
            if (!ok)
                return;
            for (const auto& m : models.mid(0, 30))
                if (m.id != Llm::defaultModel())
                    model_->addItem(m.id + (p.local ? " · Local" : " · " + p.name), m.id);
        });
    }
    tools_->setText(QString("Tools: %1").arg(Tools::specs().size()));
    renderInspector();
}

void AskAiTab::renderInspector() {
    const auto p = Llm::provider(Llm::defaultProvider());
    if (p.id.isEmpty()) {
        iEngine_->setText(dim("Not set up"));
        iModel_->setText(QStringLiteral("—"));
    } else {
        iEngine_->setText(p.name.toHtmlEscaped() + (p.local ? dim(" · this Mac") : dim(" · cloud")));
        iModel_->setText(Llm::defaultModel().toHtmlEscaped());
    }
    int chars = 0;
    for (const auto& m : assistant_->history())
        chars += m.content.size();
    iContext_->setText(chars ? QString("~%1k tokens").arg(chars / 4000.0, 0, 'f', 1) : QStringLiteral("—"));
    iLatency_->setText(lastMs_ > 0 ? QString("%1 s").arg(lastMs_ / 1000.0, 0, 'f', 1) : QStringLiteral("—"));
    QStringList used;
    for (const auto& l : lines_)
        if (l.kind == "tool" && !l.tool.isEmpty())
            used << QString("<span style='color:%1'>●</span> %2").arg(hex(Accent), l.text.toHtmlEscaped());
    used.removeDuplicates();
    iData_->setText(used.isEmpty() ? dim("Nothing yet in this thread") : used.join("<br>"));
    QStringList names;
    for (const auto& t : Tools::specs())
        names << t.name.toHtmlEscaped();
    iTools_->setText(names.isEmpty() ? dim("None") : QString("<span style='color:%1'>%2</span>").arg(hex(TextMid), names.join(" · ")));
    auto& s = AppSettings::instance();
    QStringList seen;
    if (s.flag(keys::kSeeHoldings, true))
        seen << "holdings";
    if (s.flag(keys::kSeeWatchlist, true))
        seen << "watchlist";
    if (s.flag(keys::kSeeTransactions, false))
        seen << "trade history";
    const QString what = seen.isEmpty() ? QString("none of your account data") : "your " + seen.join(", ");
    privacy_->setText(p.id.isEmpty() ? QString()
                      : p.local     ? QString("Runs on this Mac. The AI may read %1; nothing leaves the device.").arg(what)
                                    : QString("Cloud model: questions and %1 go to %2 when it uses them.").arg(what, p.name));
}

void AskAiTab::ask(const QString& q0) {
    const QString q = q0.trimmed();
    if (q.isEmpty() || assistant_->busy())
        return;
    if (current_ < 0)
        newThread();
    if (threads_[current_].title.isEmpty()) {
        threads_[current_].title = q.left(60);
        renderThreads();
    }
    if (Llm::defaultModel().isEmpty()) {
        lines_.push_back({"you", q, {}});
        lines_.push_back({"error", "No AI model chosen yet. Open Settings › AI Models, connect Ollama, LM Studio or a "
                                   "cloud key, and pick a default model.", {}});
        render();
        return;
    }
    input_->clear();
    lastQuestion_ = q;
    lines_.push_back({"you", q, {}});
    render();
    send_->setEnabled(false);
    clock_.start();
    assistant_->ask(q);
}

void AskAiTab::render() {
    const QString dimc = hex(TextDim), down = hex(Down);
    QString html = QString("<html><body style='font-family:\"%1\"; font-size:%2px; color:%3'>")
                       .arg(uiFamily())
                       .arg(baseFontPx())
                       .arg(hex(Text));
    if (lines_.isEmpty())
        html += QString("<p style='color:%1; margin-top:40px' align='center'>Ask a question below, or start from a suggestion.</p>").arg(dimc);
    QStringList pendingTools;
    int toolCount = 0;
    auto flushTools = [&] {
        if (pendingTools.isEmpty())
            return;
        html += "<p style='margin:6px 0 2px 0'>" + pendingTools.join("&nbsp; ") + "</p>";
        html += QString("<p style='color:%1; margin:0 0 6px 0; font-size:%2px'>%3 call%4</p>")
                    .arg(dimc)
                    .arg(std::max(11, baseFontPx() - 2))
                    .arg(toolCount)
                    .arg(toolCount == 1 ? "" : "s");
        pendingTools.clear();
        toolCount = 0;
    };
    for (const auto& l : lines_) {
        if (l.kind != "tool")
            flushTools();
        if (l.kind == "you") {
            html += QString("<table width='100%' style='margin-top:16px'><tr><td align='right'>"
                            "<table cellpadding='9' bgcolor='%1'><tr><td style='color:%2'>%3</td></tr></table></td></tr></table>")
                        .arg(hex(AccentStrong), hex(AccentText), l.text.toHtmlEscaped().replace("\n", "<br>"));
        } else if (l.kind == "tool") {
            ++toolCount;
            const QString name = l.tool.isEmpty() ? l.text : l.tool;
            pendingTools << QString("<span style='background-color:%1; color:%2'>&nbsp;⚙ %3&nbsp;</span>")
                                .arg(hex(Input), hex(TextMid), name.toHtmlEscaped());
        } else if (l.kind == "thinking") {
            html += QString("<p style='color:%1'>%2</p>").arg(dimc, l.text.toHtmlEscaped());
        } else if (l.kind == "error") {
            html += QString("<p style='color:%1'><b>Problem:</b> %2</p>").arg(down, l.text.toHtmlEscaped());
        } else {
            QTextDocument d;
            d.setMarkdown(l.text);
            polishAnswer(d, uiFamily(), baseFontPx(), alpha(Accent, 0.18), color(Accent));
            QString body = d.toHtml();
            const int b = body.indexOf("<body");
            const int bs = body.indexOf('>', b) + 1;
            const int be = body.lastIndexOf("</body>");
            if (b >= 0 && be > bs)
                body = body.mid(bs, be - bs);
            html += QString("<table width='100%' cellpadding='12' bgcolor='%1' style='margin-top:4px'><tr><td>%2</td></tr></table>")
                        .arg(hex(theme::Panel), body);
        }
    }
    flushTools();
    html += "</body></html>";
    view_->setHtml(html);
    view_->verticalScrollBar()->setValue(view_->verticalScrollBar()->maximum());
    const bool answered = !lines_.isEmpty() && lines_.last().kind == "ai" && !assistant_->busy();
    actions_->setVisible(answered);
    starters_->setVisible(lines_.isEmpty());
    if (current_ >= 0)
        toolbar()->setSub(threads_[current_].title);
    renderInspector();
}

void AskAiTab::renderThreads() {
    threadList_->blockSignals(true);
    threadList_->clear();
    for (const auto& t : threads_) {
        auto* it = new QListWidgetItem(QString("%1\n%2").arg(t.title.isEmpty() ? QString("New thread") : t.title,
                                                           ago(QDateTime::fromSecsSinceEpoch(t.updated))));
        it->setToolTip(t.title);
        threadList_->addItem(it);
    }
    threadList_->setCurrentRow(current_);
    threadList_->blockSignals(false);
}

void AskAiTab::storeCurrent() {
    if (current_ < 0 || current_ >= threads_.size())
        return;
    auto& t = threads_[current_];
    QVector<Line> keep;
    for (const auto& l : lines_)
        if (l.kind != "thinking")
            keep << l;
    t.lines = keep;
    t.history = assistant_->history();
    t.updated = QDateTime::currentSecsSinceEpoch();
    // Most recent first.
    if (current_ > 0) {
        threads_.move(current_, 0);
        current_ = 0;
    }
    saveThreads();
    renderThreads();
}

void AskAiTab::newThread() {
    if (assistant_->busy())
        return;
    if (current_ >= 0 && threads_[current_].lines.isEmpty() && lines_.isEmpty())
        return; // already on an empty thread
    storeCurrent();
    Thread t;
    t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    t.updated = QDateTime::currentSecsSinceEpoch();
    threads_.prepend(t);
    current_ = 0;
    lines_.clear();
    assistant_->reset();
    lastMs_ = 0;
    renderThreads();
    render();
}

void AskAiTab::openThread(int i) {
    if (assistant_->busy() || i < 0 || i >= threads_.size())
        return;
    if (current_ >= 0 && current_ < threads_.size()) {
        auto& cur = threads_[current_];
        cur.lines.clear();
        for (const auto& l : lines_)
            if (l.kind != "thinking")
                cur.lines << l;
        cur.history = assistant_->history();
    }
    current_ = i;
    lines_ = threads_[i].lines;
    assistant_->setHistory(threads_[i].history);
    lastQuestion_.clear();
    lastMs_ = 0;
    render();
}

void AskAiTab::saveThreads() const {
    QJsonArray arr;
    for (const auto& t : threads_.mid(0, 30)) {
        if (t.lines.isEmpty())
            continue;
        QJsonArray lines, hist;
        for (const auto& l : t.lines)
            lines.append(QJsonObject{{"k", l.kind}, {"t", l.text}, {"tool", l.tool}});
        for (const auto& m : t.history)
            hist.append(QJsonObject{{"role", m.role},
                                    {"content", m.content},
                                    {"calls", m.toolCalls},
                                    {"callId", m.toolCallId},
                                    {"tool", m.toolName}});
        arr.append(QJsonObject{{"id", t.id}, {"title", t.title}, {"at", QString::number(t.updated)}, {"lines", lines}, {"history", hist}});
    }
    QFile f(threadsPath());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void AskAiTab::loadThreads() {
    QFile f(threadsPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const auto& v : QJsonDocument::fromJson(f.readAll()).array()) {
        const auto o = v.toObject();
        Thread t;
        t.id = o.value("id").toString();
        t.title = o.value("title").toString();
        t.updated = o.value("at").toString().toLongLong();
        for (const auto& l : o.value("lines").toArray()) {
            const auto lo = l.toObject();
            t.lines.push_back({lo.value("k").toString(), lo.value("t").toString(), lo.value("tool").toString()});
        }
        for (const auto& h : o.value("history").toArray()) {
            const auto ho = h.toObject();
            t.history.push_back({ho.value("role").toString(), ho.value("content").toString(), ho.value("calls").toArray(),
                                 ho.value("callId").toString(), ho.value("tool").toString()});
        }
        threads_ << t;
    }
}

} // namespace tickora::ui
