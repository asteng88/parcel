#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <optional>

struct ParcelApp {
    QString id;                // Unique key: "repo:<pkg>", "aur:<pkg>", "flatpak:<appId>", "github:<owner/repo>", "local:<slug>", "archive:<slug>", "deb:<slug>"
    QString name;              // Package name, slug, or repository name
    QString displayName;       // Friendly name shown in the UI
    QString source;            // "repo", "aur", "flatpak", "github", "local", "web"
    QString kind;              // "repo", "aur", "flatpak", "appimage", "archive", "deb", "pkg", "script"
    QString installMode;       // "default", "archive_local", "archive_pkg", "deb_local", "deb_pkg", "flatpak_user", "flatpak_system"
    QString packageId;         // Native pacman pkgname, Flatpak app ID, or slug
    QString repository;        // "extra", "omarchy", "aur", "flathub", "owner/repo", "appimage", "archive", "deb"
    QString description;
    QString url;               // Homepage or release URL
    QString downloadUrl;       // Last download URL used
    QString githubRepo;        // Linked GitHub "owner/repo" for update tracking
    QString aurPkgbase;        // Linked AUR pkgbase for online update tracking of local apps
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
    QString pkgbuildPath;      // Verified PKGBUILD directory for converted pacman packages
    QString previousPkgPath;   // Last built .pkg.tar.* kept for 1-click rollback
    QString previousVersion;   // Version of previousPkgPath for rollback button label
    QString aurPublishedPkg;   // Published AUR package name (legacy)
    QString aurPublishedVersion; // Last version pushed to AUR (legacy)
    QString specPath;          // Verified RPM .spec directory for converted Fedora RPM packages
    QString coprProject;       // Linked Fedora COPR project ("owner/project")
    QString launchEnv;         // Custom KEY=VAL environment variables for AppImage/local launcher
    QString launchArgs;        // Custom extra CLI launch arguments for AppImage/local launcher
    bool versionLocked = false; // True when locked via dnf versionlock
    bool explicitInstall = true; // True for explicitly installed apps vs pulled dependencies
    bool selectedForUpdate = true; // Selective batch-update checkbox state
    bool waylandForced = false; // True when --ozone-platform-hint=auto is enabled on launcher entry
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
