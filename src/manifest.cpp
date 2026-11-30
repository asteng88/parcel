#include "manifest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

QJsonObject ParcelApp::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["displayName"] = displayName;
    obj["source"] = source;
    obj["repository"] = repository;
    obj["description"] = description;
    obj["url"] = url;
    obj["installedVersion"] = installedVersion;
    obj["latestVersion"] = latestVersion;
    obj["installedAt"] = installedAt;
    if (!binaryPath.isEmpty())
        obj["binaryPath"] = binaryPath;
    if (!symlinkPath.isEmpty())
        obj["symlinkPath"] = symlinkPath;
    if (!desktopPath.isEmpty())
        obj["desktopPath"] = desktopPath;
    if (!assetName.isEmpty())
        obj["assetName"] = assetName;
    obj["updateAvailable"] = updateAvailable;
    return obj;
}

ParcelApp ParcelApp::fromJson(const QJsonObject &obj) {
    ParcelApp app;
    app.id = obj.value("id").toString();
    app.name = obj.value("name").toString();
    app.displayName = obj.value("displayName").toString(app.name);
    app.source = obj.value("source").toString();
    app.repository = obj.value("repository").toString();
    app.description = obj.value("description").toString();
    app.url = obj.value("url").toString();
    app.installedVersion = obj.value("installedVersion").toString();
    app.latestVersion = obj.value("latestVersion").toString(app.installedVersion);
    app.installedAt = obj.value("installedAt").toString();
    app.binaryPath = obj.value("binaryPath").toString();
    app.symlinkPath = obj.value("symlinkPath").toString();
    app.desktopPath = obj.value("desktopPath").toString();
    app.assetName = obj.value("assetName").toString();
    app.updateAvailable = obj.value("updateAvailable").toBool(false);
    return app;
}

QVariantMap ParcelApp::toVariantMap() const {
    return {
        {"id", id},
        {"name", name},
        {"displayName", displayName.isEmpty() ? name : displayName},
        {"source", source},
        {"repository", repository},
        {"description", description},
        {"url", url},
        {"installedVersion", installedVersion},
        {"latestVersion", latestVersion},
        {"installedAt", installedAt},
        {"binaryPath", binaryPath},
        {"symlinkPath", symlinkPath},
        {"desktopPath", desktopPath},
        {"assetName", assetName},
        {"updateAvailable", updateAvailable},
        {"missingFromSystem", missingFromSystem},
        {"installedByParcel", true},
    };
}

Manifest::Manifest(const QString &dataDir)
    : m_dataDir(!dataDir.isEmpty() ? dataDir
                : !qEnvironmentVariableIsEmpty("PARCEL_DATA_DIR") ? qEnvironmentVariable("PARCEL_DATA_DIR")
                : QDir::homePath() + "/.local/share/parcel") {}

QString Manifest::filePath() const {
    return m_dataDir + "/installed.json";
}

bool Manifest::load(QString *error) {
    m_apps.clear();
    m_lastCheckedAt.clear();

    QFile file(filePath());
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QString("Could not open %1: %2").arg(filePath(), file.errorString());
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QString("Could not parse %1: %2").arg(filePath(), parseError.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    m_lastCheckedAt = root.value("lastCheckedAt").toString();
    const QJsonArray array = root.value("apps").toArray();
    for (const auto &value : array) {
        if (!value.isObject())
            continue;
        ParcelApp app = ParcelApp::fromJson(value.toObject());
        if (!app.id.isEmpty())
            m_apps.append(app);
    }
    return true;
}

bool Manifest::save(QString *error) const {
    QDir dir(m_dataDir);
    if (!dir.exists() && !dir.mkpath(".")) {
        if (error)
            *error = QString("Could not create directory %1").arg(m_dataDir);
        return false;
    }

    QJsonArray array;
    for (const auto &app : m_apps)
        array.append(app.toJson());

    QJsonObject root;
    root["version"] = 1;
    if (!m_lastCheckedAt.isEmpty())
        root["lastCheckedAt"] = m_lastCheckedAt;
    root["apps"] = array;

    // QSaveFile writes to a temporary file beside installed.json and renames it
    // atomically on commit, preventing half-written manifests.
    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QString("Could not write %1: %2").arg(filePath(), file.errorString());
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size() || !file.commit()) {
        if (error)
            *error = QString("Could not save %1: %2").arg(filePath(), file.errorString());
        return false;
    }
    return true;
}

void Manifest::upsert(const ParcelApp &app) {
    for (auto &existing : m_apps) {
        if (existing.id == app.id) {
            existing = app;
            return;
        }
    }
    m_apps.append(app);
}

bool Manifest::remove(const QString &id) {
    for (int i = 0; i < m_apps.size(); ++i) {
        if (m_apps[i].id == id) {
            m_apps.removeAt(i);
            return true;
        }
    }
    return false;
}

std::optional<ParcelApp> Manifest::find(const QString &id) const {
    for (const auto &app : m_apps) {
        if (app.id == id)
            return app;
    }
    return std::nullopt;
}

bool Manifest::contains(const QString &id) const {
    return find(id).has_value();
}

int Manifest::updateCount() const {
    int count = 0;
    for (const auto &app : m_apps) {
        if (app.updateAvailable && !app.missingFromSystem)
            ++count;
    }
    return count;
}
