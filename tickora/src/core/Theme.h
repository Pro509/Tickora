// Tickora — AGPL-3.0. Dark terminal look (and a light variant).
#pragma once
#include <QColor>
#include <QString>

class QApplication;

namespace tickora::theme {

enum Role { Bg, Panel, PanelHead, Border, RowBorder, Text, TextMid, TextDim, Accent, AccentText, AccentBg, Up, Down, Input };

QColor color(Role r);
QString hex(Role r);
bool isDark();
int baseFontPx();
QString monoFamily();

void apply(QApplication& app);
QString styleSheet();

} // namespace tickora::theme
