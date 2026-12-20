// Tickora — AGPL-3.0. One window: header, sidebar with five tabs + Settings, footer.
#pragma once
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>

namespace tickora::ui {

class HomeTab;
class PortfolioTab;
class StockTab;
class NewsTab;
class AskAiTab;
class SettingsTab;

class MainWindow : public QMainWindow {
    Q_OBJECT
  public:
    explicit MainWindow(QWidget* parent = nullptr);

  public slots:
    void showTab(int index);
    void openStock(const QString& symbol);
    void askAi(const QString& question);
    void openSettings();
    void refreshFooter();

  private:
    QWidget* buildHeader();
    QWidget* buildSidebar();
    QWidget* buildFooter();
    void refreshIndices();
    void onSearch();

    QStackedWidget* stack_ = nullptr;
    QVector<QPushButton*> nav_;
    QLineEdit* search_ = nullptr;
    QHash<QString, QLabel*> indexLabels_;
    QLabel* fMarket_ = nullptr;
    QLabel* fAi_ = nullptr;
    QLabel* fKeys_ = nullptr;

    HomeTab* home_ = nullptr;
    PortfolioTab* portfolio_ = nullptr;
    StockTab* stock_ = nullptr;
    NewsTab* news_ = nullptr;
    AskAiTab* ai_ = nullptr;
    SettingsTab* settings_ = nullptr;
};

enum Tab { TabHome = 0, TabPortfolio, TabStock, TabNews, TabAskAi, TabSettings };

} // namespace tickora::ui
