// Tickora — AGPL-3.0. Home: how are my money and the market doing today?
#pragma once
#include "ui/Widgets.h"

#include <QListWidget>

namespace tickora::ui {

class HomeTab : public TabBase {
    Q_OBJECT
  public:
    explicit HomeTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void refreshCards();

  private:
    void refreshMarkets();
    void refreshWatchlist();
    void refreshMovers();
    void refreshNews();

    Card *value_, *day_, *pnl_, *ai_;
    QTableWidget *markets_, *watch_, *movers_;
    QListWidget* news_;
    QLineEdit* addWatch_;
    QLabel* moversNote_;
    qint64 lastLoad_ = 0;
};

} // namespace tickora::ui
