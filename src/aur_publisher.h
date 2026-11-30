#pragma once

#include <QString>
#include <QVariantMap>

struct AurAccountProfile {
    QString username;
    QString maintainerName;
    QString email;
    QString sshKeyPath;
    QString publicKey;
    QString backupPath;
    QString lastVerifiedAt;
    bool sshConfigInstalled = false;
    bool verified = false;

    bool hasKey() const;
    QString maintainerHeader() const;
    QVariantMap toVariantMap() const;
};

struct AurSetupResult {
    bool ok = false;
    AurAccountProfile profile;
    bool keyGenerated = false;
    bool sshConfigUpdated = false;
    QString backupFile;
    QString error;

    QVariantMap toVariantMap() const;
};

namespace AurPublisher {

// Path to Parcel's AUR account profile JSON (stored with 0600 permissions).
QString profileFilePath(const QString &dataDir);

// Default SSH key path (~/.ssh/parcel_aur_ed25519).
QString defaultSshKeyPath(const QString &homeDir = {});

// Default portable credentials backup path inside Parcel's data directory.
QString defaultBackupFilePath(const QString &dataDir);

// Loads saved AUR profile and refreshes live SSH key / ~/.ssh/config status.
AurAccountProfile loadProfile(const QString &dataDir, const QString &homeDir = {});

// Persists AUR profile atomically with 0600 permissions.
bool saveProfile(const QString &dataDir, const AurAccountProfile &profile, QString *error = nullptr);

// Installs or updates Parcel's managed Host aur.archlinux.org block in ~/.ssh/config (mode 0600).
bool ensureSshConfigBlock(const QString &sshKeyPath, const QString &homeDir = {}, QString *error = nullptr);

// Checks whether ~/.ssh/config contains an active Host aur.archlinux.org entry.
bool hasAurSshConfig(const QString &homeDir = {});

// One-click setup: creates Ed25519 SSH keypair (if missing), configures ~/.ssh/config,
// saves profile, and writes an initial portable 0600 credentials backup bundle.
AurSetupResult autoSetupNewAccount(const QString &dataDir,
                                   const QString &username,
                                   const QString &maintainerName,
                                   const QString &email,
                                   const QString &homeDir = {});

// Exports a portable 0600 JSON backup bundle containing account metadata and the SSH keypair
// so the user can store it safely and re-import on another machine or future reinstall.
bool exportCredentialsBundle(const AurAccountProfile &profile,
                             const QString &destFilePath,
                             QString *error = nullptr);

// Imports a previously exported backup bundle, restoring the SSH keypair (0600),
// ~/.ssh/config block, and Parcel AUR profile.
AurSetupResult importCredentialsBundle(const QString &bundleFilePath,
                                       const QString &dataDir,
                                       const QString &homeDir = {});

} // namespace AurPublisher
