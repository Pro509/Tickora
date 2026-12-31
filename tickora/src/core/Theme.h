// Tickora — AGPL-3.0. Apple-style look: macOS dark appearance (and a light variant),
// system font with tabular figures, rounded cards, blue accent, green up / red down.
#pragma once
#include <QColor>
#include <QFont>
#include <QString>

class QApplication;

namespace tickora::theme {

enum Role {
    Bg,           // content area behind the cards
    Panel,        // card background
    PanelHead,    // toolbar background
    Border,       // hairline between areas (alpha)
    RowBorder,    // hairline between table rows (alpha)
    Text,
    TextMid,
    TextDim,
    Accent,       // links, icons, focus ring
    AccentText,   // text on a filled accent button
    AccentBg,     // selected row / sidebar item (alpha)
    Up,
    Down,
    Input,        // control fill: search fields, segmented controls, tinted buttons (alpha)
    Sidebar,
    AccentStrong, // filled (prominent) button
    FillOn,       // selected segment
    CardBorder    // card outline (alpha)
};

QColor color(Role r);
/// "#rrggbb", or "#aarrggbb" for colours with alpha (stylesheets and rich text read both).
QString hex(Role r);
QString hex(const QColor& c);
/// The same colour with a different alpha (0–1): keeps the colour's hue.
QColor alpha(Role r, double a);
bool isDark();
int baseFontPx();
/// UI font: the system font (SF Pro on macOS) with tabular figures and slashed zeros.
QFont uiFont(int px = 0, int weight = QFont::Normal);
QString uiFamily();
QString monoFamily();

void apply(QApplication& app);
QString styleSheet();

} // namespace tickora::theme
