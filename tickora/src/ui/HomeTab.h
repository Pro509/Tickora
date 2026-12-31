// Tickora — AGPL-3.0. Today: what moved, why, and what it did to my money.
#pragma once
#include "data/MarketData.h"
#include "data/News.h"
#include "ui/Widgets.h"

class QGridLayout;

namespace tickora::ui {

namespace kit {
class KCard;
class Segmented;
class Sparkline;
class PriceChart;
class BarList;
class Treemap;
class StackBar;
} // namespace kit

class HomeTab : public TabBase {
    Q_OBJECT
  public:
    explicit HomeTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void refreshCards();

  protected:
    void resizeEvent(QResizeEvent* e) override;

  private:
    struct Tile {
        QString symbol;
        QLabel *name, *value, *change;
        kit::Sparkline* spark;
    };
    void relayout();
    void loadStrip();
    void loadChart();
    void loadSectors();
    void loadMovers();
    void loadNews();
    void renderMovers();
    void renderSectors();
    void renderNews();
    void renderInsight();

    QLabel* insight_;
    QGridLayout* tilesGrid_;
    QVector<Tile> tiles_;
    QGridLayout* grid_;
    QWidget *chartCard_, *pfCard_, *secCard_, *movCard_, *newsCard_;
    bool narrow_ = false;

    // Index chart
    kit::Segmented *range_, *mode_;
    kit::PriceChart* chart_;
    QLabel *nPrice_, *nChange_, *nWhen_, *legend_;
    QHash<QString, QLabel*> stats_;
    kit::StackBar* breadth_;
    QLabel* breadthText_;

    // Portfolio
    QLabel *pValue_, *pDay_, *pUnreal_, *pCount_;
    kit::BarList* attrib_;
    kit::StackBar* sectorsBar_;
    QHBoxLayout* pChips_;
    QLabel* pEmpty_;
    QWidget* pBody_;

    // Sectors, movers, news
    kit::Segmented *secMode_, *movMode_, *newsMode_;
    kit::Treemap* heat_;
    QTableWidget* movers_;
    QVBoxLayout* newsBox_;
    QHash<QString, Quote> strip_, sectors_, nifty_;
    QVector<NewsItem> news_;
    qint64 lastLoad_ = 0;
};

} // namespace tickora::ui
