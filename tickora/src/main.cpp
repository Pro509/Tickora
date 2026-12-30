// Tickora — a free, open-source, analysis-only market app for retail investors.
// Copyright (C) 2026 Tickora contributors. Built from FinceptTerminal,
// Copyright (C) Fincept Corporation. Licensed under the GNU AGPL-3.0; see LICENSE.
#include "core/AppSettings.h"
#include "core/SecretStore.h"
#include "core/Theme.h"
#include "data/Portfolio.h"
#include "ui/MainWindow.h"
#include "ui/UiAudit.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QFontDatabase>
#include <QIcon>
#include <QInputDialog>
#include <QDir>
#include <QFile>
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
    // Developer aids (not shown in the UI):
    //   --size 1120x720        open at this window size
    //   --load-csv <file>      import a holdings CSV with made-up prices (layout testing only)
    //   --screenshots <dir>    save a PNG of every page, run the UI audit, write audit.txt and quit
    //                          (exit code 1 if the audit found problems)
    const QStringList args = app.arguments();
    if (const int zi = args.indexOf("--size"); zi > 0 && zi + 1 < args.size()) {
        const QStringList wh = args.at(zi + 1).split('x');
        if (wh.size() == 2)
            w.resize(wh[0].toInt(), wh[1].toInt());
    }
    if (const int ci = args.indexOf("--load-csv"); ci > 0 && ci + 1 < args.size()) {
        QFile f(args.at(ci + 1));
        if (f.open(QIODevice::ReadOnly)) {
            auto list = Portfolio::parseCsv(f.readAll(), "csv").holdings;
            // Layout testing only: made-up prices and long names so columns are as wide as real data.
            for (auto& h : list) {
                h.ltp = h.avg * 1.1037;
                h.prevClose = h.avg * 1.1211;
                h.name = h.symbol + " Industries and Holdings Limited";
            }
            Portfolio::instance().replaceSource("csv", list);
        }
    }
    w.show();
    const int si = args.indexOf("--screenshots");
    if (si > 0 && si + 1 < args.size()) {
        const QString dir = args.at(si + 1);
        QDir().mkpath(dir);
        static const QStringList names = {"today", "portfolio", "markets", "news", "ask", "stock", "settings"};
        auto problems = std::make_shared<QStringList>();
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [&w, &app, dir, step, problems](int i) {
            if (i >= names.size()) {
                w.grabSheets(dir);
                QFile out(dir + "/audit.txt");
                if (out.open(QIODevice::WriteOnly | QIODevice::Text))
                    out.write((problems->isEmpty() ? QString("UI audit passed\n") : problems->join('\n') + '\n').toUtf8());
                for (const auto& p : *problems)
                    qWarning("AUDIT: %s", qPrintable(p));
                app.exit(problems->isEmpty() ? 0 : 1);
                return;
            }
            if (names[i] == "stock")
                w.openStock("INFY.NS");
            else
                w.showTab(i);
            QTimer::singleShot(names[i] == "today" || names[i] == "stock" ? 5000 : 2500, &w, [&w, dir, step, problems, i] {
                w.grab().save(dir + "/" + names[i] + ".png");
                *problems << ui::auditPage(&w, names[i]);
                (*step)(i + 1);
            });
        };
        QTimer::singleShot(1500, &w, [step] { (*step)(0); });
    }
    return app.exec();
}
