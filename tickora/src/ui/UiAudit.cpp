// Tickora — AGPL-3.0
#include "ui/UiAudit.h"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>

namespace tickora::ui {

static QString describe(const QWidget* w) {
    if (auto* b = qobject_cast<const QAbstractButton*>(w))
        return QString("button \"%1\"").arg(b->text());
    if (auto* l = qobject_cast<const QLabel*>(w))
        return QString("label \"%1\"").arg(l->text().left(40));
    return QString("%1 %2").arg(w->metaObject()->className(), w->objectName());
}

QStringList auditPage(QWidget* root, const QString& page) {
    QStringList out;
    const auto widgets = root->findChildren<QWidget*>();
    for (QWidget* w : widgets) {
        if (!w->isVisible())
            continue;
        if (auto* sa = qobject_cast<QAbstractScrollArea*>(w)) {
            if (sa->horizontalScrollBar()->isVisible())
                out << QString("%1: scrolls sideways: %2").arg(page, describe(w));
            if (auto* s = qobject_cast<QScrollArea*>(w); s && s->widget() &&
                s->widget()->minimumSizeHint().width() > s->viewport()->width() + 1)
                out << QString("%1: content is %2px wide but only %3px fit (cut off on the right)")
                           .arg(page)
                           .arg(s->widget()->minimumSizeHint().width())
                           .arg(s->viewport()->width());
        }
        if (auto* b = qobject_cast<QPushButton*>(w)) {
            if (b->width() + 1 < b->sizeHint().width())
                out << QString("%1: %2 text does not fit (%3px of %4px)")
                           .arg(page, describe(b))
                           .arg(b->width())
                           .arg(b->sizeHint().width());
            if (b->focusPolicy() == Qt::NoFocus)
                out << QString("%1: %2 cannot get keyboard focus").arg(page, describe(b));
        }
        const QFont f = w->font();
        if (f.pixelSize() > 0 && f.pixelSize() < 11 && !qobject_cast<QScrollBar*>(w))
            out << QString("%1: %2 uses %3px text (minimum is 11px)").arg(page, describe(w)).arg(f.pixelSize());
        if (f.weight() < QFont::Normal)
            out << QString("%1: %2 uses a thin font weight").arg(page, describe(w));
    }
    out.removeDuplicates();
    return out;
}

} // namespace tickora::ui
