#include "aur_publisher.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <cstring>

namespace {

constexpr auto kBlockBegin = "# >>> Parcel AUR SSH >>>";
constexpr auto kBlockEnd = "# <<< Parcel AUR SSH <<<";

QString resolveHome(const QString &homeDir) {
    return homeDir.isEmpty() ? QDir::homePath() : homeDir;
}

QString readTextFile(const QString &path) {
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readAll());
}

bool writePrivateFile(const QString &path, const QByteArray &data, QFile::Permissions perms, QString *error) {
    const QFileInfo fi(path);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (error) *error = QString("Could not create directory %1").arg(fi.absolutePath());
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QString("Could not open %1 for writing: %2").arg(path, f.errorString());
        return false;
    }
    if (f.write(data) != data.size() || !f.commit()) {
        if (error) *error = QString("Could not write %1: %2").arg(path, f.errorString());
        return false;
    }
    QFile::setPermissions(path, perms);
    return true;
}

QString readGitConfigValue(const QString &key) {
    const QString git = QStandardPaths::findExecutable("git");
    if (git.isEmpty())
        return {};
    QProcess proc;
    proc.start(git, {"config", "--get", key});
    if (!proc.waitForFinished(1500) || proc.exitCode() != 0)
        return {};
    return QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
}

} // namespace

bool AurAccountProfile::hasKey() const {
    return !sshKeyPath.isEmpty() && QFileInfo::exists(sshKeyPath) && !publicKey.trimmed().isEmpty();
}

QString AurAccountProfile::maintainerHeader() const {
    const QString name = !maintainerName.trimmed().isEmpty() ? maintainerName.trimmed() : username.trimmed();
    const QString mail = email.trimmed();
    if (!name.isEmpty() && !mail.isEmpty())
        return QString("# Maintainer: %1 <%2>").arg(name, mail);
    if (!name.isEmpty())
        return QString("# Maintainer: %1").arg(name);
    return {};
}

QVariantMap AurAccountProfile::toVariantMap() const {
    return {
        {"username", username},
        {"maintainerName", maintainerName},
        {"email", email},
        {"sshKeyPath", sshKeyPath},
        {"publicKey", publicKey},
        {"backupPath", backupPath},
        {"lastVerifiedAt", lastVerifiedAt},
        {"sshConfigInstalled", sshConfigInstalled},
        {"verified", verified},
        {"hasKey", hasKey()},
        {"ready", hasKey() && sshConfigInstalled},
        {"maintainerHeader", maintainerHeader()},
    };
}

QVariantMap AurSetupResult::toVariantMap() const {
    return {
        {"ok", ok},
        {"profile", profile.toVariantMap()},
        {"keyGenerated", keyGenerated},
        {"sshConfigUpdated", sshConfigUpdated},
        {"backupFile", backupFile},
        {"error", error},
    };
}

namespace AurPublisher {

QString profileFilePath(const QString &dataDir) {
    return QDir(dataDir).filePath("aur-account.json");
}

QString defaultSshKeyPath(const QString &homeDir) {
    return resolveHome(homeDir) + "/.ssh/parcel_aur_ed25519";
}

QString defaultBackupFilePath(const QString &dataDir) {
    return QDir(dataDir).filePath("parcel-aur-credentials.json");
}

bool hasAurSshConfig(const QString &homeDir) {
    const QString configText = readTextFile(resolveHome(homeDir) + "/.ssh/config");
    if (configText.isEmpty())
        return false;
    static const QRegularExpression hostRe(R"((?mi)^\s*Host\s+.*\baur\.archlinux\.org\b)");
    return hostRe.match(configText).hasMatch();
}

bool ensureSshConfigBlock(const QString &sshKeyPath, const QString &homeDir, QString *error) {
    const QString home = resolveHome(homeDir);
    const QString sshDir = home + "/.ssh";
    if (!QDir().mkpath(sshDir)) {
        if (error) *error = QString("Could not create %1").arg(sshDir);
        return false;
    }
    QFile::setPermissions(sshDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    const QString configPath = sshDir + "/config";
    QString existing = readTextFile(configPath);

    QString identitySpec = sshKeyPath;
    if (identitySpec.startsWith(home + "/"))
        identitySpec = "~/" + identitySpec.mid(home.size() + 1);

    const QString block = QString(
                              "%1\n"
                              "Host aur.archlinux.org\n"
                              "  User aur\n"
                              "  IdentityFile %2\n"
                              "  IdentitiesOnly yes\n"
                              "%3\n")
                              .arg(QLatin1String(kBlockBegin), identitySpec, QLatin1String(kBlockEnd));

    const int beginIdx = existing.indexOf(QLatin1String(kBlockBegin));
    const int endIdx = existing.indexOf(QLatin1String(kBlockEnd));
    if (beginIdx >= 0 && endIdx > beginIdx) {
        int afterEnd = endIdx + static_cast<int>(std::strlen(kBlockEnd));
        if (afterEnd < existing.size() && existing[afterEnd] == '\n')
            ++afterEnd;
        existing.replace(beginIdx, afterEnd - beginIdx, block);
    } else {
        if (!existing.isEmpty() && !existing.endsWith('\n'))
            existing.append('\n');
        if (!existing.isEmpty())
            existing.append('\n');
        existing.append(block);
    }

    return writePrivateFile(configPath, existing.toUtf8(),
                            QFile::ReadOwner | QFile::WriteOwner, error);
}

AurAccountProfile loadProfile(const QString &dataDir, const QString &homeDir) {
    AurAccountProfile profile;
    const QString home = resolveHome(homeDir);
    profile.sshKeyPath = defaultSshKeyPath(home);

    const QString raw = readTextFile(profileFilePath(dataDir));
    if (!raw.isEmpty()) {
        const QJsonObject obj = QJsonDocument::fromJson(raw.toUtf8()).object();
        profile.username = obj.value("username").toString().trimmed();
        profile.maintainerName = obj.value("maintainerName").toString().trimmed();
        profile.email = obj.value("email").toString().trimmed();
        const QString savedKey = obj.value("sshKeyPath").toString().trimmed();
        if (!savedKey.isEmpty())
            profile.sshKeyPath = savedKey;
        profile.backupPath = obj.value("backupPath").toString().trimmed();
        profile.lastVerifiedAt = obj.value("lastVerifiedAt").toString().trimmed();
        profile.verified = obj.value("verified").toBool(false);
    } else {
        // Helpful defaults from local git config on first run (never fails if git is unconfigured).
        profile.maintainerName = readGitConfigValue("user.name");
        profile.email = readGitConfigValue("user.email");
    }

    if (profile.backupPath.isEmpty() && QFileInfo::exists(defaultBackupFilePath(dataDir)))
        profile.backupPath = defaultBackupFilePath(dataDir);

    profile.publicKey = readTextFile(profile.sshKeyPath + ".pub").trimmed();
    profile.sshConfigInstalled = hasAurSshConfig(home);
    if (!profile.hasKey())
        profile.verified = false;
    return profile;
}

bool saveProfile(const QString &dataDir, const AurAccountProfile &profile, QString *error) {
    QJsonObject obj;
    obj["username"] = profile.username.trimmed();
    obj["maintainerName"] = profile.maintainerName.trimmed();
    obj["email"] = profile.email.trimmed();
    obj["sshKeyPath"] = profile.sshKeyPath.trimmed();
    obj["backupPath"] = profile.backupPath.trimmed();
    obj["lastVerifiedAt"] = profile.lastVerifiedAt;
    obj["verified"] = profile.verified;

    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    return writePrivateFile(profileFilePath(dataDir), payload,
                            QFile::ReadOwner | QFile::WriteOwner, error);
}

AurSetupResult autoSetupNewAccount(const QString &dataDir,
                                   const QString &username,
                                   const QString &maintainerName,
                                   const QString &email,
                                   const QString &homeDir) {
    AurSetupResult res;
    const QString home = resolveHome(homeDir);
    const QString sshDir = home + "/.ssh";
    if (!QDir().mkpath(sshDir)) {
        res.error = QString("Could not create SSH directory %1").arg(sshDir);
        return res;
    }
    QFile::setPermissions(sshDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    AurAccountProfile profile = loadProfile(dataDir, home);
    if (!username.trimmed().isEmpty())
        profile.username = username.trimmed();
    if (!maintainerName.trimmed().isEmpty())
        profile.maintainerName = maintainerName.trimmed();
    if (!email.trimmed().isEmpty())
        profile.email = email.trimmed();
    if (profile.sshKeyPath.isEmpty())
        profile.sshKeyPath = defaultSshKeyPath(home);

    const QString keyPath = profile.sshKeyPath;
    const QString pubPath = keyPath + ".pub";

    if (!QFileInfo::exists(keyPath) || !QFileInfo::exists(pubPath)) {
        const QString sshKeygen = QStandardPaths::findExecutable("ssh-keygen");
        if (sshKeygen.isEmpty()) {
            res.error = QStringLiteral("ssh-keygen is not installed (install the openssh package)");
            return res;
        }
        QFile::remove(keyPath);
        QFile::remove(pubPath);

        const QString comment = !profile.email.isEmpty()
                                    ? ("parcel-aur:" + profile.email)
                                    : (!profile.username.isEmpty() ? ("parcel-aur:" + profile.username)
                                                                   : QStringLiteral("parcel-aur"));
        QProcess kg;
        kg.start(sshKeygen, {"-t", "ed25519", "-N", "", "-C", comment, "-f", keyPath});
        if (!kg.waitForFinished(15000) || kg.exitCode() != 0) {
            const QString errOut = QString::fromUtf8(kg.readAllStandardError()).trimmed();
            res.error = errOut.isEmpty() ? QStringLiteral("ssh-keygen failed to create AUR SSH key") : errOut;
            return res;
        }
        QFile::setPermissions(keyPath, QFile::ReadOwner | QFile::WriteOwner);
        QFile::setPermissions(pubPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        res.keyGenerated = true;
    }

    QString err;
    if (!ensureSshConfigBlock(keyPath, home, &err)) {
        res.error = err;
        return res;
    }
    res.sshConfigUpdated = true;

    profile.publicKey = readTextFile(pubPath).trimmed();
    profile.sshConfigInstalled = hasAurSshConfig(home);

    // Save an automatic portable backup bundle in Parcel's data directory (mode 0600)
    // so the user always has a copy they can archive or move to another machine.
    const QString backupPath = defaultBackupFilePath(dataDir);
    if (exportCredentialsBundle(profile, backupPath, &err)) {
        profile.backupPath = backupPath;
        res.backupFile = backupPath;
    }

    if (!saveProfile(dataDir, profile, &err)) {
        res.error = err;
        return res;
    }

    res.ok = true;
    res.profile = profile;
    return res;
}

bool exportCredentialsBundle(const AurAccountProfile &profile,
                             const QString &destFilePath,
                             QString *error) {
    if (destFilePath.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("No backup destination path provided");
        return false;
    }
    const QString privKey = readTextFile(profile.sshKeyPath);
    const QString pubKey = readTextFile(profile.sshKeyPath + ".pub").trimmed();
    if (privKey.isEmpty() || pubKey.isEmpty()) {
        if (error) *error = QStringLiteral("No AUR SSH keypair found to export. Run Auto-Setup first.");
        return false;
    }

    QJsonObject obj;
    obj["format"] = QStringLiteral("parcel-aur-credentials-v1");
    obj["exportedAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    obj["username"] = profile.username.trimmed();
    obj["maintainerName"] = profile.maintainerName.trimmed();
    obj["email"] = profile.email.trimmed();
    obj["publicKey"] = pubKey;
    obj["privateKey"] = privKey;
    obj["aurRegisterUrl"] = QStringLiteral("https://aur.archlinux.org/register");
    obj["aurAccountUrl"] = QStringLiteral("https://aur.archlinux.org/account/");
    obj["note"] = QStringLiteral("Keep this file private (0600) — it contains your AUR SSH private key. Import it in Parcel > Options > AUR Publishing Account on any Arch/Omarchy machine.");

    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    return writePrivateFile(destFilePath, payload, QFile::ReadOwner | QFile::WriteOwner, error);
}

AurSetupResult importCredentialsBundle(const QString &bundleFilePath,
                                       const QString &dataDir,
                                       const QString &homeDir) {
    AurSetupResult res;
    const QString raw = readTextFile(bundleFilePath);
    if (raw.isEmpty()) {
        res.error = QString("Could not read credentials file %1").arg(bundleFilePath);
        return res;
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        res.error = QString("Invalid Parcel AUR credentials file: %1").arg(parseErr.errorString());
        return res;
    }

    const QJsonObject obj = doc.object();
    const QString privKey = obj.value("privateKey").toString();
    const QString pubKey = obj.value("publicKey").toString().trimmed();
    if (privKey.trimmed().isEmpty() || pubKey.isEmpty() || !privKey.contains("PRIVATE KEY")) {
        res.error = QStringLiteral("Credentials file does not contain a valid SSH keypair");
        return res;
    }

    const QString home = resolveHome(homeDir);
    const QString sshDir = home + "/.ssh";
    if (!QDir().mkpath(sshDir)) {
        res.error = QString("Could not create %1").arg(sshDir);
        return res;
    }
    QFile::setPermissions(sshDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    const QString keyPath = defaultSshKeyPath(home);
    const QString pubPath = keyPath + ".pub";

    QString err;
    QByteArray privBytes = privKey.toUtf8();
    if (!privBytes.endsWith('\n'))
        privBytes.append('\n');
    if (!writePrivateFile(keyPath, privBytes, QFile::ReadOwner | QFile::WriteOwner, &err)) {
        res.error = err;
        return res;
    }
    QByteArray pubBytes = (pubKey + '\n').toUtf8();
    if (!writePrivateFile(pubPath, pubBytes,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther, &err)) {
        res.error = err;
        return res;
    }

    if (!ensureSshConfigBlock(keyPath, home, &err)) {
        res.error = err;
        return res;
    }
    res.sshConfigUpdated = true;

    AurAccountProfile profile;
    profile.username = obj.value("username").toString().trimmed();
    profile.maintainerName = obj.value("maintainerName").toString().trimmed();
    profile.email = obj.value("email").toString().trimmed();
    profile.sshKeyPath = keyPath;
    profile.publicKey = pubKey;
    profile.sshConfigInstalled = hasAurSshConfig(home);
    profile.backupPath = bundleFilePath;
    profile.verified = false;

    if (!saveProfile(dataDir, profile, &err)) {
        res.error = err;
        return res;
    }

    res.ok = true;
    res.profile = profile;
    res.backupFile = bundleFilePath;
    return res;
}

} // namespace AurPublisher
