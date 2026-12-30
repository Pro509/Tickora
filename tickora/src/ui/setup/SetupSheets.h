// Tickora — AGPL-3.0. First-run setup sheet (AI engine and data feeds) and the holdings
// import sheet (column mapping and a preview before anything is saved).
#pragma once
#include "data/Portfolio.h"

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace tickora::ui {

class WelcomeSheet : public QDialog {
    Q_OBJECT
  public:
    explicit WelcomeSheet(QWidget* parent = nullptr);
  signals:
    void settingsRequested();

  private:
    void detect(const QString& providerId, QLabel* status, QPushButton* use);
    QLabel* picked_;
};

class ImportSheet : public QDialog {
    Q_OBJECT
  public:
    explicit ImportSheet(QWidget* parent = nullptr);
    /// Fills the sheet from the bundled sample file (screenshots, first look).
    void loadSample();
  signals:
    void settingsRequested();
    void manualRequested();

  private:
    void chooseFile();
    void showResult(const CsvImportResult& r, const QString& fileName);
    void importNow();
    void resolve(QVector<Holding> list, int i);

    CsvImportResult result_;
    QLabel *file_, *fileMeta_, *total_, *status_;
    QTableWidget *mapping_, *preview_;
    QPushButton* import_;
    QWidget* body_;
    QWidget* empty_;
};

} // namespace tickora::ui
