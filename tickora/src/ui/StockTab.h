// Tickora — AGPL-3.0. Stock: should I look closer at this company?
#pragma once
#include "ui/Widgets.h"

#include <QListWidget>

class QChartView;
class QLineSeries;
class QValueAxis;
class QDateTimeAxis;
class QHBoxLayout;

namespace tickora::ui {

class StockTab : public TabBase {
    Q_OBJECT
  public:
    explicit StockTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void search(const QString& query);
    void load(const QString& symbol);

  private:
    void refreshPicks();
    void loadChart(const QString& range);
    void setStat(int row, const QString& k, const QString& v);

    QLineEdit* query_;
    QListWidget* results_;
    QWidget* detail_;
    QLabel *name_, *meta_, *price_, *change_;
    QWidget* empty_ = nullptr;
    QHBoxLayout* picks_ = nullptr;
    QChartView* chartView_;
    QLineSeries* series_;
    QValueAxis* axisY_;
    QDateTimeAxis* axisX_;
    QVector<QPushButton*> ranges_;
    QTableWidget* stats_;
    QLabel* profile_;
    QListWidget* news_;
    QString symbol_, currency_;
};

} // namespace tickora::ui
