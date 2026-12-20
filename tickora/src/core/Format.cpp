// Tickora — AGPL-3.0
#include "core/Format.h"

#include "core/AppSettings.h"
#include "core/Theme.h"

#include <cmath>

namespace tickora::fmt {

Style style() {
    return AppSettings::instance().str(keys::kNumberFormat, "indian") == "western" ? Style::Western : Style::Indian;
}

static QString groupDigits(const QString& digits, Style s) {
    if (digits.size() <= 3)
        return digits;
    QString out;
    if (s == Style::Western) {
        int first = digits.size() % 3;
        if (first)
            out = digits.left(first);
        for (int i = first; i < digits.size(); i += 3) {
            if (!out.isEmpty())
                out += ',';
            out += digits.mid(i, 3);
        }
        return out;
    }
    // Indian: last three, then groups of two.
    QString head = digits.left(digits.size() - 3);
    const QString tail = digits.right(3);
    QStringList parts;
    while (head.size() > 2) {
        parts.prepend(head.right(2));
        head.chop(2);
    }
    if (!head.isEmpty())
        parts.prepend(head);
    return parts.join(',') + ',' + tail;
}

QString number(double v, int decimals) {
    if (std::isnan(v) || std::isinf(v))
        return QStringLiteral("—");
    const bool neg = v < 0;
    QString s = QString::number(std::fabs(v), 'f', decimals);
    QString intPart = s, frac;
    const int dot = s.indexOf('.');
    if (dot >= 0) {
        intPart = s.left(dot);
        frac = s.mid(dot);
    }
    return (neg ? "-" : "") + groupDigits(intPart, style()) + frac;
}

QString compact(double v) {
    const double a = std::fabs(v);
    const QString sign = v < 0 ? "-" : "";
    if (style() == Style::Indian) {
        if (a >= 1e7)
            return sign + QString::number(a / 1e7, 'f', 2) + " Cr";
        if (a >= 1e5)
            return sign + QString::number(a / 1e5, 'f', 2) + " L";
    } else {
        if (a >= 1e12)
            return sign + QString::number(a / 1e12, 'f', 2) + " T";
        if (a >= 1e9)
            return sign + QString::number(a / 1e9, 'f', 2) + " B";
        if (a >= 1e6)
            return sign + QString::number(a / 1e6, 'f', 2) + " M";
    }
    return number(v, a >= 1000 ? 0 : 2);
}

QString currencySymbol(const QString& code) {
    const QString c = code.toUpper();
    if (c == "INR")
        return QStringLiteral("₹");
    if (c == "USD")
        return QStringLiteral("$");
    if (c == "EUR")
        return QStringLiteral("€");
    if (c == "GBP" || c == "GBp")
        return QStringLiteral("£");
    if (c == "JPY")
        return QStringLiteral("¥");
    return c.isEmpty() ? QString() : c + ' ';
}

QString money(double v, const QString& currency, int decimals) {
    return currencySymbol(currency) + number(v, decimals);
}

QString signedNumber(double v, int decimals) { return (v > 0 ? "+" : "") + number(v, decimals); }

QString percent(double v, int decimals, bool withSign) {
    if (std::isnan(v) || std::isinf(v))
        return QStringLiteral("—");
    return (withSign && v > 0 ? "+" : "") + QString::number(v, 'f', decimals) + "%";
}

QColor changeColor(double v) {
    if (v > 0)
        return theme::color(theme::Up);
    if (v < 0)
        return theme::color(theme::Down);
    return theme::color(theme::TextDim);
}

} // namespace tickora::fmt
