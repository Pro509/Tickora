// Tickora — AGPL-3.0
#include "core/SecretStore.h"

#include "core/AppSettings.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace tickora {

#ifdef Q_OS_MACOS
// Implemented in SecretStore_mac.mm
bool keychain_set(const QString& key, const QString& value);
QString keychain_get(const QString& key);
bool keychain_remove(const QString& key);
#else
namespace {
QString path() { return AppSettings::dataDir() + "/secrets.json"; }
QJsonObject load() {
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
bool save(const QJsonObject& o) {
    QFile f(path());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    return true;
}
} // namespace
bool keychain_set(const QString& key, const QString& value) {
    auto o = load();
    o[key] = value;
    return save(o);
}
QString keychain_get(const QString& key) { return load().value(key).toString(); }
bool keychain_remove(const QString& key) {
    auto o = load();
    o.remove(key);
    return save(o);
}
#endif

QStringList SecretStore::index() { return AppSettings::instance().value("secrets/index").toStringList(); }
void SecretStore::setIndex(const QStringList& keys) { AppSettings::instance().setValue("secrets/index", keys); }

bool SecretStore::set(const QString& key, const QString& value) {
    if (value.isEmpty())
        return remove(key);
    const bool ok = keychain_set(key, value);
    if (ok) {
        auto idx = index();
        if (!idx.contains(key)) {
            idx << key;
            setIndex(idx);
        }
    }
    return ok;
}

QString SecretStore::get(const QString& key) { return keychain_get(key); }

bool SecretStore::remove(const QString& key) {
    keychain_remove(key);
    auto idx = index();
    idx.removeAll(key);
    setIndex(idx);
    return true;
}

void SecretStore::removeAll() {
    for (const auto& k : index())
        keychain_remove(k);
    setIndex({});
}

QString SecretStore::backendName() {
#ifdef Q_OS_MACOS
    return QStringLiteral("SYSTEM KEYCHAIN");
#else
    return QStringLiteral("LOCAL FILE (DEV BUILD)");
#endif
}

} // namespace tickora
