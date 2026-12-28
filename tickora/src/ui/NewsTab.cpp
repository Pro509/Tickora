// Tickora — AGPL-3.0
#include "ui/NewsTab.h"

#include "core/Theme.h"
#include "data/Portfolio.h"

#include <QDesktopServices>
#include <QRegularExpression>

namespace tickora::ui {

NewsTab::NewsTab(QWidget* parent) : TabBase(parent) {
    QWidget* right = nullptr;
    auto* v = pageLayout(this, "News", "Headlines from the feeds you chose in Settings. Double-click one to read it in your browser.", &right);
    auto* refresh = button("Refresh headlines");
    auto* feeds = button("Choose feeds");
    right->layout()->addWidget(feeds);
    right->layout()->addWidget(refresh);
    connect(refresh, &QPushButton::clicked, this, &NewsTab::reload);
    connect(feeds, &QPushButton::clicked, this, [this] { emit settingsRequested(); });

    filter_ = new QComboBox;
    filter_->addItems({"ALL HEADLINES", "ABOUT MY HOLDINGS", "ABOUT MY WATCHLIST"});
    find_ = new QLineEdit;
    find_->setPlaceholderText("Filter headlines…");
    auto* row = new QHBoxLayout;
    row->addWidget(filter_);
    row->addWidget(find_, 1);
    v->addLayout(row);
    connect(filter_, &QComboBox::currentIndexChanged, this, &NewsTab::render);
    connect(find_, &QLineEdit::textChanged, this, &NewsTab::render);

    status_ = label("", "note", true);
    v->addWidget(status_);

    auto* split = new QHBoxLayout;
    split->setSpacing(20);
    auto* lp = new Panel("Headlines");
    list_ = new QListWidget;
    list_->setWordWrap(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // long headlines wrap, never scroll sideways
    list_->setResizeMode(QListView::Adjust);
    list_->setTextElideMode(Qt::ElideRight);
    list_->setMinimumHeight(560);
    lp->body()->addWidget(list_);
    split->addWidget(lp, 3);
    auto* pp = new Panel("Preview");
    preview_ = label("Select a headline.", nullptr, true);
    preview_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    preview_->setTextFormat(Qt::RichText);
    preview_->setOpenExternalLinks(true);
    pp->body()->addWidget(preview_);
    auto* ask = button("Ask AI what this means", true);
    pp->body()->addWidget(ask);
    pp->body()->addStretch();
    split->addWidget(pp, 2);
    v->addLayout(split);

    connect(list_, &QListWidget::currentRowChanged, this, [this](int) {
        auto* it = list_->currentItem();
        if (!it)
            return;
        const int i = it->data(Qt::UserRole).toInt();
        if (i < 0 || i >= items_.size())
            return;
        const auto& n = items_[i];
        preview_->setText(QString("<p style='font-weight:700'>%1</p><p style='color:" + theme::hex(theme::TextDim) + "'>%2 · %3</p><p>%4</p>"
                                  "<p><a href='%5'>Open article ↗</a></p>")
                              .arg(n.title.toHtmlEscaped(), n.source.toHtmlEscaped(),
                                   n.published.toLocalTime().toString("d MMM yyyy, HH:mm"), n.summary.toHtmlEscaped(),
                                   n.link.toHtmlEscaped()));
    });
    connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        const int i = it->data(Qt::UserRole).toInt();
        if (i >= 0 && i < items_.size())
            QDesktopServices::openUrl(QUrl(items_[i].link));
    });
    connect(ask, &QPushButton::clicked, this, [this] {
        auto* it = list_->currentItem();
        if (!it)
            return;
        const int i = it->data(Qt::UserRole).toInt();
        if (i >= 0 && i < items_.size())
            emit askAiRequested("Explain this headline and whether it affects any of my holdings: \"" + items_[i].title +
                                "\" (" + items_[i].source + ")");
    });
}

void NewsTab::activated() {
    if (QDateTime::currentSecsSinceEpoch() - loadedAt_ > 300)
        reload();
}

void NewsTab::reload() {
    loadedAt_ = QDateTime::currentSecsSinceEpoch();
    status_->setText("Loading feeds…");
    News::instance().fetchAll(this, [this](const QVector<NewsItem>& items, const QStringList& errors) {
        items_ = items;
        QString s = QString("%1 headlines · updated %2").arg(items.size()).arg(QTime::currentTime().toString("HH:mm"));
        if (!errors.isEmpty())
            s += " · " + QString::number(errors.size()) + " feed(s) failed: " + errors.join("; ");
        status_->setText(s);
        render();
    });
}

void NewsTab::render() {
    list_->clear();
    QStringList terms;
    if (filter_->currentIndex() == 1) {
        for (const auto& h : Portfolio::instance().holdings()) {
            terms << h.symbol.section('-', 0, 0);
            if (!h.name.isEmpty())
                terms << h.name.section(' ', 0, 0);
        }
    } else if (filter_->currentIndex() == 2) {
        for (const auto& s : Portfolio::instance().watchlist())
            terms << s.section('.', 0, 0);
    }
    terms.removeDuplicates();
    terms.removeAll(QString());
    const QString f = find_->text().trimmed();
    int shown = 0;
    for (int i = 0; i < items_.size(); ++i) {
        const auto& n = items_[i];
        const QString hay = n.title + " " + n.summary;
        if (!f.isEmpty() && !hay.contains(f, Qt::CaseInsensitive))
            continue;
        if (filter_->currentIndex() > 0) {
            bool hit = false;
            for (const auto& t : terms)
                if (t.size() >= 3 &&
                    hay.contains(QRegularExpression("\\b" + QRegularExpression::escape(t) + "\\b",
                                                    QRegularExpression::CaseInsensitiveOption))) {
                    hit = true;
                    break;
                }
            if (!hit)
                continue;
        }
        auto* it = new QListWidgetItem(n.title + "\n" + n.source.toUpper() + " · " + ago(n.published));
        it->setData(Qt::UserRole, i);
        list_->addItem(it);
        ++shown;
    }
    if (shown == 0)
        list_->addItem(filter_->currentIndex() > 0 && terms.isEmpty() ? "Add holdings or watchlist symbols first. This filter shows news that mentions them."
                                                                        : "No headlines match this filter.");
}

} // namespace tickora::ui
