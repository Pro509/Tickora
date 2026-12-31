// Tickora — AGPL-3.0. Charts drawn with QPainter in the Apple look: sparkline, price chart
// (line or candles, overlays, reference line, event markers, hover read-out), donut, diverging
// bars, treemap heatmap, correlation matrix, range bar, stacked bar and grouped column chart.
#pragma once
#include <QColor>
#include <QVector>
#include <QWidget>
#include <functional>
#include <limits>

namespace tickora::ui::kit {

class Sparkline : public QWidget {
    Q_OBJECT
  public:
    explicit Sparkline(QWidget* parent = nullptr);
    void setValues(const QVector<double>& v, const QColor& color = QColor());
    QSize sizeHint() const override { return {84, 26}; }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QVector<double> v_;
    QColor color_;
};

struct Overlay {
    QString name;
    QVector<double> values; // same length as the main series; NaN where missing
    QColor color;
    bool dashed = false;
};

struct Marker {
    int index = 0;
    QString letter; // "D", "E"
    QString tip;
};

class PriceChart : public QWidget {
    Q_OBJECT
  public:
    enum Mode { Line, Candles };
    explicit PriceChart(QWidget* parent = nullptr);
    void setSeries(const QVector<qint64>& t, const QVector<double>& close, const QVector<double>& open = {},
                   const QVector<double>& high = {}, const QVector<double>& low = {});
    void setMode(Mode m);
    void setOverlays(const QVector<Overlay>& o);
    void setRefLine(double v, const QString& name); // NaN to hide
    void setMarkers(const QVector<Marker>& m);
    void setLineColor(const QColor& c); // invalid: green when up over the range, red when down
    void setName(const QString& n) { name_ = n; }
    void setTimeFormat(const QString& f) { timeFmt_ = f; update(); }
    void setValueFormatter(std::function<QString(double)> f) { yFmt_ = std::move(f); update(); }
    void setMessage(const QString& m); // shown instead of the chart (loading, no data)
    QSize minimumSizeHint() const override { return {200, 160}; }

  protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent*) override;

  private:
    QVector<qint64> t_;
    QVector<double> o_, h_, l_, c_;
    QVector<Overlay> overlays_;
    QVector<Marker> markers_;
    double ref_ = std::numeric_limits<double>::quiet_NaN();
    QString refName_, name_ = "Price", timeFmt_ = "d MMM", msg_;
    QColor line_;
    Mode mode_ = Line;
    int hover_ = -1;
    std::function<QString(double)> yFmt_;
    QRectF plot_;
};

struct Slice {
    QString label;
    double value = 0;
    QColor color;
};

class Donut : public QWidget {
    Q_OBJECT
  public:
    explicit Donut(QWidget* parent = nullptr);
    void setSlices(const QVector<Slice>& s, const QString& centerTop = {}, const QString& centerBottom = {});
    QSize sizeHint() const override { return {150, 150}; }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QVector<Slice> s_;
    QString top_, bottom_;
};

struct BarRow {
    QString label;
    double value = 0;
    QString text;
};

/// Horizontal bars around zero (day P&L attribution).
class BarList : public QWidget {
    Q_OBJECT
  public:
    explicit BarList(QWidget* parent = nullptr);
    void setRows(const QVector<BarRow>& rows);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QVector<BarRow> rows_;
};

struct TreeItem {
    QString id, label;
    double weight = 1;
    double change = 0; // percent
};

/// Tiles sized by weight, coloured by change (−2%..+2% saturates).
class Treemap : public QWidget {
    Q_OBJECT
  public:
    explicit Treemap(QWidget* parent = nullptr);
    void setItems(const QVector<TreeItem>& items);
    QSize minimumSizeHint() const override { return {200, 150}; }
  signals:
    void activated(const QString& id);

  protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;

  private:
    void layoutTiles();
    QVector<TreeItem> items_;
    QVector<QRectF> rects_;
};

/// Correlation matrix: blue for positive, red for negative.
class Matrix : public QWidget {
    Q_OBJECT
  public:
    explicit Matrix(QWidget* parent = nullptr);
    void setData(const QStringList& labels, const QVector<QVector<double>>& v);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QStringList labels_;
    QVector<QVector<double>> v_;
};

/// Low ──●── High track (day range, 52-week range).
class RangeBar : public QWidget {
    Q_OBJECT
  public:
    explicit RangeBar(QWidget* parent = nullptr);
    void set(double low, double high, double value, const QString& lowText, const QString& highText);
    QSize sizeHint() const override { return {160, 26}; }
    QSize minimumSizeHint() const override { return {80, 26}; }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    double lo_ = 0, hi_ = 0, v_ = 0;
    QString lt_, ht_;
};

/// One horizontal bar split into parts, with a legend underneath.
class StackBar : public QWidget {
    Q_OBJECT
  public:
    explicit StackBar(QWidget* parent = nullptr);
    void setSegments(const QVector<Slice>& s, bool legend = true);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {120, sizeHint().height()}; }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QVector<Slice> s_;
    bool legend_ = true;
};

/// Grouped columns per period (revenue and profit by quarter).
class ColumnChart : public QWidget {
    Q_OBJECT
  public:
    explicit ColumnChart(QWidget* parent = nullptr);
    void setData(const QStringList& categories, const QVector<QVector<double>>& series, const QVector<QColor>& colors,
                 std::function<QString(double)> fmt = {});
    void setMessage(const QString& m);
    QSize minimumSizeHint() const override { return {200, 150}; }

  protected:
    void paintEvent(QPaintEvent*) override;

  private:
    QStringList cats_;
    QVector<QVector<double>> s_;
    QVector<QColor> colors_;
    std::function<QString(double)> fmt_;
    QString msg_;
};

/// Mixes a change colour by size: −2%..+2% from red through the card colour to green, same hues.
QColor heat(double pct, double saturateAt = 2.0);

} // namespace tickora::ui::kit
