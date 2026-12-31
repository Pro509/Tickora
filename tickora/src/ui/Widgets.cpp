// Tickora — AGPL-3.0
#include "ui/Widgets.h"

#include "core/Theme.h"
#include "ui/kit/Kit.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QScrollArea>

namespace tickora::ui {

void TabBase::setToolbar(kit::Toolbar* t) {
    toolbar_ = t;
    connect(t, &kit::Toolbar::searchSubmitted, this, &TabBase::searchRequested);
}

Panel::Panel(const QString& title, QWidget* parent) : QFrame(parent) {
    setObjectName("panel");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* head = new QWidget;
    head->setObjectName("panelHead");
    head_ = new QHBoxLayout(head);
    head_->setContentsMargins(16, 13, 16, 0);
    title_ = new QLabel(title);
    title_->setObjectName("panelTitle");
    meta_ = new QLabel;
    meta_->setObjectName("panelMeta");
    head_->addWidget(title_);
    head_->addStretch();
    head_->addWidget(meta_);
    outer->addWidget(head);
    auto* bodyW = new QWidget;
    bodyW->setObjectName("panelBody");
    bodyW->setStyleSheet("QWidget#panelBody { background: transparent; }");
    body_ = new QVBoxLayout(bodyW);
    body_->setContentsMargins(16, 10, 16, 14);
    body_->setSpacing(10);
    outer->addWidget(bodyW, 1);
}

void Panel::setTitle(const QString& t) { title_->setText(t); }

void Panel::setMeta(const QString& text, const QColor& color) {
    meta_->setText(text);
    meta_->setStyleSheet(color.isValid() ? QString("color: %1;").arg(color.name()) : QString());
}

void Panel::addHeaderWidget(QWidget* w) { head_->addWidget(w); }

Card::Card(const QString& label, QWidget* parent) : QFrame(parent) {
    setObjectName("panel");
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(14, 11, 14, 12);
    l->setSpacing(3);
    auto* lab = new QLabel(label);
    lab->setObjectName("cardLabel");
    value_ = new QLabel("—");
    value_->setObjectName("cardValue");
    sub_ = new QLabel;
    sub_->setObjectName("note");
    sub_->hide();
    l->addWidget(lab);
    l->addWidget(value_);
    l->addWidget(sub_);
}

void Card::set(const QString& value, const QColor& color, const QString& sub) {
    value_->setText(value);
    value_->setStyleSheet(color.isValid() ? QString("color: %1;").arg(color.name()) : QString());
    sub_->setText(sub);
    sub_->setVisible(!sub.isEmpty());
}

static kit::Toolbar* addToolbar(QWidget* page, QVBoxLayout* outer, const QString& title, const QString& subtitle) {
    auto* tb = new kit::Toolbar(title, subtitle);
    outer->addWidget(tb);
    if (auto* t = qobject_cast<TabBase*>(page))
        t->setToolbar(tb);
    return tb;
}

QVBoxLayout* pageLayout(QWidget* page, const QString& title, const QString& subtitle, QWidget** headerRight) {
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* tb = addToolbar(page, outer, title, subtitle);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // pages never scroll sideways
    auto* content = new QWidget;
    auto* v = new QVBoxLayout(content);
    v->setContentsMargins(20, 18, 20, 24);
    v->setSpacing(14);
    auto* right = new QWidget;
    auto* rl = new QHBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(6);
    tb->right()->addWidget(right);
    if (headerRight)
        *headerRight = right;
    scroll->setWidget(content);
    outer->addWidget(scroll, 1);
    return v;
}

QVBoxLayout* pageLayoutFixed(QWidget* page, const QString& title, const QString& subtitle, kit::Toolbar** tbOut) {
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* tb = addToolbar(page, outer, title, subtitle);
    if (tbOut)
        *tbOut = tb;
    auto* body = new QWidget;
    auto* v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    outer->addWidget(body, 1);
    return v;
}

QPushButton* button(const QString& text, bool accent) {
    auto* b = new QPushButton(text);
    b->setCursor(Qt::PointingHandCursor);
    if (accent)
        b->setProperty("accent", true);
    return b;
}

QPushButton* linkButton(const QString& text) {
    auto* b = new QPushButton(text);
    b->setProperty("flat", true);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QLabel* label(const QString& text, const char* objectName, bool wrap) {
    auto* l = new QLabel(text);
    if (objectName)
        l->setObjectName(objectName);
    l->setWordWrap(wrap);
    return l;
}

QLabel* statusLabel(const QString& text, const QColor& color) {
    auto* l = new QLabel(text);
    l->setStyleSheet(QString("color: %1;").arg(color.name()));
    return l;
}

QTableWidget* table(const QStringList& headers, bool stretchFirst) {
    auto* t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->setItemDelegate(new kit::CellDelegate(t));
    t->verticalHeader()->hide();
    t->setShowGrid(false);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setFocusPolicy(Qt::StrongFocus);
    t->setWordWrap(false);
    t->verticalHeader()->setDefaultSectionSize(theme::baseFontPx() + 17);
    auto* h = t->horizontalHeader();
    h->setHighlightSections(false);
    h->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    h->setSectionResizeMode(QHeaderView::ResizeToContents);
    if (stretchFirst)
        h->setSectionResizeMode(0, QHeaderView::Stretch);
    else
        h->setStretchLastSection(true);
    return t;
}

QTableWidgetItem* cell(const QString& text, const QColor& color, bool right, bool bold) {
    auto* it = new QTableWidgetItem(text);
    if (color.isValid())
        it->setForeground(color);
    it->setTextAlignment((right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    if (bold) {
        QFont f = it->font();
        f.setBold(true);
        it->setFont(f);
    }
    return it;
}

namespace {
class NumItem : public QTableWidgetItem {
  public:
    using QTableWidgetItem::QTableWidgetItem;
    bool operator<(const QTableWidgetItem& o) const override {
        return data(Qt::UserRole).toDouble() < o.data(Qt::UserRole).toDouble();
    }
};
} // namespace

QTableWidgetItem* numCell(double v, const QString& text, const QColor& color) {
    auto* it = new NumItem(text);
    it->setData(Qt::UserRole, v);
    if (color.isValid())
        it->setForeground(color);
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

void fitTable(QTableWidget* t, int maxRows) {
    const int rows = maxRows < 0 ? t->rowCount() : std::min(t->rowCount(), maxRows);
    int h = t->horizontalHeader()->height() + 4;
    for (int i = 0; i < rows; ++i)
        h += t->rowHeight(i);
    if (rows == 0)
        h += t->verticalHeader()->defaultSectionSize();
    t->setMinimumHeight(h);
    t->setMaximumHeight(maxRows < 0 ? h : QWIDGETSIZE_MAX);
}

QWidget* hbox(std::initializer_list<QWidget*> widgets, int spacing, bool stretchEnd) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(spacing);
    for (auto* x : widgets)
        l->addWidget(x);
    if (stretchEnd)
        l->addStretch();
    return w;
}

QString ago(const QDateTime& t) {
    if (!t.isValid())
        return {};
    const qint64 s = t.secsTo(QDateTime::currentDateTime());
    if (s < 60)
        return "now";
    if (s < 3600)
        return QString("%1m ago").arg(s / 60);
    if (s < 86400)
        return QString("%1h ago").arg(s / 3600);
    return QString("%1d ago").arg(s / 86400);
}

QString dotOn(const QString& s) { return QStringLiteral("● ") + s; }
QString dotOff(const QString& s) { return QStringLiteral("○ ") + s; }

} // namespace tickora::ui
