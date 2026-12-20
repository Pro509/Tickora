// Tickora — AGPL-3.0. API keys and broker tokens.
// macOS: the system Keychain (SecretStore_mac.mm). Other platforms (developer
// builds only): a 0600 file in the app data folder, clearly labelled in Settings.
#pragma once
#include <QString>
#include <QStringList>

namespace tickora {

class SecretStore {
  public:
    static bool set(const QString& key, const QString& value);
    static QString get(const QString& key);
    static bool has(const QString& key) { return !get(key).isEmpty(); }
    static bool remove(const QString& key);
    static void removeAll();
    /// "SYSTEM KEYCHAIN" on macOS, "LOCAL FILE (DEV BUILD)" elsewhere.
    static QString backendName();

  private:
    static QStringList index();
    static void setIndex(const QStringList& keys);
};

} // namespace tickora
