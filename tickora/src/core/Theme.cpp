// Tickora — AGPL-3.0
#include "core/Theme.h"

#include "core/AppSettings.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QPalette>
#include <algorithm>

namespace tickora::theme {

bool isDark() { return AppSettings::instance().str(keys::kTheme, "dark") != "light"; }

namespace {
struct Swatch {
    const char* hex;
    double a;
};
// Greys keep one cool tint (hue 240°); accent shades share hue 211°, up 129°, down 3° (light: same hue
// families at a darker lightness so text passes contrast on white).
const Swatch kDark[] = {
    {"#141416", 1},   // Bg
    {"#1c1c1f", 1},   // Panel (card)
    {"#18181b", 1},   // PanelHead (toolbar)
    {"#ffffff", .08}, // Border
    {"#ffffff", .05}, // RowBorder
    {"#f5f5f7", 1},   // Text
    {"#a1a1a8", 1},   // TextMid
    {"#8e8e95", 1},   // TextDim
    {"#409cff", 1},   // Accent
    {"#ffffff", 1},   // AccentText
    {"#409cff", .24}, // AccentBg
    {"#32d74b", 1},   // Up
    {"#ff6961", 1},   // Down
    {"#76767f", .24}, // Input
    {"#1b1b1e", 1},   // Sidebar
    {"#0a80ff", 1},   // AccentStrong
    {"#636369", 1},   // FillOn
    {"#ffffff", .07}, // CardBorder
};
const Swatch kLight[] = {
    {"#f5f5f7", 1},   // Bg
    {"#ffffff", 1},   // Panel
    {"#fafafc", 1},   // PanelHead
    {"#000000", .10}, // Border
    {"#000000", .06}, // RowBorder
    {"#1d1d1f", 1},   // Text
    {"#5c5c61", 1},   // TextMid
    {"#6e6e73", 1},   // TextDim
    {"#006ce0", 1},   // Accent
    {"#ffffff", 1},   // AccentText
    {"#006ce0", .14}, // AccentBg
    {"#248a33", 1},   // Up
    {"#d60b00", 1},   // Down
    {"#76767f", .14}, // Input
    {"#ebebef", 1},   // Sidebar
    {"#0067d6", 1},   // AccentStrong
    {"#ffffff", 1},   // FillOn
    {"#000000", .08}, // CardBorder
};
} // namespace

QColor color(Role r) {
    const Swatch& s = (isDark() ? kDark : kLight)[r];
    QColor c(s.hex);
    c.setAlphaF(s.a);
    return c;
}

QColor alpha(Role r, double a) {
    QColor c = color(r);
    c.setAlphaF(a);
    return c;
}

QString hex(const QColor& c) { return c.alpha() < 255 ? c.name(QColor::HexArgb) : c.name(); }
QString hex(Role r) { return hex(color(r)); }

int baseFontPx() {
    const QString s = AppSettings::instance().str(keys::kTextSize, "medium");
    if (s == "small")
        return 12;
    if (s == "large")
        return 15;
    return 13;
}

QString uiFamily() {
    static QString fam;
    if (fam.isEmpty()) {
        fam = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
        if (fam.isEmpty())
            fam = QApplication::font().family();
    }
    return fam;
}

QFont uiFont(int px, int weight) {
    QFont f = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    f.setPixelSize(px > 0 ? px : baseFontPx());
    f.setWeight(QFont::Weight(weight));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    f.setFeature(QFont::Tag("tnum"), 1); // tabular figures: columns of numbers line up
    f.setFeature(QFont::Tag("zero"), 1); // slashed zero: 0 never looks like O in symbols and codes
#endif
    return f;
}

QString monoFamily() {
    static QString fam;
    if (fam.isEmpty()) {
        const QStringList wanted = {"SF Mono", "JetBrains Mono", "Menlo", "Consolas", "DejaVu Sans Mono", "Monospace"};
        const auto families = QFontDatabase::families();
        for (const auto& w : wanted)
            if (families.contains(w)) {
                fam = w;
                break;
            }
        if (fam.isEmpty())
            fam = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    }
    return fam;
}

QString styleSheet() {
    const int b = baseFontPx();
    QString css = R"(
* { font-size: %B%px; color: %TEXT%; }
QMainWindow, QWidget#root, QStackedWidget, QScrollArea, QScrollArea > QWidget > QWidget, QDialog { background: %BG%; }
QWidget#sidebar { background: %SIDEBAR%; border-right: 1px solid %BORDER%; }
QWidget#toolbar { background: %HEAD%; border-bottom: 1px solid %BORDER%; }
QWidget#settingsNav { background: transparent; }
QLabel#tbTitle { font-size: %B1%px; font-weight: 600; }
QLabel#tbSub, QLabel#sub, QLabel.dim, QLabel#dim, QLabel#kbd { color: %DIM%; font-size: %BM2%px; }
QLabel#h1 { font-size: %B9%px; font-weight: 700; }
QLabel#mid { color: %MID%; }
QLabel#note { color: %DIM%; font-size: %BM1%px; }
QLabel#disclaimer { color: %DIM%; font-size: %BM2%px; }
QLabel#sectionHead { color: %DIM%; font-size: %BM2%px; font-weight: 600; }
QFrame#panel, QFrame#card { background: %PANEL%; border: 1px solid %CARDBORDER%; border-radius: 14px; }
QFrame#inset { background: %INPUT%; border: none; border-radius: 10px; }
QWidget#panelHead { background: transparent; }
QLabel#panelTitle, QLabel#cardTitle { font-size: %B%px; font-weight: 600; }
QLabel#panelMeta, QLabel#cardSub { color: %DIM%; font-size: %BM2%px; }
QLabel#cardLabel, QLabel#kpiLabel { color: %DIM%; font-size: %BM2%px; font-weight: 500; }
QLabel#kpiValue { font-size: %B7%px; font-weight: 600; }
QLabel#cardValue { font-size: %B3%px; font-weight: 600; }
QLabel#bigValue { font-size: %B13%px; font-weight: 600; }
QLabel#chip { background: %INPUT%; color: %MID%; border-radius: 6px; padding: 2px 7px; font-size: %BM2%px; font-weight: 500; }
QLabel#chipAccent { background: %ACCENTBG%; color: %ACCENT%; border-radius: 6px; padding: 2px 7px; font-size: %BM2%px; font-weight: 500; }
QLabel#chipUp { background: %UPBG%; color: %UP%; border-radius: 6px; padding: 2px 7px; font-size: %BM2%px; font-weight: 500; }
QLabel#chipDown { background: %DOWNBG%; color: %DOWN%; border-radius: 6px; padding: 2px 7px; font-size: %BM2%px; font-weight: 500; }
QLabel#avatar { background: %ACCENTBG%; color: %ACCENT%; border-radius: 22px; font-size: %B5%px; font-weight: 700; }
QPushButton#navItem { text-align: left; padding: 5px 9px; border: none; border-radius: 7px; background: transparent; color: %TEXT%; font-weight: 400; min-height: 20px; }
QPushButton#navItem:hover { background: %HOVER%; }
QPushButton#navItem:checked { background: %ACCENTBG%; }
QPushButton#navItem:focus { border: 2px solid %ACCENT%; padding: 3px 7px; }
QPushButton#watchItem { text-align: left; padding: 3px 9px; border: none; border-radius: 7px; background: transparent; font-size: %BM1%px; min-height: 18px; }
QPushButton#watchItem:hover { background: %HOVER%; }
QPushButton#watchItem:checked { background: %ACCENTBG%; }
QPushButton#watchItem:focus { border: 2px solid %ACCENT%; padding: 1px 7px; }
QPushButton { font-size: %B%px; font-weight: 500; border: none; background: %INPUT%; color: %TEXT%; padding: 5px 12px; min-height: 18px; border-radius: 7px; }
QPushButton:hover { background: %INPUTHOVER%; }
QPushButton:focus { border: 2px solid %ACCENT%; padding: 3px 10px; }
QPushButton:disabled { color: %DIM%; }
QPushButton[accent="true"] { background: %ACCENTSTRONG%; color: %ACCENTTEXT%; font-weight: 600; }
QPushButton[accent="true"]:focus { border: 2px solid %TEXT%; }
QPushButton[flat="true"] { background: transparent; color: %ACCENT%; padding: 4px 6px; font-weight: 500; }
QPushButton[flat="true"]:hover { background: %ACCENTBG%; }
QPushButton[flat="true"]:focus { border: 2px solid %ACCENT%; padding: 2px 4px; }
QPushButton#chipBtn { background: %INPUT%; color: %TEXT%; border-radius: 12px; padding: 4px 11px; font-size: %BM1%px; font-weight: 400; }
QPushButton#chipBtn:hover { background: %INPUTHOVER%; }
QPushButton#chipBtn:focus { border: 2px solid %ACCENT%; padding: 2px 9px; }
QPushButton#iconBtn { background: transparent; padding: 4px 6px; border-radius: 7px; }
QPushButton#iconBtn:hover { background: %INPUT%; }
QPushButton#iconBtn:focus { border: 2px solid %ACCENT%; padding: 2px 4px; }
QFrame#segFrame { background: %INPUT%; border: none; border-radius: 7px; }
QPushButton#seg { background: transparent; color: %MID%; border-radius: 5px; padding: 2px 9px; min-height: 18px; font-size: %BM1%px; font-weight: 500; }
QPushButton#seg:hover { color: %TEXT%; }
QPushButton#seg:checked { background: %FILLON%; color: %TEXT%; }
QPushButton#seg:focus { border: 2px solid %ACCENT%; padding: 0px 7px; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit { background: %INPUT%; border: 1px solid transparent; color: %TEXT%; padding: 5px 9px; border-radius: 7px; selection-background-color: %ACCENTSTRONG%; selection-color: %ACCENTTEXT%; }
QSpinBox:focus, QDoubleSpinBox:focus, QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid %ACCENT%; }
QLineEdit#search { padding-left: 4px; }
QPlainTextEdit#composer { background: transparent; border: none; padding: 2px; }
QFrame#composerFrame { background: %PANEL%; border: 1px solid %CARDBORDER%; border-radius: 14px; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView { background: %PANEL%; border: 1px solid %CARDBORDER%; selection-background-color: %ACCENTBG%; outline: 0; padding: 4px; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid %BORDERSTRONG%; background: %INPUT%; border-radius: 4px; }
QCheckBox::indicator:checked { background: %ACCENTSTRONG%; border-color: %ACCENTSTRONG%; }
QCheckBox::indicator:focus { border: 2px solid %ACCENT%; }
QTableWidget, QTableView, QListWidget, QTreeWidget { background: transparent; border: none; gridline-color: %ROW%; alternate-background-color: transparent; selection-background-color: %ACCENTBG%; selection-color: %TEXT%; outline: 0; }
QTableWidget::item, QTableView::item { padding: 5px 8px; border-bottom: 1px solid %ROW%; }
QListWidget::item { padding: 9px 10px; border-bottom: 1px solid %ROW%; }
QListWidget::item:selected { background: %ACCENTBG%; border-radius: 7px; }
QHeaderView { background: transparent; }
QHeaderView::section { background: transparent; color: %DIM%; font-size: %BM2%px; font-weight: 500; border: none; border-bottom: 1px solid %BORDER%; padding: 6px 8px; }
QTableWidget:focus, QTableView:focus, QListWidget:focus { border: 2px solid %ACCENTBG%; border-radius: 8px; }
QTableCornerButton::section { background: transparent; border: none; }
QTextBrowser { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 9px; margin: 2px; }
QScrollBar::handle:vertical { background: %SCROLL%; min-height: 30px; border-radius: 3px; }
QScrollBar:horizontal { background: transparent; height: 9px; margin: 2px; }
QScrollBar::handle:horizontal { background: %SCROLL%; min-width: 30px; border-radius: 3px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { width: 0; height: 0; background: transparent; }
QToolTip { background: %PANEL%; color: %TEXT%; border: 1px solid %CARDBORDER%; padding: 6px 8px; border-radius: 6px; }
QMenu { background: %PANEL%; border: 1px solid %CARDBORDER%; border-radius: 8px; padding: 4px; }
QMenu::item { padding: 5px 14px; border-radius: 5px; }
QMenu::item:selected { background: %ACCENTSTRONG%; color: %ACCENTTEXT%; }
QTabBar::tab { background: transparent; color: %MID%; padding: 4px 12px; border: none; border-radius: 6px; }
QTabBar::tab:selected { color: %TEXT%; background: %FILLON%; }
QProgressBar { border: none; background: %INPUT%; text-align: center; height: 6px; border-radius: 3px; }
QProgressBar::chunk { background: %ACCENTSTRONG%; border-radius: 3px; }
)";
    css.replace("%B%", QString::number(b))
        .replace("%BM1%", QString::number(b - 1))
        .replace("%BM2%", QString::number(std::max(11, b - 2)))
        .replace("%B1%", QString::number(b + 1))
        .replace("%B3%", QString::number(b + 3))
        .replace("%B5%", QString::number(b + 5))
        .replace("%B7%", QString::number(b + 7))
        .replace("%B9%", QString::number(b + 9))
        .replace("%B13%", QString::number(b + 13))
        .replace("%BG%", hex(Bg))
        .replace("%PANEL%", hex(Panel))
        .replace("%HEAD%", hex(PanelHead))
        .replace("%SIDEBAR%", hex(Sidebar))
        .replace("%BORDERSTRONG%", hex(alpha(TextDim, .5)))
        .replace("%BORDER%", hex(Border))
        .replace("%CARDBORDER%", hex(CardBorder))
        .replace("%ROW%", hex(RowBorder))
        .replace("%TEXT%", hex(Text))
        .replace("%MID%", hex(TextMid))
        .replace("%DIM%", hex(TextDim))
        .replace("%ACCENTTEXT%", hex(AccentText))
        .replace("%ACCENTBG%", hex(AccentBg))
        .replace("%ACCENTSTRONG%", hex(AccentStrong))
        .replace("%ACCENT%", hex(Accent))
        .replace("%FILLON%", hex(FillOn))
        .replace("%INPUTHOVER%", hex(alpha(Input, isDark() ? .36 : .22)))
        .replace("%INPUT%", hex(Input))
        .replace("%HOVER%", hex(alpha(Text, .06)))
        .replace("%SCROLL%", hex(alpha(TextDim, .45)))
        .replace("%UPBG%", hex(alpha(Up, .16)))
        .replace("%DOWNBG%", hex(alpha(Down, .16)))
        .replace("%UP%", hex(Up))
        .replace("%DOWN%", hex(Down));
    return css;
}

void apply(QApplication& app) {
    app.setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, color(Bg));
    p.setColor(QPalette::Base, color(Panel));
    p.setColor(QPalette::AlternateBase, color(Panel));
    p.setColor(QPalette::Text, color(Text));
    p.setColor(QPalette::WindowText, color(Text));
    p.setColor(QPalette::ButtonText, color(Text));
    p.setColor(QPalette::Button, color(Panel));
    p.setColor(QPalette::Highlight, color(AccentStrong));
    p.setColor(QPalette::HighlightedText, color(AccentText));
    p.setColor(QPalette::PlaceholderText, color(TextDim));
    p.setColor(QPalette::Link, color(Accent));
    p.setColor(QPalette::ToolTipBase, color(Panel));
    p.setColor(QPalette::ToolTipText, color(Text));
    app.setPalette(p);
    app.setFont(uiFont());
    app.setStyleSheet(styleSheet());
}

} // namespace tickora::theme
