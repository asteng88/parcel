#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <optional>

struct ParcelApp {
    QString id;                // Unique key: "repo:<pkg>", "aur:<pkg>", "github:<owner/repo>"
    QString name;              // Package name or repository name
    QString displayName;       // Friendly name shown in the UI
    QString source;            // "repo", "aur", or "github"
    QString repository;        // "extra", "omarchy", "aur", or "owner/repo"
    QString description;
    QString url;
    QString installedVersion;
    QString latestVersion;
    QString installedAt;       // ISO-8601 UTC timestamp
    QString binaryPath;        // Local path for GitHub AppImage installs
    QString symlinkPath;       // ~/.local/bin/<slug> for GitHub AppImage installs
    QString desktopPath;       // ~/.local/share/applications/parcel-<slug>.desktop
    QString assetName;         // Downloaded release asset filename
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
