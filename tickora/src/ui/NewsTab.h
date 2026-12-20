// Tickora — AGPL-3.0. News: what happened that matters to me?
#pragma once
#include "data/News.h"
#include "ui/Widgets.h"

#include <QComboBox>
#include <QListWidget>

namespace tickora::ui {

class NewsTab : public TabBase {
    Q_OBJECT
  public:
    explicit NewsTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
    void reload();

  private:
    void render();
    QComboBox* filter_;
    QLineEdit* find_;
    QListWidget* list_;
    QLabel* status_;
    QLabel* preview_;
    QVector<NewsItem> items_;
    qint64 loadedAt_ = 0;
};

} // namespace tickora::ui
