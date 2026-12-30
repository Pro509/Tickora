// Tickora — AGPL-3.0
#include "ui/kit/Kit.h"

#include "core/Format.h"
#include "core/Theme.h"

#include <QAction>
#include <QApplication>
#include <QHash>
#include <QKeySequence>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QSvgRenderer>
#include <algorithm>
#include <cmath>

namespace tickora::ui::kit {

using namespace tickora::theme;

static const QHash<QString, QString>& iconPaths() {
    static const QHash<QString, QString> m = {
        {"today", "<circle cx='12' cy='12' r='4'/><path d='M12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M5.3 18.7l1.4-1.4M17.3 6.7l1.4-1.4'/>"},
        {"pie", "<path d='M12 3a9 9 0 1 0 9 9h-9z'/><path d='M15 3.5A9 9 0 0 1 20.5 9H15z'/>"},
        {"globe", "<circle cx='12' cy='12' r='9'/><path d='M3 12h18M12 3c2.5 2.6 3.8 5.6 3.8 9s-1.3 6.4-3.8 9c-2.5-2.6-3.8-5.6-3.8-9S9.5 5.6 12 3z'/>"},
        {"filter", "<path d='M4 5h16l-6 7.5V19l-4 1.5v-8z'/>"},
        {"spark", "<path d='M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z'/><path d='M18.5 15.5l.7 2 2 .7-2 .7-.7 2-.7-2-2-.7 2-.7z'/>"},
        {"news", "<rect x='4' y='4.5' width='16' height='15' rx='2'/><path d='M8 9h8M8 12.5h8M8 16h5'/>"},
        {"gear", "<circle cx='12' cy='12' r='3'/><path d='M12 2.8v3M12 18.2v3M2.8 12h3M18.2 12h3M5.5 5.5l2.1 2.1M16.4 16.4l2.1 2.1M5.5 18.5l2.1-2.1M16.4 7.6l2.1-2.1'/>"},
        {"search", "<circle cx='11' cy='11' r='6.5'/><path d='M16 16l4.5 4.5'/>"},
        {"lock", "<rect x='5' y='10.5' width='14' height='10' rx='2'/><path d='M8 10.5V7.5a4 4 0 0 1 8 0v3'/>"},
        {"file", "<path d='M6 3h8l4 4v14H6z'/><path d='M14 3v4h4'/>"},
        {"link", "<path d='M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1'/><path d='M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1'/>"},
        {"pencil", "<path d='M4 20l4-1L19 8l-3-3L5 16z'/>"},
        {"check", "<path d='M5 12.5l4.5 4.5L19 7.5'/>"},
        {"send", "<path d='M12 19V5M6 11l6-6 6 6'/>"},
        {"cpu", "<rect x='6' y='6' width='12' height='12' rx='2'/><path d='M9 2.5v3M15 2.5v3M9 18.5v3M15 18.5v3M2.5 9h3M2.5 15h3M18.5 9h3M18.5 15h3'/>"},
        {"key", "<circle cx='8' cy='15' r='4'/><path d='M11 12l9-9M17 6l3 3'/>"},
        {"shield", "<path d='M12 3l7 3v6c0 4.5-3 7.5-7 9-4-1.5-7-4.5-7-9V6z'/>"},
        {"bell", "<path d='M6 16V11a6 6 0 0 1 12 0v5l1.5 2h-15z'/><path d='M10 20.5h4'/>"},
        {"plus", "<path d='M12 5v14M5 12h14'/>"},
        {"share", "<path d='M12 3v12M7.5 7.5L12 3l4.5 4.5'/><path d='M5 12v8h14v-8'/>"},
        {"copy", "<rect x='8' y='8' width='12' height='12' rx='2'/><path d='M16 8V4H4v12h4'/>"},
        {"retry", "<path d='M20 11a8 8 0 1 0-2.3 5.7'/><path d='M20 4v7h-7'/>"},
        {"pin", "<path d='M9 3h6l-1 6 4 4H6l4-4z'/><path d='M12 13v8'/>"},
        {"chev", "<path d='M9 6l6 6-6 6'/>"},
        {"tool", "<path d='M14.5 6.5a4 4 0 0 0-5.3 5.3L4 17l3 3 5.2-5.2a4 4 0 0 0 5.3-5.3l-2.5 2.5-2.5-.5-.5-2.5z'/>"},
        {"feed", "<path d='M5 19a1 1 0 1 0 0-.1M5 11a8 8 0 0 1 8 8M5 4a15 15 0 0 1 15 15'/>"},
        {"kbd", "<rect x='3' y='6' width='18' height='12' rx='2'/><path d='M7 10h1M11 10h1M15 10h1M7 14h10'/>"},
        {"chart", "<path d='M4 19h16'/><path d='M6 15l4-5 3 3 5-7'/>"},
        {"star", "<path d='M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8L12 16.9l-5.2 2.7 1-5.8L3.5 9.7l5.9-.9z'/>"},
        {"sync", "<path d='M4 12a8 8 0 0 1 13.7-5.7L20 8.5'/><path d='M20 4v4.5h-4.5'/><path d='M20 12a8 8 0 0 1-13.7 5.7L4 15.5'/><path d='M4 20v-4.5h4.5'/>"},
        {"trash", "<path d='M4.5 7h15M9.5 7V4.5h5V7M6.5 7l1 13h9l1-13'/>"},
        {"more", "<circle cx='6' cy='12' r='1.2'/><circle cx='12' cy='12' r='1.2'/><circle cx='18' cy='12' r='1.2'/>"},
        {"briefcase", "<rect x='3.5' y='7' width='17' height='12.5' rx='2'/><path d='M9 7V5h6v2M3.5 12.5h17'/>"},
    };
    return m;
}

QPixmap iconPixmap(const QString& name, const QColor& color, int px) {
    const QString body = iconPaths().value(name);
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    QPixmap pm(QSize(px, px) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    if (body.isEmpty())
        return pm;
    const QString svg = QString("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='none' "
                                "stroke='%1' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>%2</svg>")
                            .arg(color.name(), body);
    QSvgRenderer r(svg.toUtf8());
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(color.alphaF());
    r.render(&p, QRectF(0, 0, px, px));
    return pm;
}

QIcon icon(const QString& name, const QColor& color, int px) {
    QIcon ic;
    ic.addPixmap(iconPixmap(name, color, px), QIcon::Normal);
    ic.addPixmap(iconPixmap(name, color, px), QIcon::Active);
    ic.addPixmap(iconPixmap(name, theme::color(TextDim), px), QIcon::Disabled);
    return ic;
}

// ── KCard ────────────────────────────────────────────────────────────────────

KCard::KCard(const QString& title, QWidget* parent) : QFrame(parent) {
    setObjectName("card");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(16, 13, 16, 14);
    outer->setSpacing(10);
    head_ = new QWidget;
    head_->setObjectName("panelHead");
    headRow_ = new QHBoxLayout(head_);
    headRow_->setContentsMargins(0, 0, 0, 0);
    headRow_->setSpacing(8);
    title_ = new QLabel(title);
    title_->setObjectName("cardTitle");
    sub_ = new QLabel;
    sub_->setObjectName("cardSub");
    sub_->hide();
    headRow_->addWidget(title_);
    headRow_->addWidget(sub_);
    headRow_->addStretch();
    outer->addWidget(head_);
    head_->setVisible(!title.isEmpty());
    body_ = new QVBoxLayout;
    body_->setContentsMargins(0, 0, 0, 0);
    body_->setSpacing(10);
    outer->addLayout(body_, 1);
}

void KCard::setTitle(const QString& t) {
    title_->setText(t);
    head_->setVisible(true);
}

void KCard::setSub(const QString& s) {
    sub_->setText(s);
    sub_->setVisible(!s.isEmpty());
}

void KCard::addHeaderWidget(QWidget* w) {
    headRow_->addWidget(w);
    head_->setVisible(true);
}

// ── Kpi ──────────────────────────────────────────────────────────────────────

Kpi::Kpi(const QString& label, const QString& definition, QWidget* parent) : QFrame(parent) {
    setObjectName("card");
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(14, 11, 14, 12);
    l->setSpacing(3);
    auto* lab = new QLabel(label);
    lab->setObjectName("kpiLabel");
    if (!definition.isEmpty()) {
        lab->setToolTip(definition);
        lab->setCursor(Qt::WhatsThisCursor);
    }
    value_ = new QLabel(QStringLiteral("—"));
    value_->setObjectName("kpiValue");
    sub_ = new QLabel;
    sub_->setObjectName("cardSub");
    sub_->setTextFormat(Qt::RichText);
    sub_->hide();
    l->addWidget(lab);
    l->addWidget(value_);
    l->addWidget(sub_);
    l->addStretch();
}

void Kpi::set(const QString& value, const QColor& color, const QString& subRich) {
    value_->setText(value);
    value_->setStyleSheet(color.isValid() ? QString("color: %1;").arg(hex(color)) : QString());
    sub_->setText(subRich);
    sub_->setVisible(!subRich.isEmpty());
}

// ── Segmented ────────────────────────────────────────────────────────────────

Segmented::Segmented(const QStringList& options, int selected, QWidget* parent) : QFrame(parent) {
    setObjectName("segFrame");
    row_ = new QHBoxLayout(this);
    row_->setContentsMargins(2, 2, 2, 2);
    row_->setSpacing(2);
    group_ = new QButtonGroup(this);
    group_->setExclusive(true);
    connect(group_, &QButtonGroup::idClicked, this, &Segmented::changed);
    setOptions(options, selected);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void Segmented::setOptions(const QStringList& options, int selected) {
    for (auto* b : group_->buttons()) {
        group_->removeButton(b);
        b->deleteLater();
    }
    for (int i = 0; i < options.size(); ++i) {
        auto* b = new QPushButton(options[i]);
        b->setObjectName("seg");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setChecked(i == selected);
        group_->addButton(b, i);
        row_->addWidget(b);
    }
}

int Segmented::current() const { return group_->checkedId(); }

QString Segmented::currentText() const {
    auto* b = group_->checkedButton();
    return b ? b->text() : QString();
}

void Segmented::setCurrent(int i) {
    if (auto* b = group_->button(i))
        b->setChecked(true);
}

// ── Small pieces ─────────────────────────────────────────────────────────────

QLabel* chip(const QString& text, ChipKind kind) {
    auto* l = new QLabel(text);
    l->setObjectName(kind == ChipKind::Accent ? "chipAccent" : kind == ChipKind::Up ? "chipUp" : kind == ChipKind::Down ? "chipDown" : "chip");
    l->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return l;
}

QLabel* chipFor(double change, const QString& text) {
    return chip(text, change > 0 ? ChipKind::Up : change < 0 ? ChipKind::Down : ChipKind::Plain);
}

QPushButton* chipButton(const QString& text) {
    auto* b = new QPushButton(text);
    b->setObjectName("chipBtn");
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QPushButton* iconButton(const QString& iconName, const QString& accessibleName) {
    auto* b = new QPushButton;
    b->setObjectName("iconBtn");
    b->setIcon(icon(iconName, theme::color(TextMid), 16));
    b->setIconSize(QSize(16, 16));
    b->setToolTip(accessibleName);
    b->setAccessibleName(accessibleName);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QPushButton* prominent(const QString& text) {
    auto* b = new QPushButton(text);
    b->setProperty("accent", true);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QLabel* sectionHead(const QString& text) {
    auto* l = new QLabel(text);
    l->setObjectName("sectionHead");
    return l;
}

QString minusSign(const QString& s) {
    QString out = s;
    if (out.startsWith('-'))
        out.replace(0, 1, QChar(0x2212));
    return out;
}

QString signedSpan(double v, const QString& text) {
    const QColor c = v > 0 ? theme::color(Up) : v < 0 ? theme::color(Down) : theme::color(TextDim);
    return QString("<span style='color:%1'>%2</span>").arg(hex(c), minusSign(text).toHtmlEscaped());
}

QString pctSpan(double pct, int decimals) {
    const double scale = std::pow(10.0, decimals);
    if (std::round(pct * scale) == 0)
        pct = 0; // −0.00% reads as a fall that is not there
    const QString t = (pct > 0 ? "+" : pct < 0 ? "-" : "") + QString::number(std::abs(pct), 'f', decimals) + "%";
    return signedSpan(pct, t);
}

QString bigMoney(double v, const QString& cur) {
    if (!std::isfinite(v) || v == 0)
        return QStringLiteral("—");
    const double a = std::abs(v);
    const QString sym = fmt::currencySymbol(cur.isEmpty() ? QString("INR") : cur);
    const QString sign = v < 0 ? QString(QChar(0x2212)) : QString();
    if (cur.isEmpty() || cur == "INR") {
        if (a >= 1e12)
            return sign + sym + QString::number(a / 1e12, 'f', 2) + "L Cr";
        if (a >= 1e7)
            return sign + sym + fmt::number(a / 1e7, 0) + " Cr";
    }
    return sign + sym + minusSign(fmt::compact(a));
}

QString dim(const QString& s) { return QString("<span style='color:%1'>%2</span>").arg(hex(TextDim), s); }

// ── Toolbar ──────────────────────────────────────────────────────────────────

Toolbar::Toolbar(const QString& title, const QString& sub, QWidget* parent) : QWidget(parent) {
    setObjectName("toolbar");
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(52);
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(18, 0, 18, 0);
    l->setSpacing(12);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    titles->addStretch();
    title_ = new QLabel(title);
    title_->setObjectName("tbTitle");
    sub_ = new QLabel(sub);
    sub_->setObjectName("tbSub");
    sub_->setVisible(!sub.isEmpty());
    titles->addWidget(title_);
    titles->addWidget(sub_);
    titles->addStretch();
    l->addLayout(titles);
    center_ = new QHBoxLayout;
    center_->setSpacing(8);
    auto* centerWrap = new QHBoxLayout;
    centerWrap->addStretch();
    centerWrap->addLayout(center_);
    centerWrap->addStretch();
    l->addLayout(centerWrap, 1);
    search_ = new QLineEdit;
    search_->setObjectName("search");
    search_->setPlaceholderText("Search symbols or ask");
    search_->setAccessibleName("Search symbols or ask Tickora");
    search_->setClearButtonEnabled(true);
    search_->setFixedWidth(230);
    search_->addAction(icon("search", theme::color(TextDim), 14), QLineEdit::LeadingPosition);
    search_->setToolTip(QKeySequence(Qt::CTRL | Qt::Key_K).toString(QKeySequence::NativeText));
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        const QString t = search_->text().trimmed();
        if (t.isEmpty())
            return;
        search_->clear();
        emit searchSubmitted(t);
    });
    l->addWidget(search_);
    right_ = new QHBoxLayout;
    right_->setSpacing(6);
    l->addLayout(right_);
}

void Toolbar::setTitle(const QString& t) { title_->setText(t); }

void Toolbar::setSub(const QString& s) {
    sub_->setText(s);
    sub_->setVisible(!s.isEmpty());
}

// ── CellDelegate ─────────────────────────────────────────────────────────────

void CellDelegate::paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& idx) const {
    const QVariant spark = idx.data(SparkRole), bar = idx.data(BarRole), sub = idx.data(SubRole);
    const bool dot = idx.data(DotRole).toBool();
    if (!spark.isValid() && !bar.isValid() && !sub.isValid() && !dot) {
        QStyledItemDelegate::paint(p, o, idx);
        return;
    }
    QStyleOptionViewItem opt(o);
    initStyleOption(&opt, idx);
    const QString text = opt.text;
    opt.text.clear();
    QStyle* st = opt.widget ? opt.widget->style() : QApplication::style();
    st->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRect r = opt.rect.adjusted(8, 3, -8, -3);
    if (spark.isValid()) {
        QVector<double> v;
        for (const auto& x : spark.toList())
            v << x.toDouble();
        if (v.size() >= 2) {
            double lo = v.first(), hi = v.first();
            for (double x : v) {
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
            const double span = hi - lo > 0 ? hi - lo : 1;
            const int h = std::min(r.height(), 20);
            const QRectF box(r.left(), r.center().y() - h / 2.0, r.width(), h);
            QPainterPath path;
            for (int i = 0; i < v.size(); ++i) {
                const QPointF pt(box.left() + box.width() * i / (v.size() - 1), box.bottom() - (v[i] - lo) / span * box.height());
                if (i == 0)
                    path.moveTo(pt);
                else
                    path.lineTo(pt);
            }
            p->setPen(QPen(v.last() >= v.first() ? theme::color(Up) : theme::color(Down), 1.4));
            p->drawPath(path);
        }
        p->restore();
        return;
    }
    QColor fg = theme::color(Text);
    const QVariant fgv = idx.data(Qt::ForegroundRole);
    if (fgv.canConvert<QBrush>() && qvariant_cast<QBrush>(fgv).style() != Qt::NoBrush)
        fg = qvariant_cast<QBrush>(fgv).color();
    const int align = idx.data(Qt::TextAlignmentRole).isValid() ? idx.data(Qt::TextAlignmentRole).toInt() : int(Qt::AlignLeft | Qt::AlignVCenter);
    const Qt::Alignment h = Qt::Alignment(align) & Qt::AlignHorizontal_Mask;
    p->setFont(opt.font);
    if (sub.isValid()) {
        QFont f = opt.font;
        f.setWeight(QFont::DemiBold);
        p->setFont(f);
        p->setPen(fg);
        const QRect top(r.left(), r.top(), r.width(), r.height() / 2);
        p->drawText(top, h | Qt::AlignBottom, text);
        QFont sf = opt.font;
        sf.setPixelSize(std::max(11, theme::baseFontPx() - 2));
        sf.setWeight(QFont::Normal);
        p->setFont(sf);
        p->setPen(theme::color(TextDim));
        const QRect bot(r.left(), r.top() + r.height() / 2 + 1, r.width(), r.height() / 2);
        p->drawText(bot, h | Qt::AlignTop, QFontMetrics(sf).elidedText(sub.toString(), Qt::ElideRight, r.width()));
    } else {
        p->setPen(fg);
        QRect tr = r;
        if (bar.isValid())
            tr.setBottom(r.bottom() - 5);
        p->drawText(tr, h | Qt::AlignVCenter, text);
        if (dot) {
            const int w = QFontMetrics(opt.font).horizontalAdvance(text);
            const int x = h & Qt::AlignRight ? tr.right() - w - 9 : tr.left() + w + 6;
            p->setPen(Qt::NoPen);
            p->setBrush(theme::color(Accent));
            p->drawEllipse(QPointF(x + 2.5, tr.center().y() + 0.5), 2.8, 2.8);
        }
        if (bar.isValid()) {
            const double f = std::clamp(bar.toDouble(), 0.0, 1.0);
            const QRectF track(r.left(), r.bottom() - 3, r.width(), 3);
            p->setPen(Qt::NoPen);
            p->setBrush(theme::color(Input));
            p->drawRoundedRect(track, 1.5, 1.5);
            p->setBrush(theme::color(Accent));
            QRectF fill = track;
            fill.setWidth(track.width() * f);
            p->drawRoundedRect(fill, 1.5, 1.5);
        }
    }
    p->restore();
}

QSize CellDelegate::sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const {
    QSize s = QStyledItemDelegate::sizeHint(opt, idx);
    if (idx.data(SubRole).isValid()) {
        const QString t = idx.data(Qt::DisplayRole).toString(), sub = idx.data(SubRole).toString();
        QFontMetrics fm(opt.font);
        s.setWidth(std::max(fm.horizontalAdvance(t), std::min(fm.horizontalAdvance(sub), 200)) + 22);
        s.setHeight(std::max(s.height(), fm.height() * 2 + 10));
    }
    if (idx.data(SparkRole).isValid())
        s.setWidth(std::max(s.width(), 86));
    if (idx.data(DotRole).toBool())
        s.setWidth(s.width() + 12);
    return s;
}

QColor category(int i) {
    static const char* dark[] = {"#409cff", "#32d74b", "#ff9f0a", "#bf5af2", "#64d2ff", "#ff375f", "#ffd60a", "#98989d"};
    static const char* light[] = {"#006ce0", "#248a33", "#c76a00", "#8e3bbf", "#0a84a8", "#d1003f", "#a87d00", "#6e6e73"};
    return QColor((isDark() ? dark : light)[i % 8]);
}

} // namespace tickora::ui::kit
