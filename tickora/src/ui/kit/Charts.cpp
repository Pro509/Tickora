// Tickora — AGPL-3.0
#include "ui/kit/Charts.h"

#include "core/Format.h"
#include "core/Theme.h"
#include "ui/kit/Kit.h"

#include <QDateTime>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace tickora::ui::kit {

using namespace tickora::theme;

namespace {
QFont small(int delta = -2, int weight = QFont::Normal) { return uiFont(std::max(11, baseFontPx() + delta), weight); }

double smoothstep(double t) { return t * t * (3 - 2 * t); }

// Fill under a line: alpha falls along an eased curve, never linearly.
QLinearGradient easedFill(const QColor& c, double top, double bottom, double a0) {
    QLinearGradient g(0, top, 0, bottom);
    for (int i = 0; i <= 6; ++i) {
        const double t = i / 6.0;
        QColor k = c;
        k.setAlphaF(a0 * (1 - smoothstep(t)));
        g.setColorAt(t, k);
    }
    return g;
}

QString defaultFmt(double v) {
    const double a = std::abs(v);
    return fmt::number(v, a >= 1000 ? 0 : a >= 100 ? 1 : 2);
}
} // namespace

QColor heat(double pct, double saturateAt) {
    const double t = std::clamp(std::abs(pct) / saturateAt, 0.0, 1.0);
    QColor c = pct >= 0 ? color(Up) : color(Down);
    c.setAlphaF(0.14 + 0.66 * t);
    return c;
}

// ── Sparkline ────────────────────────────────────────────────────────────────

Sparkline::Sparkline(QWidget* parent) : QWidget(parent) { setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed); }

void Sparkline::setValues(const QVector<double>& v, const QColor& c) {
    v_ = v;
    color_ = c;
    update();
}

void Sparkline::paintEvent(QPaintEvent*) {
    if (v_.size() < 2)
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto [mn, mx] = std::minmax_element(v_.begin(), v_.end());
    const double lo = *mn, span = (*mx - *mn) > 0 ? *mx - *mn : 1;
    const QRectF r = QRectF(rect()).adjusted(1, 2, -1, -2);
    QPainterPath path;
    for (int i = 0; i < v_.size(); ++i) {
        const QPointF pt(r.left() + r.width() * i / (v_.size() - 1), r.bottom() - (v_[i] - lo) / span * r.height());
        if (i == 0)
            path.moveTo(pt);
        else
            path.lineTo(pt);
    }
    const QColor c = color_.isValid() ? color_ : (v_.last() >= v_.first() ? color(Up) : color(Down));
    QPainterPath area = path;
    area.lineTo(r.right(), r.bottom());
    area.lineTo(r.left(), r.bottom());
    area.closeSubpath();
    p.fillPath(area, easedFill(c, r.top(), r.bottom(), 0.22));
    p.setPen(QPen(c, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
}

// ── PriceChart ───────────────────────────────────────────────────────────────

PriceChart::PriceChart(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumHeight(180);
}

void PriceChart::setSeries(const QVector<qint64>& t, const QVector<double>& c, const QVector<double>& o,
                           const QVector<double>& h, const QVector<double>& l) {
    t_ = t;
    c_ = c;
    o_ = o.size() == c.size() ? o : QVector<double>();
    h_ = h.size() == c.size() ? h : QVector<double>();
    l_ = l.size() == c.size() ? l : QVector<double>();
    msg_.clear();
    hover_ = -1;
    update();
}

void PriceChart::setMode(Mode m) {
    mode_ = m;
    update();
}

void PriceChart::setOverlays(const QVector<Overlay>& o) {
    overlays_ = o;
    update();
}

void PriceChart::setRefLine(double v, const QString& name) {
    ref_ = v;
    refName_ = name;
    update();
}

void PriceChart::setMarkers(const QVector<Marker>& m) {
    markers_ = m;
    update();
}

void PriceChart::setLineColor(const QColor& c) {
    line_ = c;
    update();
}

void PriceChart::setMessage(const QString& m) {
    msg_ = m;
    update();
}

void PriceChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int n = c_.size();
    if (!msg_.isEmpty() || n < 2) {
        p.setPen(color(TextDim));
        p.setFont(small(-1));
        p.drawText(rect(), Qt::AlignCenter, msg_.isEmpty() ? QStringLiteral("No data") : msg_);
        return;
    }
    const bool candles = mode_ == Candles && !o_.isEmpty() && !h_.isEmpty() && !l_.isEmpty();
    double lo = std::numeric_limits<double>::max(), hi = std::numeric_limits<double>::lowest();
    auto take = [&](double v) {
        if (std::isfinite(v) && v != 0) {
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    };
    for (int i = 0; i < n; ++i) {
        take(c_[i]);
        if (candles) {
            take(h_[i]);
            take(l_[i]);
        }
    }
    for (const auto& ov : overlays_)
        for (double v : ov.values)
            take(v);
    if (std::isfinite(ref_))
        take(ref_);
    if (hi <= lo)
        hi = lo + 1;
    const double pad = (hi - lo) * 0.06;
    lo -= pad;
    hi += pad;

    const QFont axisFont = small(-2);
    const QFontMetrics fm(axisFont);
    const auto fmtY = yFmt_ ? yFmt_ : std::function<QString(double)>(defaultFmt);
    const int axisW = std::max(fm.horizontalAdvance(fmtY(hi)), fm.horizontalAdvance(fmtY(lo))) + 12;
    plot_ = QRectF(2, 8, width() - axisW - 4, height() - fm.height() - 14);
    const QRectF& r = plot_;
    auto X = [&](int i) { return r.left() + (n == 1 ? 0 : r.width() * i / double(n - 1)); };
    auto Y = [&](double v) { return r.bottom() - (v - lo) / (hi - lo) * r.height(); };

    // Grid and value axis.
    p.setFont(axisFont);
    for (int g = 0; g <= 4; ++g) {
        const double v = lo + (hi - lo) * g / 4.0;
        const double y = Y(v);
        p.setPen(QPen(color(RowBorder), 1));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(color(TextDim));
        p.drawText(QRectF(r.right() + 6, y - fm.height() / 2.0, axisW, fm.height()), Qt::AlignLeft | Qt::AlignVCenter, fmtY(v));
    }
    // Time axis: five labels by position (gaps such as nights and weekends close up).
    p.setPen(color(TextDim));
    for (int k = 0; k < 5; ++k) {
        const int i = std::clamp(int(std::round((n - 1) * k / 4.0)), 0, n - 1);
        if (i >= t_.size())
            continue;
        const QString s = QDateTime::fromSecsSinceEpoch(t_[i]).toString(timeFmt_);
        const int w = fm.horizontalAdvance(s);
        double x = X(i) - w / 2.0;
        x = std::clamp(x, r.left(), r.right() - w);
        p.drawText(QPointF(x, r.bottom() + fm.ascent() + 6), s);
    }

    const QColor main = line_.isValid() ? line_ : (c_.last() >= c_.first() ? color(Up) : color(Down));
    if (std::isfinite(ref_)) {
        p.setPen(QPen(color(TextDim), 1, Qt::DashLine));
        p.drawLine(QPointF(r.left(), Y(ref_)), QPointF(r.right(), Y(ref_)));
    }
    if (candles) {
        const double w = std::max(1.0, r.width() / n * 0.62);
        for (int i = 0; i < n; ++i) {
            if (!(o_[i] > 0 && h_[i] > 0 && l_[i] > 0 && c_[i] > 0))
                continue;
            const bool up = c_[i] >= o_[i];
            const QColor col = up ? color(Up) : color(Down);
            p.setPen(QPen(col, 1));
            p.drawLine(QPointF(X(i), Y(h_[i])), QPointF(X(i), Y(l_[i])));
            QRectF body(X(i) - w / 2, Y(std::max(o_[i], c_[i])), w, std::max(1.0, std::abs(Y(o_[i]) - Y(c_[i]))));
            p.fillRect(body, col);
        }
    } else {
        QPainterPath path;
        for (int i = 0; i < n; ++i) {
            const QPointF pt(X(i), Y(c_[i]));
            if (i == 0)
                path.moveTo(pt);
            else
                path.lineTo(pt);
        }
        QPainterPath area = path;
        area.lineTo(X(n - 1), r.bottom());
        area.lineTo(X(0), r.bottom());
        area.closeSubpath();
        p.fillPath(area, easedFill(main, Y(hi), r.bottom(), 0.24));
        p.setPen(QPen(main, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
    for (const auto& ov : overlays_) {
        QPainterPath path;
        bool started = false;
        for (int i = 0; i < n && i < ov.values.size(); ++i) {
            if (!std::isfinite(ov.values[i])) {
                started = false;
                continue;
            }
            const QPointF pt(X(i), Y(ov.values[i]));
            if (!started)
                path.moveTo(pt);
            else
                path.lineTo(pt);
            started = true;
        }
        p.setPen(QPen(ov.color, 1.3, ov.dashed ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
    // Event markers sit on the time axis.
    p.setFont(small(-2, QFont::DemiBold));
    for (const auto& m : markers_) {
        if (m.index < 0 || m.index >= n)
            continue;
        const QPointF c(X(m.index), r.bottom() - 9);
        p.setPen(Qt::NoPen);
        p.setBrush(color(FillOn));
        p.drawEllipse(c, 7.5, 7.5);
        p.setPen(color(Text));
        p.drawText(QRectF(c.x() - 8, c.y() - 8, 16, 16), Qt::AlignCenter, m.letter);
    }
    // Hover read-out.
    if (hover_ >= 0 && hover_ < n) {
        const double x = X(hover_);
        p.setPen(QPen(color(TextDim), 1));
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        p.setPen(Qt::NoPen);
        p.setBrush(main);
        p.drawEllipse(QPointF(x, Y(c_[hover_])), 3.5, 3.5);
        QStringList lines;
        const QString when = hover_ < t_.size() ? QDateTime::fromSecsSinceEpoch(t_[hover_]).toString(timeFmt_.contains("HH") ? "d MMM, HH:mm" : "d MMM yyyy") : QString();
        lines << when << QString("%1  %2").arg(name_, fmtY(c_[hover_]));
        if (candles)
            lines << QString("O %1  H %2  L %3").arg(fmtY(o_[hover_]), fmtY(h_[hover_]), fmtY(l_[hover_]));
        for (const auto& ov : overlays_)
            if (hover_ < ov.values.size() && std::isfinite(ov.values[hover_]))
                lines << QString("%1  %2").arg(ov.name, fmtY(ov.values[hover_]));
        for (const auto& m : markers_)
            if (m.index == hover_ && !m.tip.isEmpty())
                lines << m.tip;
        const QFont bf = small(-1);
        const QFontMetrics bm(bf);
        int bw = 0;
        for (const auto& s : lines)
            bw = std::max(bw, bm.horizontalAdvance(s));
        const QRectF box(std::min(x + 10, r.right() - bw - 18), r.top() + 2, bw + 16, lines.size() * bm.height() + 10);
        p.setBrush(color(theme::Panel));
        p.setPen(QPen(color(CardBorder), 1));
        p.drawRoundedRect(box, 6, 6);
        p.setFont(bf);
        for (int i = 0; i < lines.size(); ++i) {
            p.setPen(i == 0 ? color(TextDim) : color(Text));
            p.drawText(QPointF(box.left() + 8, box.top() + 5 + bm.ascent() + i * bm.height()), lines[i]);
        }
    }
}

void PriceChart::mouseMoveEvent(QMouseEvent* e) {
    const int n = c_.size();
    if (n < 2 || plot_.width() <= 0)
        return;
    const double f = (e->position().x() - plot_.left()) / plot_.width();
    const int i = std::clamp(int(std::round(f * (n - 1))), 0, n - 1);
    if (i != hover_) {
        hover_ = i;
        update();
    }
}

void PriceChart::leaveEvent(QEvent*) {
    hover_ = -1;
    update();
}

// ── Donut ────────────────────────────────────────────────────────────────────

Donut::Donut(QWidget* parent) : QWidget(parent) { setMinimumSize(120, 120); }

void Donut::setSlices(const QVector<Slice>& s, const QString& top, const QString& bottom) {
    s_ = s;
    top_ = top;
    bottom_ = bottom;
    update();
}

void Donut::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double side = std::min(width(), height()) - 4;
    const double thick = side * 0.16;
    const QRectF r((width() - side) / 2 + thick / 2, (height() - side) / 2 + thick / 2, side - thick, side - thick);
    double total = 0;
    for (const auto& s : s_)
        total += std::max(0.0, s.value);
    if (total <= 0) {
        p.setPen(QPen(color(Input), thick, Qt::SolidLine, Qt::FlatCap));
        p.drawEllipse(r);
    } else {
        double start = 90;
        for (const auto& s : s_) {
            const double span = std::max(0.0, s.value) / total * 360.0;
            if (span <= 0)
                continue;
            p.setPen(QPen(s.color, thick, Qt::SolidLine, Qt::FlatCap));
            const double gap = s_.size() > 1 ? std::min(1.6, span / 3) : 0;
            p.drawArc(r, int((start - gap / 2) * 16), int(-(span - gap) * 16));
            start -= span;
        }
    }
    p.setPen(color(Text));
    p.setFont(uiFont(baseFontPx() + 2, QFont::DemiBold));
    const QRectF c = r.adjusted(thick, thick, -thick, -thick);
    p.drawText(QRectF(c.left(), c.center().y() - 18, c.width(), 20), Qt::AlignCenter, top_);
    p.setPen(color(TextDim));
    p.setFont(small(-2));
    p.drawText(QRectF(c.left(), c.center().y() + 2, c.width(), 16), Qt::AlignCenter, bottom_);
}

// ── BarList ──────────────────────────────────────────────────────────────────

BarList::BarList(QWidget* parent) : QWidget(parent) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }

void BarList::setRows(const QVector<BarRow>& rows) {
    rows_ = rows;
    updateGeometry();
    update();
}

QSize BarList::sizeHint() const { return {220, std::max(1, int(rows_.size())) * 22}; }

void BarList::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QFont f = small(-1);
    const QFontMetrics fm(f);
    p.setFont(f);
    int labelW = 0, textW = 0;
    double maxAbs = 0;
    for (const auto& r : rows_) {
        labelW = std::max(labelW, fm.horizontalAdvance(r.label));
        textW = std::max(textW, fm.horizontalAdvance(minusSign(r.text)));
        maxAbs = std::max(maxAbs, std::abs(r.value));
    }
    labelW += 10;
    textW += 10;
    const double x0 = labelW, x1 = width() - textW;
    const double mid = (x0 + x1) / 2, half = (x1 - x0) / 2 - 2;
    p.setPen(QPen(color(Border), 1));
    p.drawLine(QPointF(mid, 0), QPointF(mid, height()));
    for (int i = 0; i < rows_.size(); ++i) {
        const auto& r = rows_[i];
        const double y = i * 22;
        p.setPen(color(Text));
        p.drawText(QRectF(0, y, labelW, 22), Qt::AlignLeft | Qt::AlignVCenter, r.label);
        const double w = maxAbs > 0 ? std::abs(r.value) / maxAbs * half : 0;
        const QColor c = r.value >= 0 ? color(Up) : color(Down);
        const QRectF bar(r.value >= 0 ? mid : mid - w, y + 6, std::max(1.0, w), 10);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(bar, 2, 2);
        p.setPen(r.value > 0 ? color(Up) : r.value < 0 ? color(Down) : color(TextDim));
        p.drawText(QRectF(x1, y, textW, 22), Qt::AlignRight | Qt::AlignVCenter, minusSign(r.text));
    }
}

// ── Treemap ──────────────────────────────────────────────────────────────────

Treemap::Treemap(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumHeight(150);
}

void Treemap::setItems(const QVector<TreeItem>& items) {
    items_ = items;
    std::sort(items_.begin(), items_.end(), [](const TreeItem& a, const TreeItem& b) { return a.weight > b.weight; });
    layoutTiles();
    update();
}

void Treemap::resizeEvent(QResizeEvent*) { layoutTiles(); }

void Treemap::layoutTiles() {
    const int n = items_.size();
    rects_ = QVector<QRectF>(n);
    if (n == 0 || width() <= 0 || height() <= 0)
        return;
    double total = 0;
    for (const auto& it : items_)
        total += std::max(1e-9, it.weight);
    QRectF r(0, 0, width(), height());
    QVector<double> a(n);
    for (int i = 0; i < n; ++i)
        a[i] = std::max(1e-9, items_[i].weight) / total * r.width() * r.height();
    auto worst = [&](int from, int to, double sum, double side) {
        double w = 0;
        for (int k = from; k < to; ++k)
            w = std::max(w, std::max(side * side * a[k] / (sum * sum), sum * sum / (side * side * a[k])));
        return w;
    };
    int i = 0;
    while (i < n) {
        const double side = std::min(r.width(), r.height());
        int j = i;
        double sum = 0, best = std::numeric_limits<double>::max();
        while (j < n) {
            const double s = sum + a[j];
            const double w = worst(i, j + 1, s, side);
            if (j > i && w > best)
                break;
            best = w;
            sum = s;
            ++j;
        }
        const double thick = sum / side;
        double pos = 0;
        for (int k = i; k < j; ++k) {
            const double len = a[k] / thick;
            if (r.width() >= r.height())
                rects_[k] = QRectF(r.left(), r.top() + pos, thick, len);
            else
                rects_[k] = QRectF(r.left() + pos, r.top(), len, thick);
            pos += len;
        }
        if (r.width() >= r.height())
            r.setLeft(r.left() + thick);
        else
            r.setTop(r.top() + thick);
        i = j;
    }
}

void Treemap::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QFont lf = small(-1, QFont::DemiBold), vf = small(-2);
    for (int i = 0; i < items_.size() && i < rects_.size(); ++i) {
        const QRectF t = rects_[i].adjusted(1.5, 1.5, -1.5, -1.5);
        if (t.width() < 2 || t.height() < 2)
            continue;
        p.setPen(Qt::NoPen);
        p.setBrush(color(Input));
        p.drawRoundedRect(t, 6, 6);
        p.setBrush(heat(items_[i].change));
        p.drawRoundedRect(t, 6, 6);
        const double shown = std::round(items_[i].change * 10) / 10;
        const QString pct = shown == 0 ? QStringLiteral("0.0%")
                                       : minusSign((shown > 0 ? "+" : "") + QString::number(shown, 'f', 1) + "%");
        if (t.width() > 44 && t.height() > 30) {
            p.setPen(color(Text));
            p.setFont(lf);
            p.drawText(t.adjusted(7, 5, -5, -5), Qt::AlignLeft | Qt::AlignTop,
                       QFontMetrics(lf).elidedText(items_[i].label, Qt::ElideRight, int(t.width() - 12)));
            p.setFont(vf);
            p.drawText(t.adjusted(7, 5, -5, -6), Qt::AlignLeft | Qt::AlignBottom, pct);
        } else if (t.width() > 30 && t.height() > 16) {
            p.setPen(color(Text));
            p.setFont(vf);
            p.drawText(t, Qt::AlignCenter, pct);
        }
    }
}

void Treemap::mousePressEvent(QMouseEvent* e) {
    for (int i = 0; i < rects_.size(); ++i)
        if (rects_[i].contains(e->position()))
            emit activated(items_[i].id);
}

void Treemap::mouseMoveEvent(QMouseEvent* e) {
    for (int i = 0; i < rects_.size(); ++i)
        if (rects_[i].contains(e->position())) {
            setToolTip(QString("%1 %2%3%").arg(items_[i].label, items_[i].change > 0 ? "+" : "").arg(items_[i].change, 0, 'f', 2));
            return;
        }
    setToolTip({});
}

// ── Matrix ───────────────────────────────────────────────────────────────────

Matrix::Matrix(QWidget* parent) : QWidget(parent) {}

void Matrix::setData(const QStringList& labels, const QVector<QVector<double>>& v) {
    labels_ = labels;
    v_ = v;
    updateGeometry();
    update();
}

QSize Matrix::sizeHint() const {
    const int n = labels_.size();
    return {58 + n * 44, 22 + n * 24};
}

void Matrix::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int n = labels_.size();
    if (n == 0)
        return;
    const double lw = 58, th = 22;
    const double cw = (width() - lw) / n, ch = std::min(24.0, (height() - th) / n);
    const QFont f = small(-2);
    p.setFont(f);
    for (int j = 0; j < n; ++j) {
        p.setPen(color(TextDim));
        p.drawText(QRectF(lw + j * cw, 0, cw, th), Qt::AlignCenter, QFontMetrics(f).elidedText(labels_[j], Qt::ElideRight, int(cw - 2)));
    }
    for (int i = 0; i < n; ++i) {
        p.setPen(color(TextDim));
        p.drawText(QRectF(0, th + i * ch, lw - 6, ch), Qt::AlignRight | Qt::AlignVCenter, labels_[i]);
        for (int j = 0; j < n; ++j) {
            const double v = i < v_.size() && j < v_[i].size() ? v_[i][j] : 0;
            const QRectF c(lw + j * cw + 1, th + i * ch + 1, cw - 2, ch - 2);
            QColor fill = i == j ? color(Input) : (v >= 0 ? color(Accent) : color(Down));
            if (i != j)
                fill.setAlphaF(0.10 + 0.70 * std::min(1.0, std::abs(v)));
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(c, 3, 3);
            p.setPen(i == j ? color(TextDim) : color(Text));
            p.drawText(c, Qt::AlignCenter, minusSign(QString::number(v, 'f', 2)));
        }
    }
}

// ── RangeBar ─────────────────────────────────────────────────────────────────

RangeBar::RangeBar(QWidget* parent) : QWidget(parent) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }

void RangeBar::set(double low, double high, double value, const QString& lt, const QString& ht) {
    lo_ = low;
    hi_ = high;
    v_ = value;
    lt_ = lt;
    ht_ = ht;
    update();
}

void RangeBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF track(5, 5, width() - 10, 3);
    p.setPen(Qt::NoPen);
    p.setBrush(color(Input));
    p.drawRoundedRect(track, 1.5, 1.5);
    if (hi_ > lo_) {
        const double f = std::clamp((v_ - lo_) / (hi_ - lo_), 0.0, 1.0);
        QRectF fill = track;
        fill.setWidth(track.width() * f);
        p.setBrush(alpha(Accent, 0.55));
        p.drawRoundedRect(fill, 1.5, 1.5);
        p.setBrush(color(Text));
        p.drawEllipse(QPointF(track.left() + track.width() * f, track.center().y()), 4.5, 4.5);
    }
    p.setFont(small(-2));
    p.setPen(color(TextDim));
    p.drawText(QRectF(0, 12, width() / 2.0, 14), Qt::AlignLeft | Qt::AlignVCenter, lt_);
    p.drawText(QRectF(width() / 2.0, 12, width() / 2.0, 14), Qt::AlignRight | Qt::AlignVCenter, ht_);
}

// ── StackBar ─────────────────────────────────────────────────────────────────

StackBar::StackBar(QWidget* parent) : QWidget(parent) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }

void StackBar::setSegments(const QVector<Slice>& s, bool legend) {
    s_ = s;
    legend_ = legend;
    updateGeometry();
    update();
}

QSize StackBar::sizeHint() const { return {200, legend_ ? 34 : 10}; }

void StackBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    double total = 0;
    for (const auto& s : s_)
        total += std::max(0.0, s.value);
    const QRectF bar(0, 1, width(), 8);
    QPainterPath clip;
    clip.addRoundedRect(bar, 4, 4);
    p.setClipPath(clip);
    p.fillRect(bar, color(Input));
    double x = 0;
    for (const auto& s : s_) {
        if (total <= 0)
            break;
        const double w = std::max(0.0, s.value) / total * bar.width();
        p.fillRect(QRectF(x, bar.top(), std::max(0.0, w - 1.5), bar.height()), s.color);
        x += w;
    }
    p.setClipping(false);
    if (!legend_)
        return;
    const QFont f = small(-2);
    const QFontMetrics fm(f);
    p.setFont(f);
    double lx = 0;
    for (const auto& s : s_) {
        const QString t = QString("%1 %2%").arg(s.label).arg(total > 0 ? s.value / total * 100 : 0, 0, 'f', 1);
        const int w = fm.horizontalAdvance(t) + 14;
        if (lx + w > width())
            break;
        p.setPen(Qt::NoPen);
        p.setBrush(s.color);
        p.drawEllipse(QPointF(lx + 4, 24), 3.5, 3.5);
        p.setPen(color(TextMid));
        p.drawText(QPointF(lx + 11, 24 + fm.ascent() / 2.0 - 1), t);
        lx += w + 10;
    }
}

// ── ColumnChart ──────────────────────────────────────────────────────────────

ColumnChart::ColumnChart(QWidget* parent) : QWidget(parent) { setMinimumHeight(150); }

void ColumnChart::setData(const QStringList& cats, const QVector<QVector<double>>& s, const QVector<QColor>& colors,
                          std::function<QString(double)> f) {
    cats_ = cats;
    s_ = s;
    colors_ = colors;
    fmt_ = std::move(f);
    msg_.clear();
    update();
}

void ColumnChart::setMessage(const QString& m) {
    msg_ = m;
    update();
}

void ColumnChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!msg_.isEmpty() || cats_.isEmpty() || s_.isEmpty()) {
        p.setPen(color(TextDim));
        p.setFont(small(-1));
        p.drawText(rect(), Qt::AlignCenter, msg_.isEmpty() ? QStringLiteral("No data") : msg_);
        return;
    }
    double lo = 0, hi = 0;
    for (const auto& series : s_)
        for (double v : series)
            if (std::isfinite(v)) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
    if (hi <= lo)
        hi = lo + 1;
    hi *= 1.08;
    const QFont f = small(-2);
    const QFontMetrics fm(f);
    p.setFont(f);
    const auto fmtY = fmt_ ? fmt_ : std::function<QString(double)>(defaultFmt);
    const int axisW = std::max(fm.horizontalAdvance(fmtY(hi)), fm.horizontalAdvance(fmtY(lo))) + 10;
    const QRectF r(0, 4, width() - axisW, height() - fm.height() - 10);
    auto Y = [&](double v) { return r.bottom() - (v - lo) / (hi - lo) * r.height(); };
    for (int g = 0; g <= 3; ++g) {
        const double v = lo + (hi - lo) * g / 3.0;
        p.setPen(QPen(color(RowBorder), 1));
        p.drawLine(QPointF(r.left(), Y(v)), QPointF(r.right(), Y(v)));
        p.setPen(color(TextDim));
        p.drawText(QRectF(r.right() + 6, Y(v) - fm.height() / 2.0, axisW, fm.height()), Qt::AlignLeft | Qt::AlignVCenter, fmtY(v));
    }
    const int n = cats_.size(), m = s_.size();
    const double groupW = r.width() / n;
    const double barW = std::min(18.0, groupW * 0.7 / m);
    for (int i = 0; i < n; ++i) {
        const double gx = r.left() + groupW * i + (groupW - barW * m - 2 * (m - 1)) / 2;
        for (int k = 0; k < m; ++k) {
            if (i >= s_[k].size() || !std::isfinite(s_[k][i]))
                continue;
            const double v = s_[k][i];
            const QRectF b(gx + k * (barW + 2), std::min(Y(v), Y(0)), barW, std::max(1.0, std::abs(Y(v) - Y(0))));
            p.setPen(Qt::NoPen);
            p.setBrush(k < colors_.size() ? colors_[k] : category(k));
            p.drawRoundedRect(b, 2, 2);
        }
        p.setPen(color(TextDim));
        p.drawText(QRectF(r.left() + groupW * i, r.bottom() + 4, groupW, fm.height() + 2), Qt::AlignCenter, cats_[i]);
    }
}

} // namespace tickora::ui::kit
