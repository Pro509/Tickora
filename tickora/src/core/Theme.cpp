// Tickora — AGPL-3.0
#include "core/Theme.h"

#include "core/AppSettings.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QPalette>

namespace tickora::theme {

bool isDark() { return AppSettings::instance().str(keys::kTheme, "dark") != "light"; }

QColor color(Role r) {
    static const char* dark[] = {"#000000", "#0b0b0b", "#111111", "#262626", "#1c1c1c", "#e8e8e8", "#b7b7b7",
                                 "#8c8c8c", "#f5a623", "#1a1103", "#241908", "#2fd07a", "#ff5d5d", "#000000"};
    static const char* light[] = {"#f3f3f3", "#ffffff", "#eeeeee", "#d3d3d3", "#e5e5e5", "#151515", "#3d3d3d",
                                  "#5f5f5f", "#a86c0a", "#ffffff", "#fdf1dc", "#137a43", "#c62828", "#ffffff"};
    return QColor(isDark() ? dark[r] : light[r]);
}

QString hex(Role r) { return color(r).name(); }

int baseFontPx() {
    const QString s = AppSettings::instance().str(keys::kTextSize, "medium");
    if (s == "small")
        return 12;
    if (s == "large")
        return 15;
    return 13;
}

QString monoFamily() {
    static QString fam;
    if (fam.isEmpty()) {
        const QStringList wanted = {"JetBrains Mono", "SF Mono", "Menlo", "Consolas", "DejaVu Sans Mono", "Monospace"};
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
* { font-family: "%FONT%"; font-size: %B%px; color: %TEXT%; }
QMainWindow, QWidget#root, QStackedWidget, QScrollArea, QScrollArea > QWidget > QWidget { background: %BG%; }
QWidget#header, QWidget#footer, QWidget#sidebar { background: %PANEL%; }
QWidget#header { border-bottom: 1px solid %BORDER%; }
QWidget#footer { border-top: 1px solid %BORDER%; }
QWidget#sidebar { border-right: 1px solid %BORDER%; }
QLabel#logo { color: %ACCENT%; font-size: %B5%px; font-weight: 700; letter-spacing: 2px; }
QLabel#h1 { font-size: %B11%px; font-weight: 700; letter-spacing: 2px; }
QLabel#sub, QLabel.dim, QLabel#dim { color: %DIM%; }
QLabel#mid { color: %MID%; }
QLabel#footerItem { color: %DIM%; font-size: %BM2%px; letter-spacing: 1px; }
QLabel#cardLabel { color: %DIM%; font-size: %BM2%px; letter-spacing: 1px; }
QLabel#cardValue { font-size: %B5%px; font-weight: 700; }
QLabel#note { color: %DIM%; font-size: %BM1%px; }
QLabel#disclaimer { color: %DIM%; font-size: %BM1%px; border: 1px solid %BORDER%; padding: 8px 12px; background: %PANEL%; }
QFrame#panel { background: %PANEL%; border: 1px solid %BORDER%; border-radius: 4px; }
QWidget#panelHead { background: %HEAD%; border-bottom: 1px solid %BORDER%; border-top-left-radius: 4px; border-top-right-radius: 4px; }
QLabel#panelTitle { color: %ACCENT%; font-size: %BM1%px; font-weight: 700; letter-spacing: 1px; }
QLabel#panelMeta { color: %DIM%; font-size: %BM1%px; }
QPushButton#navItem { text-align: left; padding: 12px 22px; border: none; color: %MID%; background: transparent; letter-spacing: 1px; }
QPushButton#navItem:hover { color: %TEXT%; background: %HEAD%; }
QPushButton#navItem:checked { color: %ACCENTTEXT%; background: %ACCENT%; font-weight: 700; }
QPushButton { font-size: %BM1%px; font-weight: 700; letter-spacing: 1px; border: 1px solid #3a3a3a; background: %HEAD%; color: %TEXT%; padding: 8px 14px; min-height: 22px; border-radius: 3px; }
QPushButton:hover { border-color: %ACCENT%; }
QPushButton:focus { border: 2px solid %ACCENT%; padding: 7px 13px; }
QPushButton[accent="true"]:focus { border: 2px solid %TEXT%; }
QPushButton#navItem:focus { border: 2px solid %ACCENT%; padding: 10px 20px; }
QPushButton#navItem:checked:focus { border: 2px solid %TEXT%; }
QPushButton[flat="true"]:focus { border: 2px solid %ACCENT%; padding: 2px 4px; }
QPushButton:disabled { color: %DIM%; border-color: %BORDER%; }
QPushButton[accent="true"] { background: %ACCENT%; border-color: %ACCENT%; color: %ACCENTTEXT%; }
QPushButton[flat="true"] { border: none; background: transparent; color: %ACCENT%; padding: 4px 6px; font-weight: 500; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit { background: %INPUT%; border: 1px solid #3a3a3a; color: %TEXT%; padding: 7px 10px; border-radius: 3px; selection-background-color: %ACCENT%; selection-color: %ACCENTTEXT%; }
QSpinBox:focus, QDoubleSpinBox:focus, QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: %ACCENT%; }
QComboBox QAbstractItemView { background: %PANEL%; border: 1px solid %BORDER%; selection-background-color: %ACCENTBG%; }
QCheckBox { spacing: 10px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #3a3a3a; background: %INPUT%; border-radius: 2px; }
QCheckBox::indicator:checked { background: %ACCENT%; border-color: %ACCENT%; }
QCheckBox::indicator:focus { border: 2px solid %TEXT%; }
QTableWidget, QTableView, QListWidget, QTreeWidget { background: %PANEL%; border: none; gridline-color: %ROW%; alternate-background-color: %PANEL%; selection-background-color: %ACCENTBG%; selection-color: %TEXT%; }
QTableWidget::item, QTableView::item { padding: 6px 8px; border-bottom: 1px solid %ROW%; }
QListWidget::item { padding: 10px 14px; border-bottom: 1px solid %ROW%; }
QListWidget::item:selected { background: %ACCENTBG%; }
QHeaderView::section { background: %PANEL%; color: %DIM%; font-size: %BM2%px; letter-spacing: 1px; border: none; border-bottom: 1px solid %BORDER%; padding: 8px 10px; }
QTableWidget:focus, QTableView:focus, QListWidget:focus { border: 2px solid %ACCENT%; }
QTableCornerButton::section { background: %PANEL%; border: none; }
QScrollBar:vertical { background: %BG%; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #333333; min-height: 30px; border-radius: 4px; }
QScrollBar:horizontal { background: %BG%; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: #333333; min-width: 30px; border-radius: 4px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QToolTip { background: %PANEL%; color: %TEXT%; border: 1px solid %BORDER%; padding: 6px; }
QMenu { background: %PANEL%; border: 1px solid %BORDER%; }
QMenu::item:selected { background: %ACCENTBG%; }
QTabBar::tab { background: transparent; color: %DIM%; padding: 6px 12px; border: 1px solid %BORDER%; border-bottom: none; }
QTabBar::tab:selected { color: %ACCENTTEXT%; background: %ACCENT%; }
QDialog { background: %BG%; }
QProgressBar { border: 1px solid %BORDER%; background: %INPUT%; text-align: center; height: 8px; }
QProgressBar::chunk { background: %ACCENT%; }
)";
    css.replace("%FONT%", monoFamily())
        .replace("%B%", QString::number(b))
        .replace("%BM1%", QString::number(b - 1))
        .replace("%BM2%", QString::number(b - 2))
        .replace("%B2%", QString::number(b + 2))
        .replace("%B5%", QString::number(b + 5))
        .replace("%B11%", QString::number(b + 11))
        .replace("%BG%", hex(Bg))
        .replace("%PANEL%", hex(Panel))
        .replace("%HEAD%", hex(PanelHead))
        .replace("%BORDER%", hex(Border))
        .replace("%ROW%", hex(RowBorder))
        .replace("%TEXT%", hex(Text))
        .replace("%MID%", hex(TextMid))
        .replace("%DIM%", hex(TextDim))
        .replace("%ACCENTTEXT%", hex(AccentText))
        .replace("%ACCENTBG%", hex(AccentBg))
        .replace("%ACCENT%", hex(Accent))
        .replace("%INPUT%", hex(Input));
    if (!isDark())
        css.replace("#3a3a3a", "#c3c3c3").replace("#333333", "#c3c3c3");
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
    p.setColor(QPalette::Button, color(PanelHead));
    p.setColor(QPalette::Highlight, color(Accent));
    p.setColor(QPalette::HighlightedText, color(AccentText));
    p.setColor(QPalette::PlaceholderText, color(TextDim));
    p.setColor(QPalette::Link, color(Accent));
    app.setPalette(p);
    QFont f(monoFamily());
    f.setPixelSize(baseFontPx());
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    f.setFeature(QFont::Tag("zero"), 1); // slashed zero: 0 never looks like O in symbols and codes
#endif
    app.setFont(f);
    app.setStyleSheet(styleSheet());
}

} // namespace tickora::theme
