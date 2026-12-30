// Tickora — AGPL-3.0. Settings: where do I connect things?
// Every connection works the same way: pick it, enter at most a few details,
// press TEST for a plain answer, then SAVE. REMOVE deletes the stored key.
#pragma once
#include <QBoxLayout>
#include <QGridLayout>
#include <QResizeEvent>
#include "ui/Widgets.h"

class QStackedWidget;

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>

namespace tickora::ui {

struct EditorField {
    QString key, label, placeholder, value;
    bool secret = false;
};

/// The inline "ADD PROVIDER · ANTHROPIC" panel, reused for every kind of connection.
class ConnectEditor : public Panel {
    Q_OBJECT
  public:
    using Values = QMap<QString, QString>;
    using TestFn = std::function<void(const Values&, std::function<void(bool, QString)>)>;
    using SaveFn = std::function<void(const Values&, std::function<void(bool, QString)>)>;
    explicit ConnectEditor(QWidget* parent = nullptr);
    void open(const QString& title, const QString& step, const QVector<EditorField>& fields, const QString& help,
              const QString& helpUrl, TestFn test, SaveFn save, const QString& saveText = "Save",
              std::function<void()> remove = {});
    Values values() const;
  signals:
    void closed();

  private:
    QWidget* form_;
    QVBoxLayout* formLayout_;
    QLabel *help_, *result_;
    QPushButton *test_, *save_, *remove_, *cancel_, *link_;
    QVector<QPair<QString, QLineEdit*>> edits_;
    TestFn testFn_;
    SaveFn saveFn_;
    std::function<void()> removeFn_;
    QString helpUrl_;
};

class SettingsTab : public TabBase {
    Q_OBJECT
  public:
    explicit SettingsTab(QWidget* parent = nullptr);
  public slots:
    void activated() override;
  signals:
    void configChanged();
    void importFileRequested();

  protected:
    void resizeEvent(QResizeEvent* e) override;

  private:
    void relayout();
    QGridLayout* cards_ = nullptr;
    bool narrow_ = false;
    QVector<QVBoxLayout*> sections_;
    QVector<QPushButton*> sectionNav_;
    QStackedWidget* pages_ = nullptr;
    void showSection(int i);
    Panel* buildShortcuts();
    Panel* buildProviders();
    Panel* buildBrokers();
    Panel* buildMarketData();
    Panel* buildAiSees();
    Panel* buildNews();
    Panel* buildMcp();
    Panel* buildPrivacy();
    Panel* buildAbout();

    void refreshProviders();
    void detectLocal(const QString& id);
    void refreshModels();
    void refreshBrokers();
    void refreshMarketData();
    void refreshNews();
    void refreshMcp();
    void refreshCards();
    void showEditorAfter(QWidget* panel);
    void editProvider(const QString& id);
    void editBroker(const QString& id);
    void editMcp(const QString& type, const QString& id = {});
    void editDataSource(const QString& id);
    void clearGrid(QGridLayout* g);

    ConnectEditor* editor_;
    Card *cAi_, *cBroker_, *cNews_, *cKeys_;
    QLabel* setup_;

    QGridLayout* provGrid_;
    QComboBox* defaultModel_;
    QHash<QString, QString> localStatus_;
    QHash<QString, int> localCount_;
    QGridLayout* brokerGrid_;
    QGridLayout* dataGrid_;
    QHash<QString, QString> dataStatus_;
    QVector<QCheckBox*> presetChecks_;
    QGridLayout* customFeeds_;
    QLineEdit* feedUrl_;
    QLabel* feedResult_;
    QGridLayout* mcpServers_;
    QGridLayout* mcpTools_;
    QLabel* aiNote_;
    bool loadingModels_ = false;
};

} // namespace tickora::ui
