#include "manifest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString inferDefaultKind(const ParcelApp &app) {
    if (app.source == "repo")
        return "repo";
    if (app.source == "aur")
        return "aur";
    if (app.source == "flatpak")
        return "flatpak";
    if (app.source == "github") {
        if (app.repository == "archive" || app.binaryPath.contains("/.local/opt/"))
            return "archive";
        if (app.repository == "deb")
            return "deb";
        return "appimage";
    }
    if (app.source == "local") {
        if (app.repository == "archive")
            return "archive";
        if (app.repository == "deb")
            return "deb";
        if (app.repository == "pkg")
            return "pkg";
        return "appimage";
    }
    return app.source;
}

} // namespace

QJsonObject ParcelApp::toJson() const {
    QJsonObject obj;
    obj["id"] = id;
    obj["name"] = name;
    obj["displayName"] = displayName;
    obj["source"] = source;
    if (!kind.isEmpty())
        obj["kind"] = kind;
    if (!installMode.isEmpty() && installMode != "default")
        obj["installMode"] = installMode;
    if (!packageId.isEmpty())
        obj["packageId"] = packageId;
    obj["repository"] = repository;
    obj["description"] = description;
    obj["url"] = url;
    if (!downloadUrl.isEmpty())
        obj["downloadUrl"] = downloadUrl;
    if (!githubRepo.isEmpty())
        obj["githubRepo"] = githubRepo;
    if (!aurPkgbase.isEmpty())
        obj["aurPkgbase"] = aurPkgbase;
    if (!updateFeedUrl.isEmpty())
        obj["updateFeedUrl"] = updateFeedUrl;
    if (!updateSourceLabel.isEmpty())
        obj["updateSourceLabel"] = updateSourceLabel;
    if (!updateUrl.isEmpty())
        obj["updateUrl"] = updateUrl;
    if (!updateNote.isEmpty())
        obj["updateNote"] = updateNote;
    obj["installedVersion"] = installedVersion;
    obj["latestVersion"] = latestVersion;
    obj["installedAt"] = installedAt;
    if (!binaryPath.isEmpty())
        obj["binaryPath"] = binaryPath;
    if (!localPath.isEmpty())
        obj["localPath"] = localPath;
    if (!symlinkPath.isEmpty())
        obj["symlinkPath"] = symlinkPath;
    if (!desktopPath.isEmpty())
        obj["desktopPath"] = desktopPath;
    if (!assetName.isEmpty())
        obj["assetName"] = assetName;
    if (!pkgbuildPath.isEmpty())
        obj["pkgbuildPath"] = pkgbuildPath;
    if (!previousPkgPath.isEmpty())
        obj["previousPkgPath"] = previousPkgPath;
    if (!previousVersion.isEmpty())
        obj["previousVersion"] = previousVersion;
    if (!aurPublishedPkg.isEmpty())
        obj["aurPublishedPkg"] = aurPublishedPkg;
    if (!aurPublishedVersion.isEmpty())
        obj["aurPublishedVersion"] = aurPublishedVersion;
    if (!specPath.isEmpty())
        obj["specPath"] = specPath;
    if (!coprProject.isEmpty())
        obj["coprProject"] = coprProject;
    if (!launchEnv.isEmpty())
        obj["launchEnv"] = launchEnv;
    if (!launchArgs.isEmpty())
        obj["launchArgs"] = launchArgs;
    if (versionLocked)
        obj["versionLocked"] = true;
    if (!explicitInstall)
        obj["explicitInstall"] = false;
    if (!selectedForUpdate)
        obj["selectedForUpdate"] = false;
    if (waylandForced)
        obj["waylandForced"] = true;
    obj["inMenu"] = inMenu;
    if (!menuCategory.isEmpty())
        obj["menuCategory"] = menuCategory;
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
    app.kind = obj.value("kind").toString();
    if (app.kind.isEmpty())
        app.kind = inferDefaultKind(app);
    app.installMode = obj.value("installMode").toString("default");
    app.packageId = obj.value("packageId").toString();
    if (app.packageId.isEmpty() && (app.source == "repo" || app.source == "copr" || app.source == "aur" || app.source == "flatpak"))
        app.packageId = app.name;
    app.description = obj.value("description").toString();
    app.url = obj.value("url").toString();
    app.downloadUrl = obj.value("downloadUrl").toString();
    app.githubRepo = obj.value("githubRepo").toString();
    if (app.githubRepo.isEmpty() && app.source == "github" && app.repository.contains('/'))
        app.githubRepo = app.repository;
    app.aurPkgbase = obj.value("aurPkgbase").toString();
    app.updateFeedUrl = obj.value("updateFeedUrl").toString();
    app.updateSourceLabel = obj.value("updateSourceLabel").toString();
    app.updateUrl = obj.value("updateUrl").toString();
    app.updateNote = obj.value("updateNote").toString();
    app.installedVersion = obj.value("installedVersion").toString();
    app.latestVersion = obj.value("latestVersion").toString(app.installedVersion);
    app.installedAt = obj.value("installedAt").toString();
    app.binaryPath = obj.value("binaryPath").toString();
    app.localPath = obj.value("localPath").toString();
    app.symlinkPath = obj.value("symlinkPath").toString();
    app.desktopPath = obj.value("desktopPath").toString();
    app.assetName = obj.value("assetName").toString();
    app.pkgbuildPath = obj.value("pkgbuildPath").toString();
    app.previousPkgPath = obj.value("previousPkgPath").toString();
    app.previousVersion = obj.value("previousVersion").toString();
    app.aurPublishedPkg = obj.value("aurPublishedPkg").toString();
    app.aurPublishedVersion = obj.value("aurPublishedVersion").toString();
    app.specPath = obj.value("specPath").toString();
    app.coprProject = obj.value("coprProject").toString();
    app.launchEnv = obj.value("launchEnv").toString();
    app.launchArgs = obj.value("launchArgs").toString();
    app.versionLocked = obj.value("versionLocked").toBool(false);
    app.explicitInstall = obj.value("explicitInstall").toBool(true);
    app.selectedForUpdate = obj.value("selectedForUpdate").toBool(true);
    app.waylandForced = obj.value("waylandForced").toBool(false);
    app.inMenu = obj.value("inMenu").toBool(!app.desktopPath.isEmpty());
    app.menuCategory = obj.value("menuCategory").toString();
    app.updateAvailable = obj.value("updateAvailable").toBool(false);
    return app;
}

QVariantMap ParcelApp::toVariantMap() const {
    const QString effectiveKind = kind.isEmpty() ? inferDefaultKind(*this) : kind;
    return {
        {"id", id},
        {"name", name},
        {"displayName", displayName.isEmpty() ? name : displayName},
        {"source", source},
        {"kind", effectiveKind},
        {"installMode", installMode.isEmpty() ? QString("default") : installMode},
        {"packageId", packageId},
        {"repository", repository},
        {"description", description},
        {"url", url},
        {"downloadUrl", downloadUrl},
        {"githubRepo", githubRepo},
        {"aurPkgbase", aurPkgbase},
        {"updateFeedUrl", updateFeedUrl},
        {"updateSourceLabel", updateSourceLabel},
        {"updateUrl", updateUrl},
        {"updateNote", updateNote},
        {"installedVersion", installedVersion},
        {"latestVersion", latestVersion},
        {"installedAt", installedAt},
        {"binaryPath", binaryPath},
        {"localPath", localPath},
        {"symlinkPath", symlinkPath},
        {"desktopPath", desktopPath},
        {"assetName", assetName},
        {"pkgbuildPath", pkgbuildPath},
        {"previousPkgPath", previousPkgPath},
        {"previousVersion", previousVersion},
        {"aurPublishedPkg", aurPublishedPkg},
        {"aurPublishedVersion", aurPublishedVersion},
        {"specPath", specPath},
        {"coprProject", coprProject},
        {"launchEnv", launchEnv},
        {"launchArgs", launchArgs},
        {"versionLocked", versionLocked},
        {"explicitInstall", explicitInstall},
        {"selectedForUpdate", selectedForUpdate},
        {"waylandForced", waylandForced},
        {"inMenu", inMenu},
        {"menuCategory", menuCategory},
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
