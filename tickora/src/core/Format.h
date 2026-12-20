// Tickora — AGPL-3.0. Number formatting (lakh/crore or million/billion).
#pragma once
#include <QColor>
#include <QString>

namespace tickora::fmt {

enum class Style { Indian, Western };
Style style();

/// 1234567.8 -> "12,34,567.80" (Indian) or "1,234,567.80" (Western)
QString number(double v, int decimals = 2);
/// Compact: 12.3 L / 4.5 Cr, or 1.2 M / 3.4 B
QString compact(double v);
QString money(double v, const QString& currency = QString(), int decimals = 2);
QString signedNumber(double v, int decimals = 2);
QString percent(double v, int decimals = 2, bool withSign = true);
QString currencySymbol(const QString& code);
QColor changeColor(double v);

} // namespace tickora::fmt
