// Tickora — AGPL-3.0. Ask Tickora: test an idea against your own data, with every tool call shown.
#pragma once
#include "ai/Tools.h"
#include "ui/Widgets.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QListWidget>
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
    void resizeEvent(QResizeEvent* e) override;

  private:
    struct Line {
        QString kind; // you, ai, tool, error, thinking
        QString text;
        QString tool;
    };
    struct Thread {
        QString id, title;
        qint64 updated = 0;
        QVector<Line> lines;
        QVector<ChatMessage> history;
    };
    void render();
    void renderThreads();
    void renderInspector();
    void newThread();
    void openThread(int i);
    void saveThreads() const;
    void loadThreads();
    void storeCurrent();

    QVector<Thread> threads_;
    int current_ = -1;
    QVector<Line> lines_;
    Assistant* assistant_;
    QWidget* threadsPane_;
    QWidget* inspector_;
    QListWidget* threadList_;
    QTextBrowser* view_;
    QWidget* actions_;
    QWidget* starters_;
    QPlainTextEdit* input_;
    QPushButton* send_;
    QComboBox* model_;
    QLabel* tools_;
    QLabel *iEngine_, *iModel_, *iContext_, *iLatency_;
    QLabel* iData_;
    QLabel* iTools_;
    QLabel* privacy_;
    QElapsedTimer clock_;
    qint64 lastMs_ = 0;
    QString lastQuestion_;
};

} // namespace tickora::ui
