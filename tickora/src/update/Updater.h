// Tickora — AGPL-3.0. In-app updates from Tickora's own GitHub Releases.
//
// The only request it makes is to api.github.com for this repository's releases (and then the DMG and its
// .sha256 file from the same release). It sends nothing about the user or their portfolio, and it can be
// switched off in Settings. On macOS it installs in place; elsewhere it opens the release page.
#pragma once
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <functional>

namespace tickora {

struct Release {
    bool valid = false;
    QString version;     // "0.2.0" (tag without the leading v)
    QString tag;         // "v0.2.0"
    QString pageUrl;     // release page on github.com
    QString notes;       // release notes (markdown)
    bool prerelease = false;
    QString dmgName, dmgUrl, shaUrl;
    qint64 dmgSize = 0;
};

class Updater : public QObject {
    Q_OBJECT
  public:
    static Updater& instance();

    /// "owner/repo" taken from TICKORA_SOURCE_URL.
    static QString repo();
    /// <0 if a is older than b, 0 if equal, >0 if newer. Ignores a leading "v" and a "-suffix".
    static int compareVersions(const QString& a, const QString& b);
    /// Newest release (by version) that is not a draft, has a macOS arm64 DMG, and is a full release unless
    /// `includeTest`.
    static Release pickRelease(const QJsonArray& releases, bool includeTest);
    /// SHA-256 hex for `fileName` from a `shasum -a 256` line; empty if absent.
    static QString parseSha256(const QByteArray& text, const QString& fileName);

    static bool autoCheck();
    static void setAutoCheck(bool on);
    static bool includeTestBuilds();
    static void setIncludeTestBuilds(bool on);

    /// Empty when Tickora can replace itself here; otherwise a plain reason and what to do.
    static QString installBlocker();

    /// Asks GitHub for the newest release. cb(ok, release-or-invalid, message for the user).
    void check(std::function<void(bool ok, const Release& newer, const QString& message)> cb);
    /// Downloads, verifies and installs `r`, then restarts Tickora. progress() gets plain-language stages.
    void install(const Release& r, std::function<void(const QString& stage)> progress,
                 std::function<void(bool ok, const QString& message)> done);

    const Release& available() const { return available_; }

  signals:
    void availableChanged(const Release& r);

  private:
    Updater() = default;
    void finishInstall(const QString& dmgPath, const Release& r, std::function<void(const QString&)> progress,
                       std::function<void(bool, const QString&)> done);
    Release available_;
};

} // namespace tickora
