// Tickora — AGPL-3.0. Shared building blocks: page frame with toolbar, grouped panels, tables.
#pragma once
#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <functional>

namespace tickora::ui {

namespace kit {
class Toolbar;
}

/// Base for the pages: lets any page ask the window to switch page.
class TabBase : public QWidget {
    Q_OBJECT
  public:
    using QWidget::QWidget;
  public slots:
    /// Called each time the page is shown.
    virtual void activated() {}

  public:
    kit::Toolbar* toolbar() const { return toolbar_; }
    void setToolbar(kit::Toolbar* t);
  signals:
    void searchRequested(const QString& text);
    void openStockRequested(const QString& symbol);
    void askAiRequested(const QString& question);
    void settingsRequested();
    void importRequested();

  private:
    kit::Toolbar* toolbar_ = nullptr;
};

/// Page frame: toolbar (title, subtitle, search, right-hand controls) over a scrolling body.
/// Returns the body layout; *headerRight receives the toolbar's right-hand slot.
QVBoxLayout* pageLayout(QWidget* page, const QString& title, const QString& subtitle, QWidget** headerRight = nullptr);
/// Same frame without scrolling (pages that manage their own panes).
QVBoxLayout* pageLayoutFixed(QWidget* page, const QString& title, const QString& subtitle, kit::Toolbar** tb = nullptr);

/// A rounded card with a title row: "AI engine · providers        6 cloud · 2 local".
class Panel : public QFrame {
    Q_OBJECT
  public:
    explicit Panel(const QString& title, QWidget* parent = nullptr);
    void setTitle(const QString& t);
    void setMeta(const QString& text, const QColor& color = QColor());
    QVBoxLayout* body() const { return body_; }
    /// Adds a widget to the right side of the title bar (e.g. a button).
    void addHeaderWidget(QWidget* w);

  private:
    QLabel* title_;
    QLabel* meta_;
    QHBoxLayout* head_;
    QVBoxLayout* body_;
};

/// Small status card: label on top, value below.
class Card : public QFrame {
    Q_OBJECT
  public:
    explicit Card(const QString& label, QWidget* parent = nullptr);
    void set(const QString& value, const QColor& color = QColor(), const QString& sub = QString());

  private:
    QLabel* value_;
    QLabel* sub_;
};

QPushButton* button(const QString& text, bool accent = false);
QPushButton* linkButton(const QString& text);
QLabel* label(const QString& text, const char* objectName = nullptr, bool wrap = false);
QLabel* statusLabel(const QString& text, const QColor& color);
QTableWidget* table(const QStringList& headers, bool stretchFirst = true);
QTableWidgetItem* cell(const QString& text, const QColor& color = QColor(), bool right = false, bool bold = false);
QTableWidgetItem* numCell(double v, const QString& text, const QColor& color = QColor());
void fitTable(QTableWidget* t, int maxRows = -1);
QWidget* hbox(std::initializer_list<QWidget*> widgets, int spacing = 10, bool stretchEnd = true);
QString ago(const QDateTime& t);

/// "● ONLINE", "○ NOT SET UP" in the right colour.
QString dotOn(const QString& s);
QString dotOff(const QString& s);

} // namespace tickora::ui
