// Tickora — AGPL-3.0
#include "ui/AskAiTab.h"

#include "ai/Llm.h"
#include "core/AppSettings.h"
#include "core/Theme.h"
#include "ui/AnswerFormat.h"

#include <QGridLayout>
#include <QKeyEvent>
#include <QScrollBar>

namespace tickora::ui {

AskAiTab::AskAiTab(QWidget* parent) : TabBase(parent), assistant_(new Assistant(this)) {
    QWidget* right = nullptr;
    auto* v = pageLayout(this, "Ask AI", "Ask about a stock, the market or your portfolio. The AI can read your data, never change it or trade.", &right);
    model_ = label("", "mid");
    auto* change = button("Change model");
    auto* fresh = button("New chat");
    right->layout()->addWidget(model_);
    right->layout()->addWidget(change);
    right->layout()->addWidget(fresh);
    connect(change, &QPushButton::clicked, this, [this] { emit settingsRequested(); });
    connect(fresh, &QPushButton::clicked, this, [this] {
        assistant_->reset();
        lines_.clear();
        render();
    });

    // Two rows of two, so the suggestions never push the page wider than a small window.
    auto* chips = new QGridLayout;
    chips->setHorizontalSpacing(12);
    chips->setVerticalSpacing(10);
    int n = 0;
    for (const QString& s : {QString("How concentrated is my portfolio?"), QString("Explain today's NIFTY move"),
                             QString("Compare TCS and Infosys"), QString("What news affects my holdings?")}) {
        auto* b = button(s);
        b->setText(s);
        connect(b, &QPushButton::clicked, this, [this, s] { ask(s); });
        chips->addWidget(b, n / 2, n % 2);
        ++n;
    }
    chips->setColumnStretch(2, 1);
    v->addLayout(chips);

    auto* p = new Panel("Conversation");
    view_ = new QTextBrowser;
    view_->setOpenExternalLinks(true);
    view_->document()->setDocumentMargin(14); // room for hanging quote marks
    view_->setMinimumHeight(320);
    view_->setStyleSheet(QString("QTextBrowser { background: %1; border: none; }").arg(theme::hex(theme::Panel)));
    p->body()->addWidget(view_);
    input_ = new QPlainTextEdit;
    input_->setPlaceholderText("Ask about a stock, the market or your portfolio…  (Enter to send, Shift+Enter for a new line)");
    input_->setFixedHeight(84);
    input_->installEventFilter(this);
    send_ = button("Ask", true);
    auto* row = new QHBoxLayout;
    row->addWidget(input_, 1);
    row->addWidget(send_, 0, Qt::AlignBottom);
    p->body()->addLayout(row);
    privacy_ = label("", "note", true);
    p->body()->addWidget(privacy_);
    p->body()->addWidget(label("Tickora's AI explains and analyses; it is not investment advice and it cannot place orders. "
                       "Answers can be wrong, and prices are delayed. For personal advice, consult a SEBI-registered "
                       "investment adviser.",
                       "disclaimer", true));
    v->addWidget(p, 1);

    connect(send_, &QPushButton::clicked, this, [this] { ask(input_->toPlainText()); });
    connect(assistant_, &Assistant::event, this, [this](const AssistantEvent& e) {
        if (!lines_.isEmpty() && lines_.last().kind == "thinking")
            lines_.removeLast();
        switch (e.kind) {
        case AssistantEvent::Thinking:
            lines_.push_back({"thinking", e.text});
            break;
        case AssistantEvent::ToolUse:
            lines_.push_back({"tool", e.text});
            lines_.push_back({"thinking", "Thinking…"});
            break;
        case AssistantEvent::Answer:
            lines_.push_back({"ai", e.text});
            break;
        case AssistantEvent::Error:
            lines_.push_back({"error", e.text});
            break;
        }
        render();
    });
    connect(assistant_, &Assistant::finished, this, [this] {
        send_->setEnabled(true);
        send_->setText("ASK");
    });
    render();
    refreshModel();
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
    if (p.id.isEmpty()) {
        model_->setText("NO MODEL CHOSEN");
        privacy_->setText("Choose a local model or add a cloud key in Settings → AI engine.");
        return;
    }
    model_->setText(QString("%1 · %2").arg(p.name.toUpper(), Llm::defaultModel()));
    auto& s = AppSettings::instance();
    QStringList seen;
    if (s.flag(keys::kSeeHoldings, true))
        seen << "holdings";
    if (s.flag(keys::kSeeWatchlist, true))
        seen << "watchlist";
    if (s.flag(keys::kSeeTransactions, false))
        seen << "trade history";
    const QString what = seen.isEmpty() ? QString("none of your account data") : "your " + seen.join(", ");
    privacy_->setText(p.local ? QString("Runs on this computer. The AI may read %1.").arg(what)
                              : QString("Cloud model: your questions and %1 are sent to %2 when it uses them.")
                                    .arg(what, p.name));
}

void AskAiTab::ask(const QString& q0) {
    const QString q = q0.trimmed();
    if (q.isEmpty() || assistant_->busy())
        return;
    if (Llm::defaultModel().isEmpty()) {
        lines_.push_back({"you", q});
        lines_.push_back({"error", "No AI model chosen yet. Open Settings (F9) → AI engine, connect Ollama, LM Studio or a "
                                   "cloud key, and pick a default model."});
        render();
        return;
    }
    input_->clear();
    lines_.push_back({"you", q});
    render();
    send_->setEnabled(false);
    send_->setText("…");
    assistant_->ask(q);
}

void AskAiTab::render() {
    const QString dim = theme::hex(theme::TextDim), acc = theme::hex(theme::Accent), down = theme::hex(theme::Down);
    QString html = QString("<html><body style='font-family:\"%1\"; font-size:%2px; color:%3'>")
                       .arg(theme::monoFamily())
                       .arg(theme::baseFontPx())
                       .arg(theme::hex(theme::Text));
    if (lines_.isEmpty())
        html += QString("<p style='color:%1'>Ask a question below, or press one of the suggestions above.</p>").arg(dim);
    for (const auto& l : lines_) {
        if (l.kind == "you")
            html += QString("<p style='margin-top:18px'><span style='color:%1;font-weight:700'>YOU&gt;</span> %2</p>")
                        .arg(acc, l.text.toHtmlEscaped().replace("\n", "<br>"));
        else if (l.kind == "tool")
            html += QString("<p style='color:%1;margin:2px 0'>&nbsp;&nbsp;⟳ %2</p>").arg(dim, l.text.toHtmlEscaped());
        else if (l.kind == "thinking")
            html += QString("<p style='color:%1'>&nbsp;&nbsp;%2</p>").arg(dim, l.text.toHtmlEscaped());
        else if (l.kind == "error")
            html += QString("<p style='color:%1'><b>PROBLEM:</b> %2</p>").arg(down, l.text.toHtmlEscaped());
        else {
            QTextDocument d;
            d.setMarkdown(l.text);
            polishAnswer(d, theme::monoFamily(), theme::baseFontPx(), theme::color(theme::AccentBg), theme::color(theme::Accent));
            QString body = d.toHtml();
            const int b = body.indexOf("<body");
            const int bs = body.indexOf('>', b) + 1;
            const int be = body.lastIndexOf("</body>");
            if (b >= 0 && be > bs)
                body = body.mid(bs, be - bs);
            html += QString("<p style='color:%1;font-weight:700;margin-top:10px'>TICKORA AI&gt;</p>%2").arg(acc, body);
        }
    }
    html += "</body></html>";
    view_->setHtml(html);
    view_->verticalScrollBar()->setValue(view_->verticalScrollBar()->maximum());
}

} // namespace tickora::ui
