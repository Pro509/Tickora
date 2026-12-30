// Tickora — AGPL-3.0. Portfolio: what do I own, how is it doing against NIFTY, where is the risk?
#pragma once
#include "analytics/History.h"
#include "data/Portfolio.h"
#include "ui/Widgets.h"

#include <QResizeEvent>
#include <limits>

class QGridLayout;

namespace tickora::ui {

namespace kit {
class Kpi;
class KCard;
class Segmented;
class PriceChart;
class Donut;
class Matrix;
} // namespace kit

class PortfolioTab : public TabBase {
    Q_OBJECT
  public:
    explicit PortfolioTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void syncBrokers();
    void addManual();

  protected:
    void resizeEvent(QResizeEvent* e) override;

  private:
    QVector<Holding> visible() const;
    void relayout();
    void rebuild();
    void renderKpis();
    void renderTable();
    void renderAllocation();
    void loadPerformance();
    void renderPerformance();
    void renderRisk();

    kit::Segmented* sources_;
    QStringList sourceIds_;
    QGridLayout* kpiGrid_;
    kit::Kpi *kValue_, *kDay_, *kUnreal_, *kXirr_, *kBeta_, *kVol_;
    QGridLayout* grid_;
    kit::KCard *perfCard_, *allocCard_;
    kit::Segmented *perfRange_, *perfMode_, *allocMode_;
    kit::PriceChart* perf_;
    QHash<QString, QLabel*> perfStats_;
    kit::Donut* donut_;
    QTableWidget* allocTable_;
    QTableWidget* table_ = nullptr;
    QLabel* status_;
    kit::Matrix* matrix_;
    QHash<QString, QLabel*> riskStats_;
    QHBoxLayout* flags_;
    QLabel* riskNote_;
    PortfolioSeries perfSeries_, yearSeries_;
    double niftyDay_ = std::numeric_limits<double>::quiet_NaN();
    bool narrow_ = false;
    bool narrowSet_ = false;
};

} // namespace tickora::ui
