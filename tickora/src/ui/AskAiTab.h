// Tickora — AGPL-3.0. Ask AI: explain this, compare that, check my portfolio.
#pragma once
#include "ai/Tools.h"
#include "ui/Widgets.h"

#include <QPlainTextEdit>
#include <QTextBrowser>

namespace tickora::ui {

class AskAiTab : public TabBase {
    Q_OBJECT
  public:
    explicit AskAiTab(QWidget* parent = nullptr);
  public slots:
    void ask(const QString& question);
    void refreshModel();
    void activated() override { refreshModel(); }

  protected:
    bool eventFilter(QObject* o, QEvent* e) override;

  private:
    void render();
    struct Line {
        QString kind; // you, ai, tool, error
        QString text;
    };
    QVector<Line> lines_;
    Assistant* assistant_;
    QTextBrowser* view_;
    QPlainTextEdit* input_;
    QPushButton* send_;
    QLabel* model_;
    QLabel* privacy_;
};

} // namespace tickora::ui
