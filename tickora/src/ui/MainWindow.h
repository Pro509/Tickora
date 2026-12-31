// Tickora — AGPL-3.0. One window: sidebar (pages, watchlist, status) and the page stack.
// Each page brings its own toolbar with the ⌘K search field.
#pragma once
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QVector>

namespace tickora::ui {

class HomeTab;
class PortfolioTab;
class StockTab;
class NewsTab;
class AskAiTab;
class SettingsTab;
class MarketsTab;

enum Tab { TabHome = 0, TabPortfolio, TabMarkets, TabNews, TabAskAi, TabStock, TabSettings };

class MainWindow : public QMainWindow {
    Q_OBJECT
  public:
    explicit MainWindow(QWidget* parent = nullptr);
    int pageCount() const { return stack_->count(); }
    /// First-run setup sheet (engine, feeds, then holdings).
    void showWelcome();
    /// For screenshots: the two setup sheets, rendered to files.
    void grabSheets(const QString& dir);

  public slots:
    void showTab(int index);
    void openStock(const QString& symbol);
    void askAi(const QString& question);
    void openSettings();
    void refreshStatus();
    void importHoldings();

  private:
    QWidget* buildSidebar();
    void refreshWatchlist();
    void refreshNavIcons();
    void onSearch(const QString& q);

    QStackedWidget* stack_ = nullptr;
    QVector<QPushButton*> nav_; // index = Tab, nullptr for pages without a sidebar item
    QVBoxLayout* watchBox_ = nullptr;
    QHash<QString, QPushButton*> watchRows_;
    QLabel* sMarket_ = nullptr;
    QLabel* sAi_ = nullptr;
    QPushButton* update_ = nullptr;

    HomeTab* home_ = nullptr;
    PortfolioTab* portfolio_ = nullptr;
    MarketsTab* markets_ = nullptr;
    StockTab* stock_ = nullptr;
    NewsTab* news_ = nullptr;
    AskAiTab* ai_ = nullptr;
    SettingsTab* settings_ = nullptr;
};

} // namespace tickora::ui
