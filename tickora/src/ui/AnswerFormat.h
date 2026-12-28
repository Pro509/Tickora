// Tickora — AGPL-3.0
#pragma once
#include <QColor>
#include <QString>

class QTextDocument;

namespace tickora::ui {

/// Typography for AI answers: hangs an opening quote mark in the margin and gives inline code a
/// highlight that reaches slightly past the text.
void polishAnswer(QTextDocument& d, const QString& family, int px, const QColor& codeBg, const QColor& codeFg);

} // namespace tickora::ui
