// Tickora — AGPL-3.0. Apple-style building blocks: cards, KPI tiles, segmented controls,
// chips, icons, the page toolbar and a table delegate for sparklines and weight bars.
#pragma once
#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace tickora::ui::kit {

/// Line icons drawn from small SVG paths (same set as the design): today, pie, globe, filter, spark,
/// news, gear, search, lock, file, link, check, send, cpu, key, shield, plus, copy, retry, pin, chev,
/// tool, feed, kbd, chart, star, sync, trash, more.
QIcon icon(const QString& name, const QColor& color, int px = 16);
QPixmap iconPixmap(const QString& name, const QColor& color, int px = 16);

/// Rounded card: title and a short dim note on the left, controls on the right, body below.
class KCard : public QFrame {
    Q_OBJECT
  public:
    explicit KCard(const QString& title = {}, QWidget* parent = nullptr);
    void setTitle(const QString& t);
    void setSub(const QString& s);
    void addHeaderWidget(QWidget* w);
    QVBoxLayout* body() const { return body_; }
    QLabel* titleLabel() const { return title_; }

  private:
    QWidget* head_;
    QLabel* title_;
    QLabel* sub_;
    QHBoxLayout* headRow_;
    QVBoxLayout* body_;
};

/// KPI tile: small label, large value, one line of detail (rich text).
class Kpi : public QFrame {
    Q_OBJECT
  public:
    explicit Kpi(const QString& label, const QString& definition = {}, QWidget* parent = nullptr);
    void set(const QString& value, const QColor& color = QColor(), const QString& subRich = QString());

  private:
    QLabel* value_;
    QLabel* sub_;
};

/// Segmented control ("1D 5D 1M 6M 1Y 5Y", "Line | Candles").
class Segmented : public QFrame {
    Q_OBJECT
  public:
    explicit Segmented(const QStringList& options, int selected = 0, QWidget* parent = nullptr);
    int current() const;
    QString currentText() const;
    void setCurrent(int i);
    void setOptions(const QStringList& options, int selected = 0);
  signals:
    void changed(int index);

  private:
    QButtonGroup* group_;
    QHBoxLayout* row_;
};

enum class ChipKind { Plain, Accent, Up, Down };
QLabel* chip(const QString& text, ChipKind kind = ChipKind::Plain);
QLabel* chipFor(double change, const QString& text); // green or red by sign
QPushButton* chipButton(const QString& text);
QPushButton* iconButton(const QString& iconName, const QString& accessibleName);
QPushButton* prominent(const QString& text);
QLabel* sectionHead(const QString& text);
/// "+1.23%" / "−0.79%" coloured span for rich text (true minus sign, never colour alone).
QString signedSpan(double v, const QString& text);
QString pctSpan(double pct, int decimals = 2);
QString minusSign(const QString& s);
QString dim(const QString& s);
/// Large amounts: "₹7.80L Cr", "₹44,120 Cr", "$1.2 B".
QString bigMoney(double v, const QString& currency);

/// Toolbar over each page: title and subtitle, a centre slot, the ⌘K search field, a right slot.
class Toolbar : public QWidget {
    Q_OBJECT
  public:
    explicit Toolbar(const QString& title, const QString& sub = {}, QWidget* parent = nullptr);
    void setTitle(const QString& t);
    void setSub(const QString& s);
    QHBoxLayout* center() const { return center_; }
    QHBoxLayout* right() const { return right_; }
    QLineEdit* search() const { return search_; }
  signals:
    void searchSubmitted(const QString& text);

  private:
    QLabel* title_;
    QLabel* sub_;
    QHBoxLayout* center_;
    QHBoxLayout* right_;
    QLineEdit* search_;
};

/// Table cells that draw more than text. Put the data in these roles of a QTableWidgetItem.
enum CellRole {
    SparkRole = Qt::UserRole + 20, // QVariantList of doubles → sparkline
    BarRole,                       // double 0–1 → weight bar under the text
    SubRole,                       // QString → second, dim line under the text
    DotRole                        // bool → accent dot after the text ("in your portfolio")
};
class CellDelegate : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override;
    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const override;
};

/// Categorical colours for charts (the one place colours may differ in hue).
QColor category(int i);

} // namespace tickora::ui::kit
