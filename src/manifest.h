#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <optional>

struct ParcelApp {
    QString id;                // Unique key: "repo:<pkg>", "copr:<pkg>", "flatpak:<appId>", "github:<owner/repo>", "local:<slug>", "archive:<slug>", "deb:<slug>", "rpm:<slug>"
    QString name;              // Package name, slug, or repository name
    QString displayName;       // Friendly name shown in the UI
    QString source;            // "repo", "copr", "flatpak", "github", "local", "web"
    QString kind;              // "repo", "copr", "flatpak", "flatpakbundle", "flatpakref", "appimage", "archive", "deb", "rpm", "script"
    QString installMode;       // "default", "archive_local", "archive_pkg", "deb_local", "deb_pkg", "rpm_local", "flatpak_user", "flatpak_system", "flatpak_pkg", "flatpak_local"
    QString packageId;         // Native RPM pkgname, Flatpak app ID, or slug
    QString repository;        // "fedora", "updates", "copr", "flathub", "owner/repo", "appimage", "archive", "deb", "rpm"
    QString description;
    QString url;               // Homepage or release URL
    QString downloadUrl;       // Last download URL used
    QString githubRepo;        // Linked GitHub "owner/repo" for update tracking
    QString updateFeedUrl;     // Embedded or custom update feed / download page URL
    QString updateSourceLabel; // Human-readable online source label (e.g. "GitHub (owner/repo)")
    QString updateUrl;         // Resolved direct download URL for available update
    QString updateNote;        // Status text (e.g. "Up to date (GitHub)", "Update available: 2.0")
    QString installedVersion;
    QString latestVersion;
    QString installedAt;       // ISO-8601 UTC timestamp
    QString binaryPath;        // Local executable/AppImage or ~/.local/opt/<slug> directory
    QString localPath;         // Original downloaded file or local install dir
    QString symlinkPath;       // ~/.local/bin/<slug>
    QString desktopPath;       // ~/.local/share/applications/*.desktop
    QString assetName;         // Downloaded release asset filename
    QString previousPkgPath;   // Last built .rpm kept for 1-click rollback
    QString previousVersion;   // Version of previousPkgPath for rollback button label
    QString specPath;          // Verified RPM .spec directory for converted Fedora RPM packages
    QString coprProject;          // Linked Fedora COPR project ("owner/project")
    QString coprPublishedProject; // Published Fedora COPR repo ("owner/project") registered via Parcel Developer Mode
    QString coprPublishedVersion; // Last version published to Fedora COPR
    QString coprBuildUrl;         // Link to the latest Fedora COPR build page
    QString launchEnv;         // Custom KEY=VAL environment variables for AppImage/local launcher
    QString launchArgs;        // Custom extra CLI launch arguments for AppImage/local launcher
    bool versionLocked = false; // True when locked via dnf versionlock
    bool explicitInstall = true; // True for explicitly installed apps vs pulled dependencies
    bool selectedForUpdate = true; // Selective batch-update checkbox state
    bool inMenu = false;       // Live-verified visibility in application launcher
    QString menuCategory;      // Resolved XDG Main Category (e.g. "Development", "Office")
    bool updateAvailable = false;
    bool missingFromSystem = false;

    QJsonObject toJson() const;
    static ParcelApp fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

// Persists the list of apps installed through Parcel as JSON, written
// atomically so an interrupted write never corrupts the user's tracking data.
class Manifest {
public:
    explicit Manifest(const QString &dataDir = {});

    QString dataDir() const { return m_dataDir; }
    QString filePath() const;
    QString lastCheckedAt() const { return m_lastCheckedAt; }
    void setLastCheckedAt(const QString &isoTimestamp) { m_lastCheckedAt = isoTimestamp; }

    bool load(QString *error = nullptr);
    bool save(QString *error = nullptr) const;

    const QVector<ParcelApp> &apps() const { return m_apps; }
    QVector<ParcelApp> &apps() { return m_apps; }

    void upsert(const ParcelApp &app);
    bool remove(const QString &id);
    std::optional<ParcelApp> find(const QString &id) const;
    bool contains(const QString &id) const;
    int updateCount() const;

private:
    QString m_dataDir;
    QString m_lastCheckedAt;
    QVector<ParcelApp> m_apps;
};
