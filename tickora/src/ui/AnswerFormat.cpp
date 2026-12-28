// Tickora — AGPL-3.0
#include "ui/AnswerFormat.h"

#include <QFontMetricsF>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

namespace tickora::ui {

// Typography for AI answers:
// - a paragraph that opens with a quote mark hangs the mark in the margin, so the text edge stays straight;
// - inline `code` gets a highlight that reaches a little past the text on both sides.
void polishAnswer(QTextDocument& d, const QString& family, int px, const QColor& codeBg, const QColor& codeFg) {
    QFont f(family);
    f.setPixelSize(px);
    const QFontMetricsF fm(f);
    static const QString opens = QStringLiteral("\"'“‘«„");
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (!t.isEmpty() && opens.contains(t.at(0))) {
            QTextCursor c(b);
            QTextBlockFormat bf = b.blockFormat();
            bf.setTextIndent(-fm.horizontalAdvance(t.at(0)));
            c.setBlockFormat(bf);
        }
    }
    // Collect code fragments first, then edit from the end so positions stay valid.
    QVector<QPair<int, int>> code;
    for (QTextBlock b = d.begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            if (fr.isValid() && fr.charFormat().fontFixedPitch() && !b.blockFormat().nonBreakableLines())
                code.push_back({fr.position(), fr.length()});
        }
    for (int i = code.size() - 1; i >= 0; --i) {
        QTextCursor c(&d);
        c.setPosition(code[i].first);
        c.setPosition(code[i].first + code[i].second, QTextCursor::KeepAnchor);
        QTextCharFormat cf = c.charFormat();
        cf.setBackground(codeBg);
        cf.setForeground(codeFg);
        const QString text = c.selectedText();
        c.insertText(QString(QChar(0x00A0)) + text + QChar(0x00A0), cf); // no-break spaces carry the highlight past the text (never collapsed)
    }
}

} // namespace tickora::ui
