// Tickora — AGPL-3.0. Portfolio: what do I own and is it working?
#pragma once
#include <QResizeEvent>
#include "data/Portfolio.h"
#include "ui/Widgets.h"

class QChartView;
class QPieSeries;

namespace tickora::ui {

class PortfolioTab : public TabBase {
    Q_OBJECT
  public:
    explicit PortfolioTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void syncBrokers();
    void importCsv();

  protected:
    void resizeEvent(QResizeEvent* e) override;

  private:
    void fitColumns();
    void rebuild();
    void addManual();
    void resolveNames(QVector<Holding> list, int i, const QString& summary);

    Card *invested_, *value_, *pnl_, *day_, *count_;
    QTableWidget* table_ = nullptr;
    QChartView* chart_;
    QPieSeries* pie_;
    QLabel* concentration_;
    QLabel* status_;
};

} // namespace tickora::ui
