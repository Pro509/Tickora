// Tickora — AGPL-3.0
#include "update/Updater.h"

#include "core/AppSettings.h"
#include "core/Http.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QVersionNumber>

namespace tickora {

namespace {
constexpr auto kAutoCheck = "updates/auto_check";
constexpr auto kTestBuilds = "updates/include_test_builds";
constexpr auto kBundleId = "org.tickora.app";

QString stripV(QString v) {
    v = v.trimmed();
    if (v.startsWith('v') || v.startsWith('V'))
        v.remove(0, 1);
    return v;
}

// Runs a program to completion; returns exit code (-1 if it could not start or timed out).
int run(const QString& program, const QStringList& args, QString* out = nullptr, int timeoutMs = 120000) {
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(10000) || !p.waitForFinished(timeoutMs))
        return -1;
    if (out)
        *out = QString::fromUtf8(p.readAll()).trimmed();
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
}

// The running app bundle (…/Tickora.app) on macOS, else empty.
QString bundlePath() {
#ifdef Q_OS_MACOS
    QDir d(QCoreApplication::applicationDirPath()); // Tickora.app/Contents/MacOS
    if (d.cdUp() && d.cdUp() && d.absolutePath().endsWith(".app"))
        return d.absolutePath();
#endif
    return {};
}
} // namespace

Updater& Updater::instance() {
    static Updater u;
    return u;
}

QString Updater::repo() {
    const QString url = QStringLiteral(TICKORA_SOURCE_URL);
    const auto m = QRegularExpression(R"(github\.com/([^/]+)/([^/#?]+))").match(url);
    if (!m.hasMatch())
        return {};
    QString name = m.captured(2);
    if (name.endsWith(".git"))
        name.chop(4);
    return m.captured(1) + "/" + name;
}

int Updater::compareVersions(const QString& a, const QString& b) {
    const auto va = QVersionNumber::fromString(stripV(a).section('-', 0, 0));
    const auto vb = QVersionNumber::fromString(stripV(b).section('-', 0, 0));
    return QVersionNumber::compare(va, vb);
}

Release Updater::pickRelease(const QJsonArray& releases, bool includeTest) {
    Release best;
    for (const auto& v : releases) {
        const QJsonObject o = v.toObject();
        if (o.value("draft").toBool())
            continue;
        const bool pre = o.value("prerelease").toBool();
        if (pre && !includeTest)
            continue;
        Release r;
        r.tag = o.value("tag_name").toString();
        r.version = stripV(r.tag);
        r.pageUrl = o.value("html_url").toString();
        r.notes = o.value("body").toString();
        r.prerelease = pre;
        for (const auto& av : o.value("assets").toArray()) {
            const QJsonObject a = av.toObject();
            const QString name = a.value("name").toString();
            const QString url = a.value("browser_download_url").toString();
            if (name.endsWith("-arm64.dmg")) {
                r.dmgName = name;
                r.dmgUrl = url;
                r.dmgSize = a.value("size").toInteger();
            } else if (name.endsWith("-arm64.dmg.sha256")) {
                r.shaUrl = url;
            }
        }
        r.valid = !r.version.isEmpty() && !r.dmgUrl.isEmpty() && !r.shaUrl.isEmpty() &&
                  r.dmgUrl.startsWith("https://github.com/") && r.shaUrl.startsWith("https://github.com/");
        if (r.valid && (!best.valid || compareVersions(r.version, best.version) > 0))
            best = r;
    }
    return best;
}

QString Updater::parseSha256(const QByteArray& text, const QString& fileName) {
    for (const QString& line : QString::fromUtf8(text).split('\n')) {
        const auto m = QRegularExpression(R"(^\s*([0-9a-fA-F]{64})\s+\*?(.+?)\s*$)").match(line);
        if (m.hasMatch() && QFileInfo(m.captured(2)).fileName() == fileName)
            return m.captured(1).toLower();
    }
    return {};
}

bool Updater::autoCheck() { return AppSettings::instance().value(kAutoCheck, true).toBool(); }
void Updater::setAutoCheck(bool on) { AppSettings::instance().setValue(kAutoCheck, on); }
bool Updater::includeTestBuilds() { return AppSettings::instance().value(kTestBuilds, false).toBool(); }
void Updater::setIncludeTestBuilds(bool on) { AppSettings::instance().setValue(kTestBuilds, on); }

QString Updater::installBlocker() {
#ifndef Q_OS_MACOS
    return QStringLiteral("Automatic install works in the Mac app. Download the new version from the release page.");
#else
    const QString app = bundlePath();
    if (app.isEmpty())
        return QStringLiteral("Tickora is not running from an app bundle, so it cannot replace itself.");
    if (app.contains("/AppTranslocation/"))
        return QStringLiteral("macOS is running Tickora from a temporary copy. Move Tickora to Applications, open "
                              "it from there, then install the update.");
    if (app.startsWith("/Volumes/"))
        return QStringLiteral("Tickora is running from the disk image. Drag it into Applications, open it from "
                              "there, then install the update.");
    if (!QFileInfo(QFileInfo(app).absolutePath()).isWritable())
        return QStringLiteral("Tickora cannot write to %1. Install the update from the release page instead.")
            .arg(QFileInfo(app).absolutePath());
    return {};
#endif
}

void Updater::check(std::function<void(bool, const Release&, const QString&)> cb) {
    const QString r = repo();
    if (r.isEmpty()) {
        cb(false, {}, QStringLiteral("This build does not know where its releases are published."));
        return;
    }
    const QUrl url("https://api.github.com/repos/" + r + "/releases?per_page=20");
    Http::get(url, {{"Accept", "application/vnd.github+json"}}, this, [this, cb](const HttpReply& rep) {
        if (rep.status == 404) {
            cb(false, {}, QStringLiteral("Could not see Tickora's releases. The repository may be private."));
            return;
        }
        if (!rep.ok) {
            cb(false, {}, QStringLiteral("Could not check for updates: %1").arg(rep.apiError().isEmpty() ? rep.error : rep.apiError()));
            return;
        }
        const Release best = pickRelease(rep.jsonArray(), includeTestBuilds());
        if (!best.valid || compareVersions(best.version, TICKORA_VERSION) <= 0) {
            available_ = {};
            emit availableChanged(available_);
            cb(true, {}, QStringLiteral("You have the latest version (%1).").arg(TICKORA_VERSION));
            return;
        }
        available_ = best;
        emit availableChanged(available_);
        cb(true, best, QStringLiteral("Version %1 is available. You have %2.").arg(best.version, TICKORA_VERSION));
    });
}

void Updater::install(const Release& r, std::function<void(const QString&)> progress,
                      std::function<void(bool, const QString&)> done) {
    if (const QString why = installBlocker(); !why.isEmpty()) {
        QDesktopServices::openUrl(QUrl(r.pageUrl));
        done(false, why);
        return;
    }
    progress(QStringLiteral("Checking the download's fingerprint…"));
    Http::get(QUrl(r.shaUrl), {}, this, [this, r, progress, done](const HttpReply& shaRep) {
        const QString want = shaRep.ok ? parseSha256(shaRep.body, r.dmgName) : QString();
        if (want.isEmpty()) {
            done(false, QStringLiteral("Not installed: the release has no valid checksum file. Nothing was changed."));
            return;
        }
        progress(QStringLiteral("Downloading %1 MB…").arg(qMax<qint64>(1, r.dmgSize / (1024 * 1024))));
        Http::send("GET", QUrl(r.dmgUrl), {}, {}, this, [this, r, want, progress, done](const HttpReply& rep) {
            if (!rep.ok) {
                done(false, QStringLiteral("Download failed: %1. Nothing was changed.").arg(rep.error));
                return;
            }
            const QString got = QString::fromLatin1(QCryptographicHash::hash(rep.body, QCryptographicHash::Sha256).toHex());
            if (got != want) {
                done(false, QStringLiteral("Not installed: the download does not match its checksum. Nothing was changed."));
                return;
            }
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/tickora-update";
            QDir(dir).removeRecursively();
            QDir().mkpath(dir);
            const QString dmg = dir + "/" + r.dmgName;
            QFile f(dmg);
            if (!f.open(QIODevice::WriteOnly) || f.write(rep.body) != rep.body.size()) {
                done(false, QStringLiteral("Could not save the download. Check free disk space. Nothing was changed."));
                return;
            }
            f.close();
            finishInstall(dmg, r, progress, done);
        }, 15 * 60 * 1000);
    });
}

void Updater::finishInstall(const QString& dmg, const Release& r, std::function<void(const QString&)> progress,
                            std::function<void(bool, const QString&)> done) {
#ifndef Q_OS_MACOS
    Q_UNUSED(dmg);
    Q_UNUSED(progress);
    QDesktopServices::openUrl(QUrl(r.pageUrl));
    done(false, installBlocker());
#else
    progress(QStringLiteral("Checking the new version…"));
    const QString mnt = QFileInfo(dmg).absolutePath() + "/mnt";
    QDir().mkpath(mnt);
    QString out;
    if (run("/usr/bin/hdiutil", {"attach", "-nobrowse", "-readonly", "-noautoopen", "-mountpoint", mnt, dmg}, &out) != 0) {
        done(false, QStringLiteral("Could not open the downloaded disk image. Nothing was changed. (%1)").arg(out.left(120)));
        return;
    }
    auto detach = [mnt] { run("/usr/bin/hdiutil", {"detach", mnt, "-force"}); };
    const QString newApp = mnt + "/Tickora.app";
    QString id, ver;
    run("/usr/libexec/PlistBuddy", {"-c", "Print :CFBundleIdentifier", newApp + "/Contents/Info.plist"}, &id);
    run("/usr/libexec/PlistBuddy", {"-c", "Print :CFBundleShortVersionString", newApp + "/Contents/Info.plist"}, &ver);
    if (id != kBundleId || compareVersions(ver, r.version) != 0) {
        detach();
        done(false, QStringLiteral("Not installed: the disk image does not contain Tickora %1. Nothing was changed.").arg(r.version));
        return;
    }
    if (run("/usr/bin/codesign", {"--verify", "--deep", "--strict", newApp}, &out) != 0) {
        detach();
        done(false, QStringLiteral("Not installed: the new app's signature is broken. Nothing was changed."));
        return;
    }
    progress(QStringLiteral("Installing…"));
    const QString current = bundlePath();
    const QString parent = QFileInfo(current).absolutePath();
    const QString staged = parent + "/.Tickora-update.app";
    const QString old = parent + "/.Tickora-previous.app";
    QDir(staged).removeRecursively();
    QDir(old).removeRecursively();
    if (run("/usr/bin/ditto", {newApp, staged}, &out, 300000) != 0) {
        detach();
        QDir(staged).removeRecursively();
        done(false, QStringLiteral("Could not copy the new version. Nothing was changed. (%1)").arg(out.left(120)));
        return;
    }
    detach();
    // The user already approved Tickora once; the checksum and signature were verified above.
    run("/usr/bin/xattr", {"-dr", "com.apple.quarantine", staged});
    if (!QFile::rename(current, old)) {
        QDir(staged).removeRecursively();
        done(false, QStringLiteral("Could not replace Tickora in %1. Nothing was changed.").arg(parent));
        return;
    }
    if (!QFile::rename(staged, current)) {
        QFile::rename(old, current); // put the working version back
        QDir(staged).removeRecursively();
        done(false, QStringLiteral("Could not finish the install. Your current version was kept."));
        return;
    }
    QDir(old).removeRecursively();
    QDir(QFileInfo(dmg).absolutePath()).removeRecursively();
    done(true, QStringLiteral("Tickora %1 is installed. Restarting…").arg(r.version));
    // Relaunch the new bundle after this process has quit.
    QProcess::startDetached("/bin/sh", {"-c", "sleep 1; /usr/bin/open \"$0\"", current});
    QCoreApplication::quit();
#endif
}

} // namespace tickora
