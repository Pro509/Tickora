// Tickora — AGPL-3.0
#include "core/AppSettings.h"

#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>

namespace tickora {

AppSettings& AppSettings::instance() {
    static AppSettings s;
    return s;
}

AppSettings::AppSettings() : s_(QSettings::IniFormat, QSettings::UserScope, "Tickora", "Tickora") {}

QVariant AppSettings::value(const QString& key, const QVariant& def) const { return s_.value(key, def); }

void AppSettings::setValue(const QString& key, const QVariant& v) {
    s_.setValue(key, v);
    s_.sync();
    emit changed(key);
}

void AppSettings::remove(const QString& key) {
    s_.remove(key);
    s_.sync();
    emit changed(key);
}

QJsonArray AppSettings::jsonArray(const QString& key) const {
    return QJsonDocument::fromJson(s_.value(key).toByteArray()).array();
}

void AppSettings::setJsonArray(const QString& key, const QJsonArray& a) {
    setValue(key, QJsonDocument(a).toJson(QJsonDocument::Compact));
}

QString AppSettings::dataDir() {
    QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(d);
    return d;
}

void AppSettings::wipeAll() {
    s_.clear();
    s_.sync();
    QDir(dataDir()).removeRecursively();
    QDir().mkpath(dataDir());
    emit changed(QString());
}

} // namespace tickora
