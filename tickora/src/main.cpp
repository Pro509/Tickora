// Tickora — a free, open-source, analysis-only market app for retail investors.
// Copyright (C) 2026 Tickora contributors. Built from FinceptTerminal,
// Copyright (C) Fincept Corporation. Licensed under the GNU AGPL-3.0; see LICENSE.
#include "core/AppSettings.h"
#include "core/SecretStore.h"
#include "core/Theme.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QFontDatabase>
#include <QIcon>
#include <QInputDialog>
#include <QDir>
#include <QMessageBox>
#include <QTimer>
#include <functional>
#include <memory>

using namespace tickora;

static bool checkPin() {
    const QString stored = SecretStore::get("app/pin");
    if (stored.isEmpty())
        return true;
    const QString salt = stored.section(':', 0, 0), hash = stored.section(':', 1);
    for (int attempt = 0; attempt < 5; ++attempt) {
        bool ok = false;
        const QString pin = QInputDialog::getText(nullptr, "Tickora", attempt ? "Wrong PIN. Try again:" : "Enter your app PIN:",
                                                  QLineEdit::Password, {}, &ok);
        if (!ok)
            return false;
        if (QCryptographicHash::hash((salt + pin).toUtf8(), QCryptographicHash::Sha256).toHex() == hash)
            return true;
    }
    QMessageBox::warning(nullptr, "Tickora", "Too many wrong PINs.");
    return false;
}

int main(int argc, char** argv) {
    QApplication::setApplicationName("Tickora");
    QApplication::setOrganizationName("Tickora");
    QApplication::setOrganizationDomain("tickora.org");
    QApplication::setApplicationVersion(TICKORA_VERSION);
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/icons/tickora.png"));
    for (const char* f : {":/fonts/JetBrainsMono-Regular.ttf", ":/fonts/JetBrainsMono-SemiBold.ttf",
                          ":/fonts/JetBrainsMono-Bold.ttf"})
        QFontDatabase::addApplicationFont(f);
    theme::apply(app);
    if (!checkPin())
        return 0;
    ui::MainWindow w;
    w.show();
    // Developer aid: `Tickora --screenshots <dir>` saves a PNG of every page and quits.
    const int si = app.arguments().indexOf("--screenshots");
    if (si > 0 && si + 1 < app.arguments().size()) {
        const QString dir = app.arguments().at(si + 1);
        QDir().mkpath(dir);
        static const QStringList names = {"home", "portfolio", "stock", "news", "ask-ai", "settings"};
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [&w, &app, dir, step](int i) {
            if (i >= names.size()) {
                app.quit();
                return;
            }
            w.showTab(i);
            QTimer::singleShot(2500, &w, [&w, dir, step, i] {
                w.grab().save(dir + "/" + names[i] + ".png");
                (*step)(i + 1);
            });
        };
        QTimer::singleShot(1500, &w, [step] { (*step)(0); });
    }
    return app.exec();
}
