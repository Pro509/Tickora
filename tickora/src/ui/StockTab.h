// Tickora — AGPL-3.0. Stock: one company against its own history and its peers.
#pragma once
#include "data/MarketData.h"
#include "ui/Widgets.h"

#include <QListWidget>

class QGridLayout;

namespace tickora::ui {

namespace kit {
class KCard;
class Segmented;
class PriceChart;
class RangeBar;
class StackBar;
class ColumnChart;
} // namespace kit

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
    void loadChart();
    void loadFinancials();
    void loadPeers();
    void showSection(int s);
    void setStat(const QString& key, const QString& value);
    void refreshPosition();

    // Search / empty state
    QWidget* empty_;
    QLineEdit* query_;
    QListWidget* results_;
    QHBoxLayout* picks_ = nullptr;

    // Detail
    QWidget* detail_;
    kit::Segmented* section_;
    QLabel *avatar_, *name_, *meta_, *price_, *change_, *when_;
    QHBoxLayout* chips_;
    kit::RangeBar *dayRange_, *yearRange_;
    QLabel *volume_, *position_;
    QPushButton* watch_;
    kit::KCard *priceCard_, *statsCard_, *holdCard_, *finCard_, *peerCard_, *askCard_, *newsCard_;
    kit::Segmented *range_, *mode_, *finMode_;
    QPushButton* sma_;
    kit::PriceChart* chart_;
    QHash<QString, QLabel*> stats_;
    kit::StackBar* holders_;
    QVBoxLayout* events_;
    kit::ColumnChart* fin_;
    QLabel *finRev_, *finProfit_, *finMargin_;
    QTableWidget* peers_;
    QLabel* askTitle_;
    QGridLayout* askChips_;
    QListWidget* news_;
    Series lastSeries_;
    QString symbol_, currency_, display_;
};

} // namespace tickora::ui
