#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

struct CoprProfile {
    QString username;         // Fedora FAS / COPR ownername
    QString login;            // COPR API login string
    QString token;            // COPR API token string
    QString coprUrl = QStringLiteral("https://copr.fedorainfracloud.org");
    QString defaultProject = QStringLiteral("parcel-apps");
    QStringList chroots;
    QString maintainerName;
    QString maintainerEmail;
    bool verified = false;
    QString lastVerifiedAt;
    QString backupPath;

    bool hasCredentials() const {
        return !username.trimmed().isEmpty() &&
               !login.trimmed().isEmpty() &&
               !token.trimmed().isEmpty();
    }

    QString packagerHeader() const;
    QString normalizedCoprUrl() const;
    QVariantMap toVariantMap() const;
};

struct CoprImportResult {
    bool ok = false;
    CoprProfile profile;
    QString error;

    QVariantMap toVariantMap() const;
};

namespace CoprPublisher {

QString defaultCoprConfigPath(const QString &homeDir = {});
QString profileFilePath(const QString &dataDir);
QString defaultBackupFilePath(const QString &dataDir);
QStringList defaultChrootsForFedora(const QString &fedoraVersion = {});
QString sanitizeProjectName(const QString &raw);

// Parses the INI block copied from https://copr.fedorainfracloud.org/api/ or ~/.config/copr.
CoprProfile parseCoprConfigText(const QString &iniText, const CoprProfile &base = {});
QString formatCoprConfigText(const CoprProfile &profile);

// Loads saved profile from Parcel's dataDir and auto-imports ~/.config/copr if credentials exist there.
CoprProfile loadProfile(const QString &dataDir, const QString &homeDir = {});

// Persists credentials to Parcel's dataDir (mode 0600), standard ~/.config/copr (mode 0600),
// and refreshes the portable backup file.
bool saveProfile(const QString &dataDir,
                 const CoprProfile &profile,
                 QString *error = nullptr,
                 const QString &homeDir = {});

bool clearProfile(const QString &dataDir,
                  bool alsoRemoveCoprConfig = false,
                  const QString &homeDir = {});

bool exportCredentialsBundle(const CoprProfile &profile,
                             const QString &destFilePath,
                             QString *error = nullptr);

CoprImportResult importCredentialsBundle(const QString &bundleFilePath,
                                         const QString &dataDir,
                                         const QString &homeDir = {});

QByteArray basicAuthHeader(const CoprProfile &profile);

} // namespace CoprPublisher
