#include "copr_publisher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

QString CoprProfile::packagerHeader() const {
    const QString name = maintainerName.trimmed().isEmpty() ? username.trimmed() : maintainerName.trimmed();
    const QString mail = maintainerEmail.trimmed();
    if (!name.isEmpty() && !mail.isEmpty())
        return QString("%1 <%2>").arg(name, mail);
    if (!name.isEmpty())
        return name;
    return QStringLiteral("Parcel User <parcel@localhost>");
}

QString CoprProfile::normalizedCoprUrl() const {
    QString u = coprUrl.trimmed();
    if (u.isEmpty())
        u = QStringLiteral("https://copr.fedorainfracloud.org");
    while (u.endsWith('/'))
        u.chop(1);
    return u;
}

QVariantMap CoprProfile::toVariantMap() const {
    return {
        {"username", username},
        {"login", login},
        {"token", token},
        {"hasToken", !token.trimmed().isEmpty()},
        {"coprUrl", normalizedCoprUrl()},
        {"defaultProject", defaultProject.isEmpty() ? QStringLiteral("parcel-apps") : defaultProject},
        {"chroots", chroots},
        {"maintainerName", maintainerName},
        {"maintainerEmail", maintainerEmail},
        {"verified", verified},
        {"lastVerifiedAt", lastVerifiedAt},
        {"backupPath", backupPath},
        {"hasCredentials", hasCredentials()},
    };
}

QVariantMap CoprImportResult::toVariantMap() const {
    return {
        {"ok", ok},
        {"error", error},
        {"profile", profile.toVariantMap()},
    };
}

namespace CoprPublisher {

namespace {

bool writeSecretFile(const QString &path, const QByteArray &data, QString *error) {
    const QFileInfo fi(path);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (error) *error = QString("Could not create directory %1").arg(fi.absolutePath());
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QString("Could not open %1 for writing").arg(path);
        return false;
    }
    if (f.write(data) < 0 || !f.commit()) {
        if (error) *error = QString("Could not save %1").arg(path);
        return false;
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

QJsonObject profileToJson(const CoprProfile &p) {
    QJsonObject obj;
    obj["version"] = 1;
    obj["username"] = p.username.trimmed();
    obj["login"] = p.login.trimmed();
    obj["token"] = p.token.trimmed();
    obj["coprUrl"] = p.normalizedCoprUrl();
    obj["defaultProject"] = p.defaultProject.trimmed().isEmpty()
                                ? QStringLiteral("parcel-apps")
                                : p.defaultProject.trimmed();
    QJsonArray ch;
    for (const QString &c : p.chroots) {
        if (!c.trimmed().isEmpty())
            ch.append(c.trimmed());
    }
    obj["chroots"] = ch;
    obj["maintainerName"] = p.maintainerName.trimmed();
    obj["maintainerEmail"] = p.maintainerEmail.trimmed();
    obj["verified"] = p.verified;
    obj["lastVerifiedAt"] = p.lastVerifiedAt;
    obj["backupPath"] = p.backupPath;
    return obj;
}

CoprProfile profileFromJson(const QJsonObject &obj) {
    CoprProfile p;
    p.username = obj.value("username").toString().trimmed();
    p.login = obj.value("login").toString().trimmed();
    p.token = obj.value("token").toString().trimmed();
    const QString url = obj.value("coprUrl").toString().trimmed();
    if (!url.isEmpty())
        p.coprUrl = url;
    const QString proj = obj.value("defaultProject").toString().trimmed();
    if (!proj.isEmpty())
        p.defaultProject = proj;
    for (const auto &v : obj.value("chroots").toArray()) {
        const QString c = v.toString().trimmed();
        if (!c.isEmpty() && !p.chroots.contains(c))
            p.chroots.append(c);
    }
    p.maintainerName = obj.value("maintainerName").toString().trimmed();
    p.maintainerEmail = obj.value("maintainerEmail").toString().trimmed();
    p.verified = obj.value("verified").toBool(false);
    p.lastVerifiedAt = obj.value("lastVerifiedAt").toString();
    p.backupPath = obj.value("backupPath").toString();
    return p;
}

} // namespace

QString defaultCoprConfigPath(const QString &homeDir) {
    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    return home + QStringLiteral("/.config/copr");
}

QString profileFilePath(const QString &dataDir) {
    return QDir(dataDir).filePath(QStringLiteral("copr_profile.json"));
}

QString defaultBackupFilePath(const QString &dataDir) {
    return QDir(dataDir).filePath(QStringLiteral("copr-credentials-backup.json"));
}

QStringList defaultChrootsForFedora(const QString &fedoraVersion) {
    bool ok = false;
    const int ver = fedoraVersion.trimmed().toInt(&ok);
    if (ok && ver >= 39 && ver <= 60) {
        return {
            QString("fedora-%1-x86_64").arg(ver),
            QStringLiteral("fedora-rawhide-x86_64"),
        };
    }
    return {
        QStringLiteral("fedora-42-x86_64"),
        QStringLiteral("fedora-rawhide-x86_64"),
    };
}

QString sanitizeProjectName(const QString &raw) {
    QString s = raw.trimmed().toLower();
    s.replace(QRegularExpression(R"([^a-z0-9._-]+)"), QStringLiteral("-"));
    while (s.startsWith('-') || s.startsWith('.'))
        s.remove(0, 1);
    while (s.endsWith('-') || s.endsWith('.'))
        s.chop(1);
    return s;
}

CoprProfile parseCoprConfigText(const QString &iniText, const CoprProfile &base) {
    CoprProfile out = base;
    for (const QString &rawLine : iniText.split('\n')) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';') || line.startsWith('['))
            continue;
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed().toLower();
        QString val = line.mid(eq + 1).trimmed();
        if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith('\'') && val.endsWith('\''))) {
            if (val.size() >= 2)
                val = val.mid(1, val.size() - 2);
        }
        if (key == "login")
            out.login = val;
        else if (key == "username")
            out.username = val;
        else if (key == "token")
            out.token = val;
        else if (key == "copr_url")
            out.coprUrl = val;
    }
    if (out.username.isEmpty() && !out.login.isEmpty())
        out.username = out.login;
    return out;
}

QString formatCoprConfigText(const CoprProfile &profile) {
    return QString("[copr-cli]\n"
                   "login = %1\n"
                   "username = %2\n"
                   "token = %3\n"
                   "copr_url = %4\n"
                   "# expiration date: managed by Parcel\n")
        .arg(profile.login.trimmed(),
             profile.username.trimmed(),
             profile.token.trimmed(),
             profile.normalizedCoprUrl());
}

CoprProfile loadProfile(const QString &dataDir, const QString &homeDir) {
    CoprProfile p;
    QFile f(profileFilePath(dataDir));
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject())
            p = profileFromJson(doc.object());
    }

    // Auto-detect existing ~/.config/copr credentials if Parcel doesn't have credentials saved yet.
    if (!p.hasCredentials()) {
        QFile cf(defaultCoprConfigPath(homeDir));
        if (cf.exists() && cf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const CoprProfile fromIni = parseCoprConfigText(QString::fromUtf8(cf.readAll()), p);
            if (fromIni.hasCredentials())
                p = fromIni;
        }
    }
    return p;
}

bool saveProfile(const QString &dataDir,
                 const CoprProfile &profile,
                 QString *error,
                 const QString &homeDir) {
    CoprProfile toSave = profile;
    if (toSave.defaultProject.trimmed().isEmpty())
        toSave.defaultProject = QStringLiteral("parcel-apps");

    // 1. Write ~/.config/copr (0600) when credentials are present so copr-cli & Parcel stay in sync.
    if (toSave.hasCredentials()) {
        if (!writeSecretFile(defaultCoprConfigPath(homeDir),
                             formatCoprConfigText(toSave).toUtf8(),
                             error)) {
            return false;
        }
        if (toSave.backupPath.isEmpty())
            toSave.backupPath = defaultBackupFilePath(dataDir);
        exportCredentialsBundle(toSave, toSave.backupPath);
    }

    // 2. Write Parcel's copr_profile.json (0600).
    const QJsonDocument doc(profileToJson(toSave));
    return writeSecretFile(profileFilePath(dataDir), doc.toJson(QJsonDocument::Indented), error);
}

bool clearProfile(const QString &dataDir, bool alsoRemoveCoprConfig, const QString &homeDir) {
    bool ok = true;
    if (QFile::exists(profileFilePath(dataDir)))
        ok = QFile::remove(profileFilePath(dataDir)) && ok;
    if (alsoRemoveCoprConfig && QFile::exists(defaultCoprConfigPath(homeDir)))
        ok = QFile::remove(defaultCoprConfigPath(homeDir)) && ok;
    return ok;
}

bool exportCredentialsBundle(const CoprProfile &profile,
                             const QString &destFilePath,
                             QString *error) {
    if (!profile.hasCredentials()) {
        if (error) *error = QStringLiteral("No COPR credentials configured to export.");
        return false;
    }
    QJsonObject bundle = profileToJson(profile);
    bundle["bundleType"] = QStringLiteral("parcel-copr-credentials");
    bundle["coprIni"] = formatCoprConfigText(profile);
    return writeSecretFile(destFilePath,
                           QJsonDocument(bundle).toJson(QJsonDocument::Indented),
                           error);
}

CoprImportResult importCredentialsBundle(const QString &bundleFilePath,
                                         const QString &dataDir,
                                         const QString &homeDir) {
    CoprImportResult res;
    QFile f(bundleFilePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        res.error = QString("Could not read credentials file: %1").arg(bundleFilePath);
        return res;
    }
    const QByteArray raw = f.readAll();

    // Accept either a Parcel JSON bundle OR a raw ~/.config/copr INI file!
    QJsonParseError jerr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &jerr);
    CoprProfile imported;
    if (jerr.error == QJsonParseError::NoError && doc.isObject()) {
        imported = profileFromJson(doc.object());
    } else {
        imported = parseCoprConfigText(QString::fromUtf8(raw));
    }

    if (!imported.hasCredentials()) {
        res.error = QStringLiteral("File did not contain valid Fedora COPR credentials (username, login, token).");
        return res;
    }
    imported.verified = false;
    imported.backupPath = bundleFilePath;

    QString saveErr;
    if (!saveProfile(dataDir, imported, &saveErr, homeDir)) {
        res.error = saveErr;
        return res;
    }
    res.ok = true;
    res.profile = imported;
    return res;
}

QByteArray basicAuthHeader(const CoprProfile &profile) {
    const QByteArray raw = (profile.login.trimmed() + ":" + profile.token.trimmed()).toUtf8();
    return QByteArrayLiteral("Basic ") + raw.toBase64();
}

} // namespace CoprPublisher
