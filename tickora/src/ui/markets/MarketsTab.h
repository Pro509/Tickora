// Tickora — AGPL-3.0. Markets: world indices, currencies and commodities, and NSE sectors.
#pragma once
#include "ui/Widgets.h"

namespace tickora::ui {

struct IndexRow {
    QString symbol, label;
};

class MarketsTab : public TabBase {
    Q_OBJECT
  public:
    explicit MarketsTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;

  private:
    void fill(QTableWidget* t, const QVector<IndexRow>& rows);
    QTableWidget *world_, *sectors_;
    qint64 lastLoad_ = 0;
};

} // namespace tickora::ui
