#include "package_inspector.h"

#include "menu_manager.h"
#include "parsers.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <cstring>

QVariantMap ArchiveMetadata::toVariantMap() const {
    return {
        {"valid", valid},
        {"kind", QStringLiteral("archive")},
        {"appName", appName},
        {"slug", slug},
        {"version", version},
        {"summary", summary},
        {"topDir", topDir},
        {"mainExecutable", mainExecutable},
        {"cliExecutable", cliExecutable},
        {"iconRelpath", iconRelpath},
        {"asarRelpath", asarRelpath},
        {"asarIconEntry", asarIconEntry},
        {"hasChromeSandbox", hasChromeSandbox},
        {"chromeSandboxRelpath", chromeSandboxRelpath},
        {"urlScheme", urlScheme},
        {"desktopName", desktopName},
        {"homepageUrl", homepageUrl},
        {"githubRepo", githubRepo},
        {"updateFeedUrl", updateFeedUrl},
        {"error", error},
    };
}

QVariantMap DebMetadata::toVariantMap() const {
    return {
        {"valid", valid},
        {"kind", QStringLiteral("deb")},
        {"packageName", packageName},
        {"appName", packageName},
        {"slug", slug},
        {"version", version},
        {"summary", summary},
        {"architecture", architecture},
        {"homepage", homepage},
        {"homepageUrl", homepage},
        {"hasChromeSandbox", hasChromeSandbox},
        {"chromeSandboxPaths", chromeSandboxPaths},
        {"desktopFiles", desktopFiles},
        {"error", error},
    };
}

QVariantMap RpmMetadata::toVariantMap() const {
    return {
        {"valid", valid},
        {"kind", QStringLiteral("rpm")},
        {"packageName", packageName},
        {"appName", packageName},
        {"slug", slug},
        {"version", version},
        {"summary", summary},
        {"architecture", architecture},
        {"homepage", homepage},
        {"homepageUrl", homepage},
        {"hasChromeSandbox", hasChromeSandbox},
        {"chromeSandboxPaths", chromeSandboxPaths},
        {"desktopFiles", desktopFiles},
        {"error", error},
    };
}

QVariantMap FlatpakMetadata::toVariantMap() const {
    return {
        {"valid", valid},
        {"kind", isRef ? QStringLiteral("flatpakref") : QStringLiteral("flatpakbundle")},
        {"isRef", isRef},
        {"isRuntime", isRuntime},
        {"appId", appId},
        {"appName", appName},
        {"slug", slug},
        {"version", version},
        {"branch", branch},
        {"architecture", architecture},
        {"runtime", runtime},
        {"command", command},
        {"summary", summary},
        {"homepage", homepage},
        {"homepageUrl", homepage},
        {"runtimeRepo", runtimeRepo},
        {"refUrl", refUrl},
        {"ref", ref},
        {"error", error},
    };
}

QVariantMap ElfDependencyReport::toVariantMap() const {
    return {
        {"scanned", scanned},
        {"elfFileCount", elfFileCount},
        {"neededSonames", neededSonames},
        {"rpmDepends", rpmDepends},
        {"missingLibraries", missingLibraries},
    };
}

QVariantMap ChecksumResult::toVariantMap() const {
    return {
        {"ok", ok},
        {"verified", verified},
        {"mismatch", mismatch},
        {"actualSha256", actualSha256},
        {"expectedSha256", expectedSha256},
        {"checksumSource", checksumSource},
        {"summary", summary},
    };
}

QVariantMap LintReport::toVariantMap() const {
    return {
        {"ok", ok},
        {"rpmlintAvailable", rpmlintAvailable},
        {"errors", errors},
        {"warnings", warnings},
        {"info", info},
        {"rawOutput", rawOutput},
    };
}

namespace PackageInspector {

namespace {

bool isValidPublicUrl(const QString &url) {
    const QString u = url.trimmed();
    if (!u.startsWith("http://") && !u.startsWith("https://"))
        return false;
    if (u.contains("{{") || u.contains('*'))
        return false;
    const QString host = QUrl(u).host().toLower();
    static const QSet<QString> kPlaceholders = {
        "example.com", "www.example.com", "localhost", "127.0.0.1", "0.0.0.0"
    };
    if (host.isEmpty() || kPlaceholders.contains(host) || host.endsWith(".local"))
        return false;
    return true;
}

QString sanitizePkgVer(const QString &raw) {
    QString v = raw.trimmed();
    if ((v.startsWith('v') || v.startsWith('V')) && v.size() > 1 && v[1].isDigit())
        v = v.mid(1);
    static const QRegularExpression verRe(R"((\d+(?:\.\d+){1,3}))");
    if (auto m = verRe.match(v); m.hasMatch())
        return m.captured(1);
    static const QRegularExpression cleanRe(R"([^0-9A-Za-z._])");
    v.replace(cleanRe, ".");
    while (v.startsWith('.')) v.remove(0, 1);
    while (v.endsWith('.')) v.chop(1);
    return v.isEmpty() ? QStringLiteral("1.0.0") : v;
}

QPair<QString, QString> extractPkgJsonUrls(const QJsonObject &pkg) {
    QString homepage;
    QString githubRepo;

    const QString rawHome = pkg.value("homepage").toString().trimmed();
    if (isValidPublicUrl(rawHome)) {
        homepage = rawHome;
        const QString gh = Parsers::parseGithubRepoReference(homepage);
        if (!gh.isEmpty())
            githubRepo = gh;
    }

    QString repoUrl;
    const QJsonValue repoVal = pkg.value("repository");
    if (repoVal.isString())
        repoUrl = repoVal.toString().trimmed();
    else if (repoVal.isObject())
        repoUrl = repoVal.toObject().value("url").toString().trimmed();

    if (repoUrl.startsWith("git+"))
        repoUrl = repoUrl.mid(4);
    if (!repoUrl.isEmpty()) {
        const QString gh = Parsers::parseGithubRepoReference(repoUrl);
        if (!gh.isEmpty())
            githubRepo = gh;
        if (homepage.isEmpty() && isValidPublicUrl(repoUrl))
            homepage = repoUrl;
    }
    return {homepage, githubRepo};
}

QPair<QString, QString> extractProductJsonUrls(const QJsonObject &prod) {
    QString homepage;
    QString updateFeed;

    const QString upd = prod.value("updateUrl").toString().trimmed();
    if (isValidPublicUrl(upd))
        updateFeed = upd;

    for (const char *key : {"downloadUrl", "homepageUrl", "releaseNotesUrl", "documentationUrl", "supportUrl"}) {
        const QString val = prod.value(QLatin1String(key)).toString().trimmed();
        if (isValidPublicUrl(val)) {
            const QUrl u(val);
            homepage = u.scheme() + "://" + u.host();
            break;
        }
    }

    if (homepage.isEmpty()) {
        static const QSet<QString> kSkipHosts = {
            "github.com", "raw.githubusercontent.com", "avatars.githubusercontent.com",
            "nodejs.org", "open-vsx.org", "aka.ms", "gh.io", "portal.azure.com",
            "accounts.google.com", "login.microsoftonline.com", "one.google.com"
        };
        const QString blob = QString::fromUtf8(QJsonDocument(prod).toJson(QJsonDocument::Compact));
        static const QRegularExpression urlRe(R"(https?://[^\s"'<>\\]+)");
        auto it = urlRe.globalMatch(blob);
        while (it.hasNext()) {
            const QString u = it.next().captured(0);
            if (!isValidPublicUrl(u))
                continue;
            const QUrl parsed(u);
            const QString host = parsed.host().toLower();
            if (kSkipHosts.contains(host) || host.endsWith(".vscode-cdn.net") ||
                host.endsWith(".vsassets.io") || host.endsWith(".githubusercontent.com")) {
                continue;
            }
            const QString low = u.toLower();
            if (low.contains("/changelog") || low.contains("/docs") ||
                low.contains("/download") || low.contains("/support")) {
                homepage = parsed.scheme() + "://" + parsed.host();
                break;
            }
        }
    }
    return {homepage, updateFeed};
}

quint32 readLe32(const QByteArray &buf, int offset) {
    return (static_cast<quint32>(static_cast<unsigned char>(buf.at(offset)))) |
           (static_cast<quint32>(static_cast<unsigned char>(buf.at(offset + 1))) << 8) |
           (static_cast<quint32>(static_cast<unsigned char>(buf.at(offset + 2))) << 16) |
           (static_cast<quint32>(static_cast<unsigned char>(buf.at(offset + 3))) << 24);
}

bool parseAsarHeaderBuffer(const QByteArray &data, QJsonObject *headerOut, qint64 *baseOffsetOut) {
    if (data.size() < 16)
        return false;
    const quint32 headerSize = readLe32(data, 4);
    const quint32 jsonLen = readLe32(data, 12);
    if (jsonLen == 0 || 16 + static_cast<qint64>(jsonLen) > data.size())
        return false;

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data.mid(16, static_cast<int>(jsonLen)), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    if (headerOut)
        *headerOut = doc.object();
    if (baseOffsetOut)
        *baseOffsetOut = 8 + static_cast<qint64>(headerSize);
    return true;
}

bool lookupAsarNode(const QJsonObject &header, const QString &entryPath, qint64 *offsetOut, qint64 *sizeOut) {
    QJsonObject node = header;
    const QStringList parts = entryPath.split('/', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QJsonObject files = node.value("files").toObject();
        if (!files.contains(part))
            return false;
        node = files.value(part).toObject();
    }
    if (!node.contains("offset") || !node.contains("size"))
        return false;
    bool okOff = false;
    const qint64 off = node.value("offset").toVariant().toLongLong(&okOff);
    const qint64 sz = node.value("size").toVariant().toLongLong();
    if (!okOff || off < 0 || sz < 0)
        return false;
    if (offsetOut) *offsetOut = off;
    if (sizeOut) *sizeOut = sz;
    return true;
}

struct ArchiveEntry {
    QString rawPath;
    QString relPath;
    bool isFile = false;
    bool isExec = false;
    qint64 size = 0;
};

QString stripLeadingDotSlash(QString p) {
    while (p.startsWith("./"))
        p.remove(0, 2);
    while (p.startsWith('/'))
        p.remove(0, 1);
    while (p.endsWith('/'))
        p.chop(1);
    return p;
}

QString detectTopDir(const QStringList &rawPaths) {
    QSet<QString> roots;
    for (const QString &raw : rawPaths) {
        const QString clean = stripLeadingDotSlash(raw);
        if (clean.isEmpty())
            continue;
        const int slash = clean.indexOf('/');
        const QString first = (slash >= 0) ? clean.left(slash) : clean;
        roots.insert(first);
        if (roots.size() > 1)
            return {};
    }
    if (roots.size() == 1) {
        const QString root = *roots.begin();
        const QString prefix = root + "/";
        for (const QString &raw : rawPaths) {
            if (stripLeadingDotSlash(raw).startsWith(prefix))
                return root;
        }
    }
    return {};
}

QString relWithoutTop(const QString &raw, const QString &topDir) {
    const QString clean = stripLeadingDotSlash(raw);
    if (!topDir.isEmpty() && clean.startsWith(topDir + "/"))
        return clean.mid(topDir.size() + 1);
    return clean;
}

QString stripArchiveSuffix(const QString &filename) {
    const QString lower = filename.toLower();
    for (const char *ext : {".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst", ".tgz", ".txz", ".tbz2", ".zip"}) {
        const QString s = QLatin1String(ext);
        if (lower.endsWith(s))
            return filename.left(filename.size() - s.size());
    }
    return QFileInfo(filename).completeBaseName();
}

QString findArchiverTool() {
    QString tool = QStandardPaths::findExecutable("bsdtar");
    if (!tool.isEmpty())
        return tool;
    return QStandardPaths::findExecutable("tar");
}

struct ArMember {
    QString name;
    QByteArray data;
};

bool readArArchive(const QString &debPath, QVector<ArMember> *membersOut, QString *error) {
    QFile f(debPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QString("Could not open %1: %2").arg(debPath, f.errorString());
        return false;
    }
    if (f.read(8) != QByteArray("!<arch>\n", 8)) {
        if (error) *error = QString("%1 is not a valid .deb (ar) archive").arg(QFileInfo(debPath).fileName());
        return false;
    }
    while (!f.atEnd()) {
        const QByteArray hdr = f.read(60);
        if (hdr.size() < 60)
            break;
        QString name = QString::fromLatin1(hdr.left(16)).trimmed();
        while (name.endsWith('/'))
            name.chop(1);
        const QString sizeStr = QString::fromLatin1(hdr.mid(48, 10)).trimmed();
        bool ok = false;
        const qint64 sz = sizeStr.toLongLong(&ok);
        if (!ok || sz < 0)
            break;
        const QByteArray data = f.read(sz);
        if (sz % 2 == 1)
            f.read(1);
        if (membersOut)
            membersOut->append({name, data});
    }
    return true;
}

bool extractTarBytes(const QByteArray &data, const QString &destDir, QString *error) {
    if (!QDir().mkpath(destDir)) {
        if (error) *error = QString("Could not create %1").arg(destDir);
        return false;
    }
    const QString tool = findArchiverTool();
    if (tool.isEmpty()) {
        if (error) *error = QStringLiteral("bsdtar or tar is not installed");
        return false;
    }
    QProcess proc;
    proc.start(tool, {"-xf", "-", "-C", destDir});
    if (!proc.waitForStarted(5000)) {
        if (error) *error = QStringLiteral("Failed to start archive extractor");
        return false;
    }
    proc.write(data);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(60000) || proc.exitCode() != 0) {
        if (error) *error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return false;
    }
    return true;
}

QStringList listTarBytes(const QByteArray &data) {
    const QString tool = findArchiverTool();
    if (tool.isEmpty())
        return {};
    QProcess proc;
    proc.start(tool, {"-tf", "-"});
    if (!proc.waitForStarted(5000))
        return {};
    proc.write(data);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(30000) || proc.exitCode() != 0)
        return {};
    return QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
}

QHash<QString, QString> parseDebControl(const QString &text) {
    QHash<QString, QString> fields;
    QString lastKey;
    for (const QString &line : text.split('\n')) {
        if (line.trimmed().isEmpty())
            continue;
        if ((line.startsWith(' ') || line.startsWith('\t')) && !lastKey.isEmpty()) {
            fields[lastKey] = fields.value(lastKey) + "\n" + line.trimmed();
        } else {
            const int colon = line.indexOf(':');
            if (colon > 0) {
                lastKey = line.left(colon).trimmed().toLower();
                fields[lastKey] = line.mid(colon + 1).trimmed();
            }
        }
    }
    return fields;
}

bool isStrictlyWithin(const QString &path, const QString &parent) {
    const QString canonParent = QFileInfo(parent).canonicalFilePath();
    const QString canonPath = QFileInfo(path).canonicalFilePath();
    if (canonParent.isEmpty() || canonPath.isEmpty()) {
        const QString cleanP = QDir::cleanPath(parent);
        const QString cleanT = QDir::cleanPath(path);
        return cleanT != cleanP && cleanT.startsWith(cleanP + "/");
    }
    return canonPath != canonParent && canonPath.startsWith(canonParent + "/");
}

void copyDirectoryRecursive(const QString &srcDir, const QString &dstDir) {
    QDir().mkpath(dstDir);
    QDirIterator it(srcDir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString rel = QDir(srcDir).relativeFilePath(fi.absoluteFilePath());
        const QString target = QDir(dstDir).filePath(rel);
        if (fi.isDir() && !fi.isSymLink()) {
            QDir().mkpath(target);
        } else {
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            if (fi.isSymLink())
                QFile::link(fi.symLinkTarget(), target);
            else
                QFile::copy(fi.absoluteFilePath(), target);
        }
    }
}

QString deriveSlugFromAppId(const QString &appId) {
    const QStringList parts = appId.split('.', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return Parsers::sanitizeSlug(appId);
    static const QSet<QString> kGenericTail = {
        "app", "client", "desktop", "linux", "gui", "gtk", "qt", "application"
    };
    static const QSet<QString> kGenericOrg = {
        "org", "com", "io", "net", "dev", "me", "co", "flathub", "github", "gitlab", "freedesktop", "gnome", "kde"
    };
    const QString last = parts.last();
    if (parts.size() >= 2 && kGenericTail.contains(last.toLower()) && !kGenericOrg.contains(parts[parts.size() - 2].toLower()))
        return Parsers::sanitizeSlug(parts[parts.size() - 2] + "-" + last);
    return Parsers::sanitizeSlug(last);
}

QString deriveDisplayNameFromAppId(const QString &appId) {
    const QStringList parts = appId.split('.', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return appId;
    static const QSet<QString> kGenericTail = {
        "app", "client", "desktop", "linux", "gui", "gtk", "qt", "application"
    };
    static const QSet<QString> kGenericOrg = {
        "org", "com", "io", "net", "dev", "me", "co", "flathub", "github", "gitlab", "freedesktop"
    };
    QString base = parts.last();
    if (parts.size() >= 2 && kGenericTail.contains(base.toLower()) && !kGenericOrg.contains(parts[parts.size() - 2].toLower()))
        base = parts[parts.size() - 2];
    if (!base.isEmpty() && base[0].isLower())
        base[0] = base[0].toUpper();
    return base;
}

QString stripAppPrefix(QString cmd) {
    cmd = cmd.trimmed();
    if (cmd.startsWith("/app/"))
        cmd = cmd.mid(5);
    while (cmd.startsWith('/'))
        cmd.remove(0, 1);
    return cmd;
}

} // namespace

FlatpakMetadata inspectFlatpakBundle(const QString &flatpakPath) {
    FlatpakMetadata meta;
    meta.isRef = false;
    const QFileInfo fi(flatpakPath);
    if (!fi.exists() || !fi.isFile()) {
        meta.error = QString("File not found: %1").arg(flatpakPath);
        return meta;
    }

    QFile f(flatpakPath);
    if (!f.open(QIODevice::ReadOnly)) {
        meta.error = QString("Could not open %1: %2").arg(fi.fileName(), f.errorString());
        return meta;
    }

    // Read the GVariant bundle header (stored uncompressed before the XZ-compressed OSTree static delta).
    const QByteArray raw = f.read(256 * 1024);
    static const QByteArray kFlatpakMagic("flatpak\0", 8);
    if (raw.size() < 16 || !raw.startsWith(kFlatpakMagic)) {
        meta.error = QString("Not a valid Flatpak bundle (missing flatpak header): %1").arg(fi.fileName());
        return meta;
    }

    static const QByteArray kXzMagic("\xFD" "7zXZ\0", 6);
    const int xzPos = raw.indexOf(kXzMagic);
    const QByteArray header = (xzPos > 0) ? raw.left(xzPos) : raw;

    // 1. Parse [Application] or [Runtime] INI metadata block stored inside the header.
    int iniPos = header.indexOf("[Application]");
    if (iniPos < 0)
        iniPos = header.indexOf("[Runtime]");
    if (iniPos >= 0) {
        int iniEnd = header.indexOf('\0', iniPos);
        if (iniEnd < 0)
            iniEnd = header.size();
        const QString iniText = QString::fromUtf8(header.mid(iniPos, iniEnd - iniPos));
        QString section;
        for (const QString &rawLine : iniText.split('\n')) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            if (line.startsWith('[') && line.endsWith(']')) {
                section = line;
                if (section == QLatin1String("[Runtime]"))
                    meta.isRuntime = true;
                continue;
            }
            const int eq = line.indexOf('=');
            if (eq <= 0)
                continue;
            const QString key = line.left(eq).trimmed();
            const QString val = line.mid(eq + 1).trimmed();
            if (section == QLatin1String("[Application]") || section == QLatin1String("[Runtime]")) {
                if (key == "name") meta.appId = val;
                else if (key == "runtime") meta.runtime = val;
                else if (key == "command") meta.command = val;
            }
        }
    }

    // 2. Parse OSTree ref string (app/<id>/<arch>/<branch> or runtime/<id>/<arch>/<branch>).
    const QString headerLatin = QString::fromLatin1(header);
    static const QRegularExpression refRe(R"((app|runtime)/([A-Za-z0-9_]+(?:\.[A-Za-z0-9_-]+)+)/([A-Za-z0-9_-]+)/([A-Za-z0-9._-]+))");
    if (const auto m = refRe.match(headerLatin); m.hasMatch()) {
        meta.ref = m.captured(0);
        meta.isRuntime = (m.captured(1) == QLatin1String("runtime"));
        if (meta.appId.isEmpty())
            meta.appId = m.captured(2);
        meta.architecture = m.captured(3);
        meta.branch = m.captured(4);
    }

    // 3. Parse optional runtime-repo URL.
    static const QRegularExpression repoUrlRe(R"(https?://[A-Za-z0-9._~:/?#\[\]@!$&'()*+,;=%-]+\.flatpakrepo)");
    if (const auto m = repoUrlRe.match(headerLatin); m.hasMatch())
        meta.runtimeRepo = m.captured(0);

    // 4. Fallback to filename parsing if header was minimal.
    if (meta.appId.isEmpty()) {
        const auto parsed = Parsers::parseLocalPackageFile(flatpakPath);
        if (parsed.valid)
            meta.appId = parsed.name;
    }

    if (meta.appId.isEmpty()) {
        meta.error = QString("Could not determine Flatpak application ID in %1").arg(fi.fileName());
        return meta;
    }

    meta.slug = deriveSlugFromAppId(meta.appId);
    meta.appName = deriveDisplayNameFromAppId(meta.appId);
    meta.version = Parsers::extractVersionFromText(fi.fileName());
    if (meta.version.isEmpty() && !meta.branch.isEmpty() &&
        meta.branch != QLatin1String("stable") && meta.branch != QLatin1String("master")) {
        meta.version = meta.branch;
    }
    if (meta.architecture.isEmpty())
        meta.architecture = Parsers::hostArch();
    if (meta.branch.isEmpty())
        meta.branch = QStringLiteral("stable");
    meta.summary = meta.appName + QStringLiteral(" (Flatpak bundle)");
    meta.valid = true;
    return meta;
}

FlatpakMetadata inspectFlatpakRef(const QString &refPath) {
    FlatpakMetadata meta;
    meta.isRef = true;
    const QFileInfo fi(refPath);
    if (!fi.exists() || !fi.isFile()) {
        meta.error = QString("File not found: %1").arg(refPath);
        return meta;
    }

    QFile f(refPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        meta.error = QString("Could not open %1: %2").arg(fi.fileName(), f.errorString());
        return meta;
    }

    const QString text = QString::fromUtf8(f.read(64 * 1024));
    bool inSection = false;
    for (const QString &rawLine : text.split('\n')) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[') && line.endsWith(']')) {
            inSection = (line == QLatin1String("[Flatpak Ref]"));
            continue;
        }
        if (!inSection)
            continue;
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString val = line.mid(eq + 1).trimmed();
        if (key == "Name") meta.appId = val;
        else if (key == "Title") meta.appName = val;
        else if (key == "Branch") meta.branch = val;
        else if (key == "Url") meta.refUrl = val;
        else if (key == "RuntimeRepo") meta.runtimeRepo = val;
        else if (key == "Comment") meta.summary = val;
        else if (key == "Homepage") meta.homepage = val;
        else if (key == "IsRuntime") meta.isRuntime = (val.compare("true", Qt::CaseInsensitive) == 0);
    }

    if (meta.appId.isEmpty()) {
        meta.error = QString("Missing Name= in [Flatpak Ref] section of %1").arg(fi.fileName());
        return meta;
    }

    meta.slug = deriveSlugFromAppId(meta.appId);
    if (meta.appName.isEmpty())
        meta.appName = deriveDisplayNameFromAppId(meta.appId);
    if (meta.branch.isEmpty())
        meta.branch = QStringLiteral("stable");
    meta.architecture = Parsers::hostArch();
    meta.ref = QString("%1/%2/%3/%4")
                   .arg(meta.isRuntime ? QStringLiteral("runtime") : QStringLiteral("app"),
                        meta.appId, meta.architecture, meta.branch);
    if (meta.summary.isEmpty())
        meta.summary = meta.appName + QStringLiteral(" (Flatpak reference)");
    meta.valid = true;
    return meta;
}

QPair<QString, QString> parseAppUpdateYml(const QString &text) {
    QHash<QString, QString> fields;
    for (const QString &rawLine : text.split('\n')) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        const QString k = line.left(colon).trimmed().toLower();
        QString v = line.mid(colon + 1).trimmed();
        if ((v.startsWith('\'') && v.endsWith('\'')) || (v.startsWith('"') && v.endsWith('"'))) {
            if (v.size() >= 2)
                v = v.mid(1, v.size() - 2);
        }
        fields.insert(k, v);
    }

    const QString provider = fields.value("provider").toLower();
    QString feedUrl;
    QString githubRepo;
    if (provider == "github") {
        const QString owner = fields.value("owner");
        const QString repo = fields.value("repo");
        if (!owner.isEmpty() && !repo.isEmpty())
            githubRepo = owner + "/" + repo;
    } else if (isValidPublicUrl(fields.value("url"))) {
        feedUrl = fields.value("url");
    }
    return {feedUrl, githubRepo};
}

QByteArray extractAsarEntry(const QString &asarPath, const QString &entryPath, QString *error) {
    QFile f(asarPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return {};
    }
    const QByteArray prefix = f.read(16);
    if (prefix.size() < 16) {
        if (error) *error = QStringLiteral("Truncated ASAR header");
        return {};
    }
    const quint32 headerSize = readLe32(prefix, 4);
    const quint32 jsonLen = readLe32(prefix, 12);

    const QByteArray jsonBytes = f.read(static_cast<qint64>(jsonLen));
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Invalid ASAR header JSON");
        return {};
    }
    qint64 off = 0, sz = 0;
    if (!lookupAsarNode(doc.object(), entryPath, &off, &sz)) {
        if (error) *error = QString("ASAR entry not found: %1").arg(entryPath);
        return {};
    }
    const qint64 baseOffset = 8 + static_cast<qint64>(headerSize);
    if (!f.seek(baseOffset + off)) {
        if (error) *error = QStringLiteral("Failed to seek inside ASAR");
        return {};
    }
    return f.read(sz);
}

DirMetadataHints inspectInstalledDirMetadata(const QString &installDir) {
    DirMetadataHints hints;
    QDir dir(installDir);
    if (!dir.exists())
        return hints;

    for (const char *rel : {"resources/app-update.yml", "app-update.yml"}) {
        QFile f(dir.filePath(QLatin1String(rel)));
        if (f.exists() && f.open(QIODevice::ReadOnly)) {
            const auto pair = parseAppUpdateYml(QString::fromUtf8(f.readAll()));
            if (!pair.first.isEmpty()) hints.updateFeedUrl = pair.first;
            if (!pair.second.isEmpty()) hints.githubRepo = pair.second;
            break;
        }
    }

    {
        QFile prodFile(dir.filePath("resources/app/product.json"));
        if (prodFile.exists() && prodFile.open(QIODevice::ReadOnly)) {
            const QJsonObject prod = QJsonDocument::fromJson(prodFile.readAll()).object();
            const auto pair = extractProductJsonUrls(prod);
            if (!pair.first.isEmpty() && hints.homepageUrl.isEmpty()) hints.homepageUrl = pair.first;
            if (!pair.second.isEmpty() && hints.updateFeedUrl.isEmpty()) hints.updateFeedUrl = pair.second;
        }
    }

    {
        QFile pkgFile(dir.filePath("resources/app/package.json"));
        if (pkgFile.exists() && pkgFile.open(QIODevice::ReadOnly)) {
            const QJsonObject pkg = QJsonDocument::fromJson(pkgFile.readAll()).object();
            const auto pair = extractPkgJsonUrls(pkg);
            if (!pair.first.isEmpty() && hints.homepageUrl.isEmpty()) hints.homepageUrl = pair.first;
            if (!pair.second.isEmpty() && hints.githubRepo.isEmpty()) hints.githubRepo = pair.second;
        }
    }

    const QString asarPath = dir.filePath("resources/app.asar");
    if (QFileInfo::exists(asarPath) && (hints.homepageUrl.isEmpty() || hints.githubRepo.isEmpty())) {
        const QByteArray raw = extractAsarEntry(asarPath, "package.json");
        if (!raw.isEmpty()) {
            const QJsonObject pkg = QJsonDocument::fromJson(raw).object();
            const auto pair = extractPkgJsonUrls(pkg);
            if (!pair.first.isEmpty() && hints.homepageUrl.isEmpty()) hints.homepageUrl = pair.first;
            if (!pair.second.isEmpty() && hints.githubRepo.isEmpty()) hints.githubRepo = pair.second;
        }
    }

    return hints;
}

ArchiveMetadata inspectArchive(const QString &archivePath) {
    ArchiveMetadata meta;
    const QFileInfo fi(archivePath);
    if (!fi.exists() || !fi.isFile()) {
        meta.error = QString("Archive not found: %1").arg(archivePath);
        return meta;
    }

    const QString tool = findArchiverTool();
    if (tool.isEmpty()) {
        meta.error = QStringLiteral("bsdtar or tar is required to inspect archives");
        return meta;
    }

    // `bsdtar -tvf` lists mode, size, and path cleanly for tar.* AND .zip archives.
    QProcess listProc;
    listProc.start(tool, {"-tvf", archivePath});
    if (!listProc.waitForFinished(25000) || listProc.exitCode() != 0) {
        meta.error = QString("Could not list archive contents: %1")
                         .arg(QString::fromUtf8(listProc.readAllStandardError()).trimmed());
        return meta;
    }

    const QStringList lines = QString::fromUtf8(listProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    QVector<ArchiveEntry> entries;
    QStringList rawPaths;

    // Example bsdtar -tvf line:
    // -rwxr-xr-x  0 user group 1234567 Nov 29 12:00 MyApp-1.0/myapp
    // drwxr-xr-x  0 user group       0 Nov 29 12:00 MyApp-1.0/
    static const QRegularExpression tvLineRe(
        R"(^([\-dlcbps])([rwxstST\-]{9})\S*\s+\S+\s+\S+\s+\S+\s+(\d+)\s+\S+\s+\S+\s+\S+\s+(.+)$)");

    for (const QString &line : lines) {
        const auto m = tvLineRe.match(line);
        if (!m.hasMatch())
            continue;
        const QString typeChar = m.captured(1);
        const QString perms = m.captured(2);
        const qint64 sz = m.captured(3).toLongLong();
        QString path = m.captured(4);
        if (typeChar == "l") {
            const int arrow = path.indexOf(" -> ");
            if (arrow > 0)
                path = path.left(arrow);
        }
        ArchiveEntry e;
        e.rawPath = path;
        e.isFile = (typeChar == "-");
        e.isExec = perms.contains('x') || perms.contains('s') || perms.contains('S');
        e.size = sz;
        entries.append(e);
        rawPaths.append(path);
    }

    if (entries.isEmpty()) {
        meta.error = QStringLiteral("Archive appears to be empty");
        return meta;
    }

    meta.topDir = detectTopDir(rawPaths);

    QHash<QString, QString> relToRaw;
    for (auto &e : entries) {
        e.relPath = relWithoutTop(e.rawPath, meta.topDir);
        if (e.isFile && !e.relPath.isEmpty())
            relToRaw.insert(e.relPath, e.rawPath);
    }

    // Friendly default app name from archive filename.
    const QString defaultName = stripArchiveSuffix(fi.fileName());
    static const QRegularExpression suffixCleanRe(
        R"((?:[-_. ]+(?:linux|fedora|arch|gnu|x86_64|amd64|x64|arm64|aarch64|v?\d+\.\d+(?:\.\d+)*))+$)",
        QRegularExpression::CaseInsensitiveOption);
    QString friendly = defaultName;
    friendly.remove(suffixCleanRe);
    while (friendly.endsWith('-') || friendly.endsWith('_') || friendly.endsWith(' ') || friendly.endsWith('.'))
        friendly.chop(1);
    meta.appName = friendly.isEmpty() ? defaultName : friendly;
    meta.summary = meta.appName + " Linux application";

    static const QRegularExpression fileVerRe(R"((\d+\.\d+(?:\.\d+)?))");
    if (auto vm = fileVerRe.match(fi.fileName()); vm.hasMatch())
        meta.version = vm.captured(1);

    // 1. Electron chrome-sandbox + single-pass metadata extraction (avoids decompressing large tarballs 4-5x!).
    for (const char *cand : {"chrome-sandbox", "bin/chrome-sandbox"}) {
        if (relToRaw.contains(QLatin1String(cand))) {
            meta.hasChromeSandbox = true;
            meta.chromeSandboxRelpath = QLatin1String(cand);
            break;
        }
    }

    QString updKey;
    for (const char *upd : {"resources/app-update.yml", "app-update.yml"}) {
        const QString key = QLatin1String(upd);
        if (relToRaw.contains(key)) {
            updKey = key;
            break;
        }
    }
    const bool hasProd = relToRaw.contains("resources/app/product.json");
    const bool hasPkg = relToRaw.contains("resources/app/package.json");
    const bool hasAsar = relToRaw.contains("resources/app.asar");

    QStringList wantedRaw;
    if (!updKey.isEmpty()) wantedRaw.append(relToRaw.value(updKey));
    if (hasProd) wantedRaw.append(relToRaw.value("resources/app/product.json"));
    if (hasPkg) wantedRaw.append(relToRaw.value("resources/app/package.json"));
    if (hasAsar) {
        meta.asarRelpath = QStringLiteral("resources/app.asar");
        wantedRaw.append(relToRaw.value("resources/app.asar"));
    }

    QTemporaryDir metaTmp;
    if (!wantedRaw.isEmpty() && metaTmp.isValid()) {
        QProcess exProc;
        QStringList exArgs = {"-xf", archivePath, "-C", metaTmp.path()};
        exArgs.append(wantedRaw);
        exProc.start(tool, exArgs);
        if (exProc.waitForFinished(25000) && exProc.exitCode() == 0) {
            auto readExtracted = [&](const QString &rawMember) -> QByteArray {
                const QString p = QDir(metaTmp.path()).filePath(stripLeadingDotSlash(rawMember));
                QFile f(p);
                return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            };

            if (!updKey.isEmpty()) {
                const QByteArray raw = readExtracted(relToRaw.value(updKey));
                if (!raw.isEmpty()) {
                    const auto pair = parseAppUpdateYml(QString::fromUtf8(raw));
                    if (!pair.first.isEmpty()) meta.updateFeedUrl = pair.first;
                    if (!pair.second.isEmpty()) meta.githubRepo = pair.second;
                }
            }

            if (hasProd) {
                const QByteArray raw = readExtracted(relToRaw.value("resources/app/product.json"));
                const QJsonObject prod = QJsonDocument::fromJson(raw).object();
                if (!prod.isEmpty()) {
                    const QString n = prod.value("nameLong").toString(prod.value("nameShort").toString());
                    if (!n.isEmpty()) meta.appName = n;
                    if (!prod.value("ideVersion").toString().isEmpty())
                        meta.version = prod.value("ideVersion").toString();
                    else if (!prod.value("version").toString().isEmpty())
                        meta.version = prod.value("version").toString();
                    if (!prod.value("urlProtocol").toString().isEmpty())
                        meta.urlScheme = prod.value("urlProtocol").toString();
                    if (!prod.value("applicationName").toString().isEmpty())
                        meta.desktopName = prod.value("applicationName").toString();
                    const auto pair = extractProductJsonUrls(prod);
                    if (!pair.first.isEmpty() && meta.homepageUrl.isEmpty()) meta.homepageUrl = pair.first;
                    if (!pair.second.isEmpty() && meta.updateFeedUrl.isEmpty()) meta.updateFeedUrl = pair.second;
                }
            }

            if (hasPkg) {
                const QByteArray raw = readExtracted(relToRaw.value("resources/app/package.json"));
                const QJsonObject pkg = QJsonDocument::fromJson(raw).object();
                if (!pkg.isEmpty()) {
                    if (meta.version.isEmpty() && !pkg.value("version").toString().isEmpty())
                        meta.version = pkg.value("version").toString();
                    if (!pkg.value("description").toString().isEmpty())
                        meta.summary = pkg.value("description").toString();
                    if (!pkg.value("desktopName").toString().isEmpty()) {
                        QString dn = pkg.value("desktopName").toString();
                        if (dn.endsWith(".desktop"))
                            dn.chop(8);
                        meta.desktopName = dn;
                    }
                    const auto pair = extractPkgJsonUrls(pkg);
                    if (!pair.first.isEmpty() && meta.homepageUrl.isEmpty()) meta.homepageUrl = pair.first;
                    if (!pair.second.isEmpty() && meta.githubRepo.isEmpty()) meta.githubRepo = pair.second;
                }
            }

            if (hasAsar) {
                const QString extractedAsar = QDir(metaTmp.path()).filePath(stripLeadingDotSlash(relToRaw.value("resources/app.asar")));
                if (QFileInfo::exists(extractedAsar)) {
                    const QByteArray pkgRaw = extractAsarEntry(extractedAsar, "package.json");
                    if (!pkgRaw.isEmpty()) {
                        const QJsonObject pkg = QJsonDocument::fromJson(pkgRaw).object();
                        const QString n = pkg.value("productName").toString(pkg.value("name").toString());
                        if (!n.isEmpty()) meta.appName = n;
                        if (!pkg.value("version").toString().isEmpty())
                            meta.version = pkg.value("version").toString();
                        if (!pkg.value("description").toString().isEmpty())
                            meta.summary = pkg.value("description").toString();
                        if (meta.urlScheme.isEmpty() && !pkg.value("name").toString().isEmpty())
                            meta.urlScheme = Parsers::sanitizeSlug(pkg.value("name").toString());
                        const auto pair = extractPkgJsonUrls(pkg);
                        if (!pair.first.isEmpty() && meta.homepageUrl.isEmpty()) meta.homepageUrl = pair.first;
                        if (!pair.second.isEmpty() && meta.githubRepo.isEmpty()) meta.githubRepo = pair.second;
                    }
                    // Check icon candidates inside app.asar header.
                    QFile f(extractedAsar);
                    if (f.open(QIODevice::ReadOnly)) {
                        const QByteArray prefix = f.read(16);
                        if (prefix.size() == 16) {
                            const quint32 jsonLen = readLe32(prefix, 12);
                            const QByteArray hdrData = prefix + f.read(static_cast<qint64>(jsonLen));
                            QJsonObject hdrObj;
                            if (parseAsarHeaderBuffer(hdrData, &hdrObj, nullptr)) {
                                for (const char *cand : {"icon.png", "assets/icon.png", "resources/icon.png"}) {
                                    if (lookupAsarNode(hdrObj, QLatin1String(cand), nullptr, nullptr)) {
                                        meta.asarIconEntry = QLatin1String(cand);
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 4. Find icon file directly in archive.
    QVector<QPair<int, QString>> iconCandidates;
    for (const auto &e : entries) {
        if (!e.isFile || e.relPath.isEmpty())
            continue;
        const QString low = e.relPath.toLower();
        if ((!low.endsWith(".png") && !low.endsWith(".svg")) || low.contains("node_modules/"))
            continue;
        int score = 0;
        if (low.contains("resources/linux/")) score += 90;
        if (low.endsWith(".svg")) score += 50;
        const QString base = QFileInfo(low).fileName();
        if (base.contains("icon") || base.contains("logo") || low.contains("code.png")) score += 40;
        if (e.relPath.count('/') <= 2) score += 20;
        if (e.size > 4096) score += 10;
        iconCandidates.append({score, e.relPath});
    }
    if (!iconCandidates.isEmpty()) {
        std::sort(iconCandidates.begin(), iconCandidates.end(),
                  [](const auto &a, const auto &b) { return a.first > b.first; });
        meta.iconRelpath = iconCandidates.first().second;
    }

    // 5. Find candidate executables (top-level or bin/).
    meta.slug = Parsers::sanitizeSlug(meta.desktopName.isEmpty() ? meta.appName : meta.desktopName);
    static const QSet<QString> kHelperExecs = {
        "chrome-sandbox", "chrome_crashpad_handler", "crashpad_handler",
        "xdg-open", "xdg-mime", "nacl_helper", "nacl_helper_bootstrap",
        "libffmpeg.so", "rg", "ripgrep"
    };
    static const QStringList kNonExecExts = {
        ".so", ".node", ".pak", ".dat", ".bin", ".json", ".txt", ".html", ".md",
        ".yml", ".yaml", ".asar", ".png", ".svg", ".icns", ".ico", ".js", ".css", ".map"
    };

    QVector<QPair<int, QString>> execCandidates;
    QVector<QPair<int, QString>> cliCandidates;

    for (const auto &e : entries) {
        if (!e.isFile || e.relPath.isEmpty())
            continue;
        const int depth = e.relPath.count('/');
        const QString fname = QFileInfo(e.relPath).fileName();
        const QString low = fname.toLower();
        if (kHelperExecs.contains(low) || low.contains(".so."))
            continue;
        bool skipExt = false;
        for (const QString &ext : kNonExecExts) {
            if (low.endsWith(ext)) {
                skipExt = true;
                break;
            }
        }
        if (skipExt)
            continue;

        if (depth == 1 && e.relPath.startsWith("bin/") && (e.isExec || e.size < 100000)) {
            int score = 50;
            if (low.contains(meta.slug) || meta.slug.contains(low))
                score += 40;
            cliCandidates.append({score, e.relPath});
        }

        if (depth <= 1 && (e.isExec || (depth == 0 && !fname.contains('.') && e.size > 100000))) {
            int score = 0;
            if (depth == 0) score += 40;
            QString slugCompact = meta.slug;
            slugCompact.remove('-');
            QString lowCompact = low;
            lowCompact.remove('-');
            if (low == meta.slug) score += 80;
            else if (!slugCompact.isEmpty() && lowCompact.contains(slugCompact)) score += 50;
            if (e.isExec) score += 20;
            if (e.size > 1000000) score += 25;
            execCandidates.append({score, e.relPath});
        }
    }

    std::sort(execCandidates.begin(), execCandidates.end(),
              [](const auto &a, const auto &b) { return a.first > b.first; });
    std::sort(cliCandidates.begin(), cliCandidates.end(),
              [](const auto &a, const auto &b) { return a.first > b.first; });

    if (!execCandidates.isEmpty())
        meta.mainExecutable = execCandidates.first().second;
    else if (!cliCandidates.isEmpty())
        meta.mainExecutable = cliCandidates.first().second;
    if (!cliCandidates.isEmpty())
        meta.cliExecutable = cliCandidates.first().second;

    for (const auto &p : execCandidates) {
        if (!meta.allExecutables.contains(p.second))
            meta.allExecutables.append(p.second);
    }
    for (const auto &p : cliCandidates) {
        if (!meta.allExecutables.contains(p.second))
            meta.allExecutables.append(p.second);
    }

    meta.version = sanitizePkgVer(meta.version.isEmpty() ? QStringLiteral("1.0.0") : meta.version);
    if (meta.desktopName.isEmpty())
        meta.desktopName = meta.slug;
    meta.valid = true;
    return meta;
}

DebMetadata inspectDeb(const QString &debPath) {
    DebMetadata meta;
    QVector<ArMember> members;
    QString err;
    if (!readArArchive(debPath, &members, &err)) {
        meta.error = err;
        return meta;
    }

    QHash<QString, QString> controlFields;
    QStringList dataPaths;

    for (const auto &m : members) {
        if (m.name.startsWith("control.tar")) {
            QTemporaryDir td;
            if (td.isValid() && extractTarBytes(m.data, td.path(), nullptr)) {
                QFile ctrl(QDir(td.path()).filePath("control"));
                if (ctrl.exists() && ctrl.open(QIODevice::ReadOnly))
                    controlFields = parseDebControl(QString::fromUtf8(ctrl.readAll()));
            }
        } else if (m.name.startsWith("data.tar")) {
            meta.dataMemberName = m.name;
            dataPaths = listTarBytes(m.data);
        }
    }

    const QString stem = QFileInfo(debPath).completeBaseName();
    meta.packageName = controlFields.value("package");
    if (meta.packageName.isEmpty())
        meta.packageName = stem.section('_', 0, 0);
    meta.slug = Parsers::sanitizeSlug(meta.packageName);

    QString rawVer = controlFields.value("version", "1.0.0");
    const int colon = rawVer.indexOf(':');
    if (colon >= 0) rawVer = rawVer.mid(colon + 1);
    const int dash = rawVer.indexOf('-');
    if (dash > 0) rawVer = rawVer.left(dash);
    meta.version = sanitizePkgVer(rawVer);

    const QString descRaw = controlFields.value("description");
    QString summary = descRaw.section('\n', 0, 0).trimmed();
    if (summary.isEmpty())
        summary = meta.packageName + " (from Ubuntu/Debian .deb)";
    if (summary.size() > 120)
        summary = summary.left(117) + "...";
    meta.summary = summary;

    meta.architecture = controlFields.value("architecture", "amd64");
    meta.homepage = controlFields.value("homepage");

    for (const QString &rawP : dataPaths) {
        const QString norm = "/" + stripLeadingDotSlash(rawP);
        if (norm.endsWith("/chrome-sandbox"))
            meta.chromeSandboxPaths.append(norm);
        else if (norm.startsWith("/usr/share/applications/") && norm.endsWith(".desktop"))
            meta.desktopFiles.append(norm);
    }
    meta.hasChromeSandbox = !meta.chromeSandboxPaths.isEmpty();
    meta.valid = true;
    return meta;
}

RpmMetadata inspectRpm(const QString &rpmPath) {
    RpmMetadata meta;
    const QFileInfo fi(rpmPath);
    if (!fi.exists() || !fi.isFile()) {
        meta.error = QString("File not found: %1").arg(rpmPath);
        return meta;
    }

    const auto parsed = Parsers::parseLocalPackageFile(rpmPath);

    // Fast path on Fedora: query RPM binary headers directly via `rpm -qp` (~15ms, zero payload decompression!).
    const QString rpmBin = QStandardPaths::findExecutable("rpm");
    if (!rpmBin.isEmpty()) {
        QProcess hdrProc;
        hdrProc.setStandardInputFile(QProcess::nullDevice());
        hdrProc.start(rpmBin, {"-qp", "--qf", "%{NAME}\t%{VERSION}\t%{ARCH}\t%{URL}\t%{SUMMARY}\n", rpmPath});
        if (hdrProc.waitForFinished(4000) && hdrProc.exitCode() == 0) {
            const QString line = QString::fromUtf8(hdrProc.readAllStandardOutput()).trimmed().section('\n', 0, 0);
            const QStringList cols = line.split('\t');
            if (cols.size() >= 3 && !cols[0].trimmed().isEmpty()) {
                meta.packageName = cols[0].trimmed();
                meta.slug = Parsers::sanitizeSlug(meta.packageName);
                meta.version = sanitizePkgVer(cols[1].trimmed());
                meta.architecture = cols[2].trimmed();
                if (cols.size() >= 4 && cols[3].trimmed() != "(none)")
                    meta.homepage = cols[3].trimmed();
                if (cols.size() >= 5 && cols[4].trimmed() != "(none)")
                    meta.summary = cols[4].trimmed();

                QProcess listProc;
                listProc.setStandardInputFile(QProcess::nullDevice());
                listProc.start(rpmBin, {"-qpl", rpmPath});
                if (listProc.waitForFinished(4000) && listProc.exitCode() == 0) {
                    const QStringList files = QString::fromUtf8(listProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
                    for (const QString &rawP : files) {
                        const QString norm = rawP.trimmed();
                        if (norm.endsWith("/chrome-sandbox"))
                            meta.chromeSandboxPaths.append(norm);
                        else if (norm.startsWith("/usr/share/applications/") && norm.endsWith(".desktop"))
                            meta.desktopFiles.append(norm);
                    }
                    meta.hasChromeSandbox = !meta.chromeSandboxPaths.isEmpty();
                }

                if (meta.summary.isEmpty())
                    meta.summary = meta.packageName + " (native Fedora RPM)";
                if (meta.summary.size() > 120)
                    meta.summary = meta.summary.left(117) + "...";
                meta.valid = true;
                return meta;
            }
        }
    }

    const QString bsdtar = QStandardPaths::findExecutable("bsdtar");
    if (bsdtar.isEmpty()) {
        meta.error = QStringLiteral("rpm or bsdtar is required to inspect .rpm packages");
        return meta;
    }

    QProcess listProc;
    listProc.start(bsdtar, {"-tf", rpmPath});
    if (!listProc.waitForFinished(30000) || listProc.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(listProc.readAllStandardError()).trimmed();
        meta.error = stderrText.isEmpty() ? QStringLiteral("Could not list .rpm contents with bsdtar") : stderrText;
        return meta;
    }

    meta.packageName = parsed.valid && !parsed.displayName.isEmpty() ? parsed.displayName : fi.completeBaseName();
    meta.slug = parsed.valid && !parsed.name.isEmpty() ? parsed.name : Parsers::sanitizeSlug(meta.packageName);
    meta.version = sanitizePkgVer(parsed.version.isEmpty() ? QStringLiteral("1.0.0") : parsed.version);

    const QString lowFile = fi.fileName().toLower();
    if (lowFile.contains("noarch"))
        meta.architecture = QStringLiteral("noarch");
    else if (lowFile.contains("aarch64") || lowFile.contains("arm64"))
        meta.architecture = QStringLiteral("aarch64");
    else if (lowFile.contains("i686") || lowFile.contains("i386"))
        meta.architecture = QStringLiteral("i686");
    else
        meta.architecture = QStringLiteral("x86_64");

    const QStringList lines = QString::fromUtf8(listProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    for (const QString &rawP : lines) {
        const QString norm = "/" + stripLeadingDotSlash(rawP.trimmed());
        if (norm.endsWith("/chrome-sandbox"))
            meta.chromeSandboxPaths.append(norm);
        else if (norm.startsWith("/usr/share/applications/") && norm.endsWith(".desktop"))
            meta.desktopFiles.append(norm);
    }
    meta.hasChromeSandbox = !meta.chromeSandboxPaths.isEmpty();

    // Best-effort read of first .desktop file inside the RPM for a friendly name and summary.
    if (!meta.desktopFiles.isEmpty()) {
        const QString relDesktop = meta.desktopFiles.first().mid(1); // strip leading /
        QProcess catProc;
        catProc.start(bsdtar, {"-xOf", rpmPath, "./" + relDesktop});
        if (!catProc.waitForFinished(8000) || catProc.exitCode() != 0) {
            catProc.start(bsdtar, {"-xOf", rpmPath, relDesktop});
            catProc.waitForFinished(8000);
        }
        if (catProc.exitCode() == 0) {
            const QString desktopText = QString::fromUtf8(catProc.readAllStandardOutput());
            for (const QString &line : desktopText.split('\n')) {
                if (line.startsWith("Comment=") && meta.summary.isEmpty())
                    meta.summary = line.mid(8).trimmed();
                else if (line.startsWith("Name=") && meta.packageName == parsed.displayName) {
                    const QString dn = line.mid(5).trimmed();
                    if (!dn.isEmpty())
                        meta.packageName = dn;
                }
            }
        }
    }

    if (meta.summary.isEmpty())
        meta.summary = meta.packageName + " (converted from Fedora/RPM .rpm)";
    if (meta.summary.size() > 120)
        meta.summary = meta.summary.left(117) + "...";

    meta.valid = true;
    return meta;
}

QString extractAppImageIcon(const QString &appImagePath, const QString &slug, const QString &homeDir) {
    if (appImagePath.isEmpty() || slug.isEmpty() || !QFileInfo::exists(appImagePath))
        return {};
    QTemporaryDir td;
    if (!td.isValid())
        return {};

    // Best-effort extraction of top-level PNG/SVG/.DirIcon from the AppImage.
    QProcess proc;
    proc.setWorkingDirectory(td.path());
    proc.start(appImagePath, {"--appimage-extract", "*.png"});
    if (!proc.waitForFinished(12000)) {
        proc.kill();
        proc.waitForFinished(1000);
    }

    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QDir squashDir(QDir(td.path()).filePath("squashfs-root"));
    if (squashDir.exists()) {
        QFileInfoList pngs = squashDir.entryInfoList({"*.png"}, QDir::Files | QDir::NoDotAndDotDot);
        std::sort(pngs.begin(), pngs.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.size() > b.size();
        });
        if (!pngs.isEmpty()) {
            const QString iconsDir = home + "/.local/share/icons/hicolor/256x256/apps";
            if (QDir().mkpath(iconsDir)) {
                const QString dest = iconsDir + "/" + slug + ".png";
                QFile::remove(dest);
                if (QFile::copy(pngs.first().absoluteFilePath(), dest))
                    return slug;
            }
        }
    }

    // Try SVG fallback
    QProcess svgProc;
    svgProc.setWorkingDirectory(td.path());
    svgProc.start(appImagePath, {"--appimage-extract", "*.svg"});
    if (!svgProc.waitForFinished(10000)) {
        svgProc.kill();
        svgProc.waitForFinished(1000);
    }
    if (squashDir.exists()) {
        const QFileInfoList svgs = squashDir.entryInfoList({"*.svg"}, QDir::Files | QDir::NoDotAndDotDot);
        if (!svgs.isEmpty()) {
            const QString iconsDir = home + "/.local/share/icons/hicolor/scalable/apps";
            if (QDir().mkpath(iconsDir)) {
                const QString dest = iconsDir + "/" + slug + ".svg";
                QFile::remove(dest);
                if (QFile::copy(svgs.first().absoluteFilePath(), dest))
                    return slug;
            }
        }
    }

    return {};
}

LocalInstallOutcome installArchiveLocal(const QString &archivePath,
                                        const ArchiveMetadata &meta,
                                        bool addToMenu,
                                        const QString &menuCategory,
                                        const LogCallback &onLog,
                                        const QString &homeDir) {
    LocalInstallOutcome out;
    auto log = [&onLog](const QString &msg) {
        if (onLog) onLog(msg + "\n");
    };

    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QString installDir = home + "/.local/opt/" + meta.slug;
    const QString binDir = home + "/.local/bin";
    const QString appsDir = home + "/.local/share/applications";
    const QString iconsDir512 = home + "/.local/share/icons/hicolor/512x512/apps";
    const QString iconsDirSvg = home + "/.local/share/icons/hicolor/scalable/apps";

    for (const QString &d : {home + "/.local/opt", binDir, appsDir, iconsDir512, iconsDirSvg})
        QDir().mkpath(d);

    if (QDir(installDir).exists()) {
        log("Replacing previous installation at " + installDir + "…");
        QDir(installDir).removeRecursively();
    }
    QDir().mkpath(installDir);

    const QString tool = findArchiverTool();
    if (tool.isEmpty()) {
        out.error = QStringLiteral("bsdtar or tar is not installed");
        return out;
    }

    QTemporaryDir extractTmp;
    if (!extractTmp.isValid()) {
        out.error = QStringLiteral("Could not create temporary extraction directory");
        return out;
    }

    log("Extracting " + QFileInfo(archivePath).fileName() + " to " + installDir + "…");
    QProcess exProc;
    exProc.start(tool, {"-xf", archivePath, "-C", extractTmp.path()});
    if (!exProc.waitForFinished(120000) || exProc.exitCode() != 0) {
        out.error = QString("Extraction failed: %1").arg(QString::fromUtf8(exProc.readAllStandardError()).trimmed());
        return out;
    }

    const QString srcRoot = (!meta.topDir.isEmpty() && QDir(extractTmp.path() + "/" + meta.topDir).exists())
                                ? (extractTmp.path() + "/" + meta.topDir)
                                : extractTmp.path();

    QDir srcDir(srcRoot);
    const QFileInfoList topItems = srcDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo &item : topItems) {
        const QString dstItem = installDir + "/" + item.fileName();
        if (!QFile::rename(item.absoluteFilePath(), dstItem)) {
            if (item.isDir())
                copyDirectoryRecursive(item.absoluteFilePath(), dstItem);
            else
                QFile::copy(item.absoluteFilePath(), dstItem);
        }
    }

    for (const QString &ex : meta.allExecutables) {
        const QString full = installDir + "/" + ex;
        if (QFileInfo::exists(full) && QFileInfo(full).isFile()) {
            QFile::setPermissions(full,
                                  QFile::permissions(full) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
        }
    }

    const QString binTargetRel = !meta.cliExecutable.isEmpty() ? meta.cliExecutable : meta.mainExecutable;
    if (!binTargetRel.isEmpty() && QFileInfo::exists(installDir + "/" + binTargetRel)) {
        const QString linkPath = binDir + "/" + meta.slug;
        QFile::remove(linkPath);
        QFile::link(installDir + "/" + binTargetRel, linkPath);
        out.symlinkPath = linkPath;
        log("Created CLI symlink: " + linkPath + " -> " + installDir + "/" + binTargetRel);
    }

    QString iconName = QStringLiteral("parcel");
    if (!meta.iconRelpath.isEmpty() && QFileInfo::exists(installDir + "/" + meta.iconRelpath)) {
        const QString srcIcon = installDir + "/" + meta.iconRelpath;
        const bool isSvg = srcIcon.endsWith(".svg", Qt::CaseInsensitive);
        const QString destIcon = (isSvg ? iconsDirSvg : iconsDir512) + "/" + meta.slug + (isSvg ? ".svg" : ".png");
        QFile::remove(destIcon);
        if (QFile::copy(srcIcon, destIcon)) {
            iconName = meta.slug;
            log("Installed icon: " + destIcon);
        }
    } else if (!meta.asarRelpath.isEmpty() && !meta.asarIconEntry.isEmpty() &&
               QFileInfo::exists(installDir + "/" + meta.asarRelpath)) {
        const QByteArray iconBytes = extractAsarEntry(installDir + "/" + meta.asarRelpath, meta.asarIconEntry);
        if (!iconBytes.isEmpty()) {
            const QString destIcon = iconsDir512 + "/" + meta.slug + ".png";
            QSaveFile f(destIcon);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(iconBytes) == iconBytes.size() && f.commit()) {
                iconName = meta.slug;
                log("Extracted ASAR icon: " + destIcon);
            }
        }
    }
    out.iconName = iconName;

    if (addToMenu && !meta.mainExecutable.isEmpty() && QFileInfo::exists(installDir + "/" + meta.mainExecutable)) {
        const QString execPath = installDir + "/" + meta.mainExecutable;
        const QString extraFlags = meta.hasChromeSandbox ? QStringLiteral(" --no-sandbox") : QString();
        const QString resolvedCat = MenuManager::inferMenuCategory(meta.appName, meta.summary, {}, menuCategory);
        const QString mimeType = meta.urlScheme.isEmpty() ? QString() : ("x-scheme-handler/" + meta.urlScheme + ";");

        const QString desktopPath = appsDir + "/parcel-" + meta.slug + ".desktop";
        const QString content = Parsers::desktopFileContents(
            meta.desktopName.isEmpty() ? meta.slug : meta.desktopName,
            meta.appName,
            meta.summary,
            execPath,
            iconName,
            resolvedCat,
            mimeType,
            extraFlags);
        QSaveFile df(desktopPath);
        if (df.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            const QByteArray payload = content.toUtf8();
            if (df.write(payload) == payload.size() && df.commit()) {
                QFile::setPermissions(desktopPath,
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                out.desktopPath = desktopPath;
                out.menuCategory = resolvedCat;
                log("Created launcher entry under '" + resolvedCat + "': " + desktopPath);
                MenuManager::refreshDesktopCaches();
            }
        }
    }

    out.installPath = installDir;
    out.ok = true;
    log("Installed '" + meta.appName + "' locally to " + installDir);
    return out;
}

LocalInstallOutcome installDebLocal(const QString &debPath,
                                    const DebMetadata &meta,
                                    bool addToMenu,
                                    const QString &menuCategory,
                                    const LogCallback &onLog,
                                    const QString &homeDir) {
    LocalInstallOutcome out;
    auto log = [&onLog](const QString &msg) {
        if (onLog) onLog(msg + "\n");
    };

    QVector<ArMember> members;
    QString err;
    if (!readArArchive(debPath, &members, &err)) {
        out.error = err;
        return out;
    }

    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QString dest = home + "/.local/opt/" + meta.slug;
    const QString binDir = home + "/.local/bin";
    const QString appsDir = home + "/.local/share/applications";
    const QString userIcons = home + "/.local/share/icons";

    for (const QString &d : {home + "/.local/opt", binDir, appsDir, userIcons})
        QDir().mkpath(d);

    if (QDir(dest).exists())
        QDir(dest).removeRecursively();
    QDir().mkpath(dest);

    log("Extracting " + QFileInfo(debPath).fileName() + " into " + dest + "…");
    bool extracted = false;
    for (const auto &m : members) {
        if (m.name.startsWith("data.tar")) {
            if (!extractTarBytes(m.data, dest, &err)) {
                out.error = err;
                return out;
            }
            extracted = true;
            break;
        }
    }
    if (!extracted) {
        out.error = QString("No data.tar.* payload found inside %1").arg(QFileInfo(debPath).fileName());
        return out;
    }

    // Link any /usr/bin/* executables into ~/.local/bin/
    QDir debUsrBin(dest + "/usr/bin");
    if (debUsrBin.exists()) {
        for (const QFileInfo &entry : debUsrBin.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            const QString link = binDir + "/" + entry.fileName();
            QFile::remove(link);
            QString target = entry.absoluteFilePath();
            if (entry.isSymLink()) {
                const QString rawTarget = QFile::symLinkTarget(entry.absoluteFilePath());
                if (rawTarget.startsWith("/opt/") || rawTarget.startsWith("/usr/"))
                    target = dest + rawTarget;
            }
            QFile::link(target, link);
            if (out.symlinkPath.isEmpty())
                out.symlinkPath = link;
            log("Linked CLI: " + link);
        }
    }

    // Copy icons to ~/.local/share/icons
    if (QDir(dest + "/usr/share/icons").exists())
        copyDirectoryRecursive(dest + "/usr/share/icons", userIcons);

    if (addToMenu) {
        QDir debApps(dest + "/usr/share/applications");
        if (debApps.exists()) {
            const QFileInfoList desktopFiles = debApps.entryInfoList({"*.desktop"}, QDir::Files);
            for (const QFileInfo &df : desktopFiles) {
                QFile in(df.absoluteFilePath());
                if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
                    continue;
                const QString text = QString::fromUtf8(in.readAll());
                QStringList rewritten;
                bool hasCat = false;
                QString resolvedCat;
                for (const QString &line : text.split('\n')) {
                    if (line.startsWith("Exec=")) {
                        QString val = line.mid(5);
                        val.replace("\"/opt/", "\"" + dest + "/opt/");
                        val.replace(" /opt/", " " + dest + "/opt/");
                        if (val.startsWith("/opt/"))
                            val = dest + val;
                        else if (val.startsWith("/usr/bin/"))
                            val = dest + val;
                        if (meta.hasChromeSandbox && !val.contains("--no-sandbox"))
                            val += " --no-sandbox";
                        rewritten.append("Exec=" + val);
                    } else if (line.startsWith("Categories=")) {
                        hasCat = true;
                        const QString existing = line.mid(11);
                        resolvedCat = MenuManager::inferMenuCategory(meta.packageName, meta.summary, existing, menuCategory);
                        rewritten.append("Categories=" + MenuManager::normalizeCategoriesLine(existing, resolvedCat));
                    } else if (!line.isEmpty()) {
                        rewritten.append(line);
                    }
                }
                if (!hasCat) {
                    resolvedCat = MenuManager::inferMenuCategory(meta.packageName, meta.summary, {}, menuCategory);
                    rewritten.append("Categories=" + resolvedCat + ";");
                }
                rewritten.append("X-Parcel-Managed=true");

                const QString outDf = appsDir + "/" + df.fileName();
                QSaveFile saveF(outDf);
                if (saveF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    const QByteArray payload = (rewritten.join('\n') + '\n').toUtf8();
                    if (saveF.write(payload) == payload.size() && saveF.commit()) {
                        QFile::setPermissions(outDf,
                                              QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                        if (out.desktopPath.isEmpty()) {
                            out.desktopPath = outDf;
                            out.menuCategory = resolvedCat;
                        }
                        log("Installed local launcher: " + outDf);
                    }
                }
            }
        }
        MenuManager::refreshDesktopCaches();
    }

    out.installPath = dest;
    out.ok = true;
    log("Extracted '" + meta.packageName + "' locally to " + dest);
    return out;
}

LocalInstallOutcome installRpmLocal(const QString &rpmPath,
                                    const RpmMetadata &meta,
                                    bool addToMenu,
                                    const QString &menuCategory,
                                    const LogCallback &onLog,
                                    const QString &homeDir) {
    LocalInstallOutcome out;
    auto log = [&onLog](const QString &msg) {
        if (onLog) onLog(msg + "\n");
    };

    const QString bsdtar = QStandardPaths::findExecutable("bsdtar");
    if (bsdtar.isEmpty()) {
        out.error = QStringLiteral("bsdtar is required to extract .rpm packages");
        return out;
    }

    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QString dest = home + "/.local/opt/" + meta.slug;
    const QString binDir = home + "/.local/bin";
    const QString appsDir = home + "/.local/share/applications";
    const QString userIcons = home + "/.local/share/icons";

    for (const QString &d : {home + "/.local/opt", binDir, appsDir, userIcons})
        QDir().mkpath(d);

    if (QDir(dest).exists())
        QDir(dest).removeRecursively();
    QDir().mkpath(dest);

    log("Extracting " + QFileInfo(rpmPath).fileName() + " into " + dest + "…");
    QProcess exProc;
    exProc.start(bsdtar, {"-xf", rpmPath, "-C", dest});
    if (!exProc.waitForFinished(120000) || exProc.exitCode() != 0) {
        out.error = QString("RPM extraction failed: %1").arg(QString::fromUtf8(exProc.readAllStandardError()).trimmed());
        return out;
    }

    QDir rpmUsrBin(dest + "/usr/bin");
    if (rpmUsrBin.exists()) {
        for (const QFileInfo &entry : rpmUsrBin.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            const QString link = binDir + "/" + entry.fileName();
            QFile::remove(link);
            QString target = entry.absoluteFilePath();
            if (entry.isSymLink()) {
                const QString rawTarget = QFile::symLinkTarget(entry.absoluteFilePath());
                if (rawTarget.startsWith("/opt/") || rawTarget.startsWith("/usr/"))
                    target = dest + rawTarget;
            }
            QFile::link(target, link);
            if (out.symlinkPath.isEmpty())
                out.symlinkPath = link;
            log("Linked CLI: " + link);
        }
    }

    if (QDir(dest + "/usr/share/icons").exists())
        copyDirectoryRecursive(dest + "/usr/share/icons", userIcons);

    if (addToMenu) {
        QDir rpmApps(dest + "/usr/share/applications");
        if (rpmApps.exists()) {
            for (const QFileInfo &df : rpmApps.entryInfoList({"*.desktop"}, QDir::Files)) {
                QFile in(df.absoluteFilePath());
                if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
                    continue;
                const QString text = QString::fromUtf8(in.readAll());
                QStringList rewritten;
                bool hasCat = false;
                QString resolvedCat;
                for (const QString &line : text.split('\n')) {
                    if (line.startsWith("Exec=")) {
                        QString val = line.mid(5);
                        val.replace("\"/opt/", "\"" + dest + "/opt/");
                        val.replace(" /opt/", " " + dest + "/opt/");
                        if (val.startsWith("/opt/"))
                            val = dest + val;
                        else if (val.startsWith("/usr/bin/"))
                            val = dest + val;
                        if (meta.hasChromeSandbox && !val.contains("--no-sandbox"))
                            val += " --no-sandbox";
                        rewritten.append("Exec=" + val);
                    } else if (line.startsWith("Categories=")) {
                        hasCat = true;
                        const QString existing = line.mid(11);
                        resolvedCat = MenuManager::inferMenuCategory(meta.packageName, meta.summary, existing, menuCategory);
                        rewritten.append("Categories=" + MenuManager::normalizeCategoriesLine(existing, resolvedCat));
                    } else if (!line.isEmpty()) {
                        rewritten.append(line);
                    }
                }
                if (!hasCat) {
                    resolvedCat = MenuManager::inferMenuCategory(meta.packageName, meta.summary, {}, menuCategory);
                    rewritten.append("Categories=" + resolvedCat + ";");
                }
                rewritten.append("X-Parcel-Managed=true");

                const QString outDf = appsDir + "/" + df.fileName();
                QSaveFile saveF(outDf);
                if (saveF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    const QByteArray payload = (rewritten.join('\n') + '\n').toUtf8();
                    if (saveF.write(payload) == payload.size() && saveF.commit()) {
                        QFile::setPermissions(outDf,
                                              QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                        if (out.desktopPath.isEmpty()) {
                            out.desktopPath = outDf;
                            out.menuCategory = resolvedCat;
                        }
                        log("Installed local launcher: " + outDf);
                    }
                }
            }
        }
        MenuManager::refreshDesktopCaches();
    }

    out.installPath = dest;
    out.ok = true;
    log("Extracted '" + meta.packageName + "' locally to " + dest);
    return out;
}

LocalInstallOutcome installFlatpakLocal(const QString &flatpakPath,
                                        const FlatpakMetadata &meta,
                                        bool addToMenu,
                                        const QString &menuCategory,
                                        const LogCallback &onLog,
                                        const QString &homeDir) {
    LocalInstallOutcome out;
    auto log = [&onLog](const QString &msg) {
        if (onLog) onLog(msg + "\n");
    };

    const QString flatpak = QStandardPaths::findExecutable("flatpak");
    if (flatpak.isEmpty()) {
        out.error = QStringLiteral("flatpak is required to extract .flatpak files. Install 'flatpak' via DNF first.");
        return out;
    }

    QTemporaryDir extractTmp;
    if (!extractTmp.isValid()) {
        out.error = QStringLiteral("Could not create temporary extraction directory");
        return out;
    }

    log("Extracting Flatpak " + QFileInfo(flatpakPath).fileName() + " into isolated staging directory…");
    QProcess exProc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("FLATPAK_USER_DIR"), extractTmp.path());
    exProc.setProcessEnvironment(env);
    exProc.setStandardInputFile(QProcess::nullDevice());
    exProc.setProcessChannelMode(QProcess::MergedChannels);
    exProc.start(flatpak, {"install", "--user", "--no-deps", "--noninteractive", "-y", flatpakPath});
    if (!exProc.waitForFinished(180000) || exProc.exitCode() != 0) {
        const QString details = QString::fromUtf8(exProc.readAllStandardOutput()).trimmed();
        out.error = QString("Flatpak extraction failed: %1").arg(details.isEmpty() ? QStringLiteral("flatpak install exited with error") : details);
        return out;
    }

    // Locate extracted active/files (or commit/files) directory inside the isolated FLATPAK_USER_DIR.
    QString filesDir;
    QString commitDir;
    for (const QString &rootSub : {QStringLiteral("app"), QStringLiteral("runtime")}) {
        const QString base = extractTmp.path() + "/" + rootSub;
        if (!QDir(base).exists())
            continue;
        QDirIterator it(base, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString p = it.next();
            if (QFileInfo(p).fileName() == QLatin1String("files") && QDir(p).exists()) {
                filesDir = p;
                commitDir = QFileInfo(p).absolutePath();
                break;
            }
        }
        if (!filesDir.isEmpty())
            break;
    }

    if (filesDir.isEmpty()) {
        out.error = QString("Could not locate extracted files/ payload in %1").arg(QFileInfo(flatpakPath).fileName());
        return out;
    }

    // Read command= from extracted metadata file if it wasn't available beforehand (e.g. .flatpakref).
    QString command = stripAppPrefix(meta.command);
    if (command.isEmpty() && !commitDir.isEmpty() && QFileInfo::exists(commitDir + "/metadata")) {
        QFile mf(commitDir + "/metadata");
        if (mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QString &rawLine : QString::fromUtf8(mf.readAll()).split('\n')) {
                const QString line = rawLine.trimmed();
                if (line.startsWith("command=")) {
                    command = stripAppPrefix(line.mid(8));
                    break;
                }
            }
        }
    }

    const QString slug = meta.slug.isEmpty() ? deriveSlugFromAppId(meta.appId) : meta.slug;
    const QString displayName = meta.appName.isEmpty() ? deriveDisplayNameFromAppId(meta.appId) : meta.appName;
    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QString dest = home + "/.local/opt/" + slug;
    const QString binDir = home + "/.local/bin";
    const QString appsDir = home + "/.local/share/applications";
    const QString userIcons = home + "/.local/share/icons";

    for (const QString &d : {home + "/.local/opt", binDir, appsDir, userIcons})
        QDir().mkpath(d);

    if (QDir(dest).exists())
        QDir(dest).removeRecursively();
    QDir().mkpath(dest);

    log("Copying Flatpak payload into " + dest + "…");
    copyDirectoryRecursive(filesDir, dest);
    QFile::remove(dest + "/.ref");

    // Detect Electron chrome-sandbox if bundled inside the Flatpak.
    bool hasChromeSandbox = false;
    {
        QDirIterator sbIt(dest, {"chrome-sandbox"}, QDir::Files, QDirIterator::Subdirectories);
        hasChromeSandbox = sbIt.hasNext();
    }

    // Resolve the main executable relative to dest.
    QString execRel;
    if (!command.isEmpty()) {
        if (QFileInfo::exists(dest + "/bin/" + command))
            execRel = "bin/" + command;
        else if (QFileInfo::exists(dest + "/" + command))
            execRel = command;
    }
    if (execRel.isEmpty()) {
        QDir fbin(dest + "/bin");
        if (fbin.exists()) {
            const QFileInfoList bins = fbin.entryInfoList(QDir::Files | QDir::Executable | QDir::NoDotAndDotDot);
            if (!bins.isEmpty())
                execRel = "bin/" + bins.first().fileName();
            else {
                const QFileInfoList anyFiles = fbin.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
                if (!anyFiles.isEmpty())
                    execRel = "bin/" + anyFiles.first().fileName();
            }
        }
    }

    // Write a portable wrapper script that sets PATH, LD_LIBRARY_PATH, and XDG_DATA_DIRS to dest.
    const QString wrapperPath = dest + "/parcel-run.sh";
    if (!execRel.isEmpty()) {
        const QString targetExec = dest + "/" + execRel;
        QFile::setPermissions(targetExec, QFile::permissions(targetExec) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);

        QString escDest = dest;
        escDest.replace('\\', "\\\\").replace('"', "\\\"");
        QString escExec = targetExec;
        escExec.replace('\\', "\\\\").replace('"', "\\\"");
        const QString sandboxFlag = hasChromeSandbox ? QStringLiteral(" --no-sandbox") : QString();
        const QString wrapperContent = QString(
            "#!/bin/sh\n"
            "APP_ROOT=\"%1\"\n"
            "export PATH=\"$APP_ROOT/bin:$PATH\"\n"
            "export LD_LIBRARY_PATH=\"$APP_ROOT/lib:$APP_ROOT/lib64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"\n"
            "export XDG_DATA_DIRS=\"$APP_ROOT/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}\"\n"
            "[ -d \"$APP_ROOT/lib/girepository-1.0\" ] && export GI_TYPELIB_PATH=\"$APP_ROOT/lib/girepository-1.0${GI_TYPELIB_PATH:+:$GI_TYPELIB_PATH}\"\n"
            "exec \"%2\"%3 \"$@\"\n")
            .arg(escDest, escExec, sandboxFlag);

        QSaveFile wf(wrapperPath);
        if (wf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            const QByteArray payload = wrapperContent.toUtf8();
            if (wf.write(payload) == payload.size() && wf.commit()) {
                QFile::setPermissions(wrapperPath,
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                          QFile::ReadGroup | QFile::ExeGroup |
                                          QFile::ReadOther | QFile::ExeOther);
                const QString link = binDir + "/" + slug;
                QFile::remove(link);
                QFile::link(wrapperPath, link);
                out.symlinkPath = link;
                log("Created launcher wrapper & CLI link: " + link);
            }
        }
    }

    // Copy icons from files/share/icons (or export/share/icons) into ~/.local/share/icons.
    if (QDir(dest + "/share/icons").exists())
        copyDirectoryRecursive(dest + "/share/icons", userIcons);
    else if (!commitDir.isEmpty() && QDir(commitDir + "/export/share/icons").exists())
        copyDirectoryRecursive(commitDir + "/export/share/icons", userIcons);

    if (addToMenu) {
        QString srcAppsDir;
        if (QDir(dest + "/share/applications").exists() &&
            !QDir(dest + "/share/applications").entryInfoList({"*.desktop"}, QDir::Files).isEmpty()) {
            srcAppsDir = dest + "/share/applications";
        } else if (!commitDir.isEmpty() && QDir(commitDir + "/export/share/applications").exists()) {
            srcAppsDir = commitDir + "/export/share/applications";
        }

        const QString execTarget = QFileInfo::exists(wrapperPath) ? wrapperPath : (dest + "/" + execRel);
        if (!srcAppsDir.isEmpty()) {
            for (const QFileInfo &df : QDir(srcAppsDir).entryInfoList({"*.desktop"}, QDir::Files)) {
                QFile in(df.absoluteFilePath());
                if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
                    continue;
                const QString text = QString::fromUtf8(in.readAll());
                QStringList rewritten;
                bool hasCat = false;
                QString resolvedCat;
                for (const QString &line : text.split('\n')) {
                    if (line.startsWith("Exec=")) {
                        const QString rawVal = line.mid(5);
                        QString fieldCode;
                        if (rawVal.contains("%U")) fieldCode = QStringLiteral(" %U");
                        else if (rawVal.contains("%F")) fieldCode = QStringLiteral(" %F");
                        else if (rawVal.contains("%u")) fieldCode = QStringLiteral(" %u");
                        else if (rawVal.contains("%f")) fieldCode = QStringLiteral(" %f");
                        rewritten.append("Exec=\"" + execTarget + "\"" + fieldCode);
                    } else if (line.startsWith("Categories=")) {
                        hasCat = true;
                        const QString existing = line.mid(11);
                        resolvedCat = MenuManager::inferMenuCategory(displayName, meta.summary, existing, menuCategory);
                        rewritten.append("Categories=" + MenuManager::normalizeCategoriesLine(existing, resolvedCat));
                    } else if (line.startsWith("X-Flatpak=")) {
                        continue;
                    } else if (!line.isEmpty()) {
                        rewritten.append(line);
                    }
                }
                if (!hasCat) {
                    resolvedCat = MenuManager::inferMenuCategory(displayName, meta.summary, {}, menuCategory);
                    rewritten.append("Categories=" + resolvedCat + ";");
                }
                rewritten.append("X-Parcel-Managed=true");

                const QString outDf = appsDir + "/" + df.fileName();
                QSaveFile saveF(outDf);
                if (saveF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    const QByteArray payload = (rewritten.join('\n') + '\n').toUtf8();
                    if (saveF.write(payload) == payload.size() && saveF.commit()) {
                        QFile::setPermissions(outDf,
                                              QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                        if (out.desktopPath.isEmpty()) {
                            out.desktopPath = outDf;
                            out.menuCategory = resolvedCat;
                        }
                        log("Installed local launcher: " + outDf);
                    }
                }
            }
        } else if (!execTarget.isEmpty()) {
            const QString resolvedCat = MenuManager::inferMenuCategory(displayName, meta.summary, {}, menuCategory);
            const QString desktopPath = appsDir + "/parcel-" + slug + ".desktop";
            const QString content = Parsers::desktopFileContents(
                slug, displayName, meta.summary, execTarget, meta.appId.isEmpty() ? QStringLiteral("parcel") : meta.appId, resolvedCat);
            QSaveFile saveF(desktopPath);
            if (saveF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                const QByteArray payload = content.toUtf8();
                if (saveF.write(payload) == payload.size() && saveF.commit()) {
                    QFile::setPermissions(desktopPath,
                                          QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
                    out.desktopPath = desktopPath;
                    out.menuCategory = resolvedCat;
                    log("Created launcher entry under '" + resolvedCat + "': " + desktopPath);
                }
            }
        }
        MenuManager::refreshDesktopCaches();
    }

    out.installPath = dest;
    out.ok = true;
    log("Extracted Flatpak '" + displayName + "' locally to " + dest);
    return out;
}

ElfDependencyReport detectElfDependencies(const QString &rootDir) {
    ElfDependencyReport report;
    if (rootDir.isEmpty() || !QDir(rootDir).exists())
        return report;

    const QString readelf = QStandardPaths::findExecutable("readelf");
    if (readelf.isEmpty())
        return report;

    QSet<QString> bundledSonames;
    QStringList elfFiles;
    QDirIterator it(rootDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.isSymLink()) {
            const QString fn = fi.fileName();
            if (fn.contains(".so"))
                bundledSonames.insert(fn);
            continue;
        }
        const QString fn = fi.fileName();
        if (fn.contains(".so"))
            bundledSonames.insert(fn);

        if (elfFiles.size() >= 120 || fi.size() < 64)
            continue;
        QFile f(fi.absoluteFilePath());
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray magic = f.read(4);
            if (magic.size() == 4 && magic[0] == '\x7f' && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F')
                elfFiles.append(fi.absoluteFilePath());
        }
    }

    report.scanned = true;
    report.elfFileCount = elfFiles.size();
    if (elfFiles.isEmpty())
        return report;

    // Run readelf -d in batches to collect all NEEDED shared libraries quickly.
    QSet<QString> neededSet;
    static const QRegularExpression neededRe(R"(\(NEEDED\)\s+Shared library:\s+\[([^\]]+)\])");
    static const QRegularExpression sonameRe(R"(\(SONAME\)\s+Library soname:\s+\[([^\]]+)\])");
    for (int offset = 0; offset < elfFiles.size(); offset += 40) {
        QStringList args = {"-d"};
        const int end = std::min<int>(elfFiles.size(), offset + 40);
        for (int i = offset; i < end; ++i)
            args.append(elfFiles[i]);
        QProcess proc;
        proc.start(readelf, args);
        if (!proc.waitForFinished(15000)) {
            proc.kill();
            continue;
        }
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        auto snIt = sonameRe.globalMatch(out);
        while (snIt.hasNext())
            bundledSonames.insert(snIt.next().captured(1).trimmed());
        auto ndIt = neededRe.globalMatch(out);
        while (ndIt.hasNext()) {
            const QString lib = ndIt.next().captured(1).trimmed();
            if (!lib.isEmpty() && lib != "linux-vdso.so.1" && !lib.startsWith("ld-linux"))
                neededSet.insert(lib);
        }
    }

    // Filter out libraries bundled inside the package itself.
    QStringList externalNeeded;
    for (const QString &lib : neededSet) {
        if (!bundledSonames.contains(lib))
            externalNeeded.append(lib);
    }
    externalNeeded.sort();
    report.neededSonames = externalNeeded;
    if (externalNeeded.isEmpty())
        return report;

    // Map sonames -> system library paths using ldconfig -p.
    QHash<QString, QString> sonameToPath;
    const QString ldconfig = QStandardPaths::findExecutable("ldconfig", {"/usr/bin", "/sbin", "/usr/sbin"});
    if (!ldconfig.isEmpty()) {
        QProcess ldProc;
        ldProc.start(ldconfig, {"-p"});
        if (ldProc.waitForFinished(8000) && ldProc.exitCode() == 0) {
            const QString host = Parsers::hostArch();
            const QString wantFlag = (host == "aarch64") ? QStringLiteral("AArch64") : QStringLiteral("x86-64");
            const QStringList lines = QString::fromUtf8(ldProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            static const QRegularExpression ldRe(R"(^\s*(\S+)\s+\(([^)]+)\)\s+=>\s+(.+)$)");
            for (const QString &line : lines) {
                const auto m = ldRe.match(line);
                if (!m.hasMatch())
                    continue;
                const QString soname = m.captured(1).trimmed();
                const QString flags = m.captured(2);
                const QString path = m.captured(3).trimmed();
                if (flags.contains(wantFlag) || !sonameToPath.contains(soname))
                    sonameToPath.insert(soname, path);
            }
        }
    }

    QStringList resolvedPaths;
    for (const QString &lib : externalNeeded) {
        const QString p = sonameToPath.value(lib);
        if (!p.isEmpty() && QFileInfo::exists(p)) {
            resolvedPaths.append(p);
        } else if (QFileInfo::exists("/usr/lib64/" + lib)) {
            resolvedPaths.append("/usr/lib64/" + lib);
        } else if (QFileInfo::exists("/usr/lib/" + lib)) {
            resolvedPaths.append("/usr/lib/" + lib);
        } else {
            report.missingLibraries.append(lib);
        }
    }
    report.missingLibraries.sort();

    // Map resolved system library paths -> native RPM packages via rpm -qf.
    const QString rpm = QStandardPaths::findExecutable("rpm");
    if (!rpm.isEmpty() && !resolvedPaths.isEmpty()) {
        QSet<QString> pkgSet;
        for (int offset = 0; offset < resolvedPaths.size(); offset += 40) {
            QStringList args = {"-qf", "--qf", "%{NAME}\n"};
            const int end = std::min<int>(resolvedPaths.size(), offset + 40);
            for (int i = offset; i < end; ++i)
                args.append(resolvedPaths[i]);
            QProcess rProc;
            rProc.start(rpm, args);
            if (!rProc.waitForFinished(10000)) {
                rProc.kill();
                continue;
            }
            for (const QString &pkg : QString::fromUtf8(rProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const QString trimmed = pkg.trimmed();
                if (!trimmed.isEmpty() && !trimmed.contains(' ') && !trimmed.startsWith("file "))
                    pkgSet.insert(trimmed);
            }
        }
        report.rpmDepends = QStringList(pkgSet.cbegin(), pkgSet.cend());
        report.rpmDepends.sort();
    }

    return report;
}

QString generateRpmSpecFromArchive(const QString &archiveFilename,
                                   const ArchiveMetadata &meta,
                                   const QString &menuCategory,
                                   const QString &sourceUrl) {
    Q_UNUSED(sourceUrl);
    const QString safeSlug = Parsers::sanitizeSlug(meta.slug.isEmpty() ? meta.appName : meta.slug);
    const QString safeVer = sanitizePkgVer(meta.version.isEmpty() ? QStringLiteral("1.0.0") : meta.version);
    QString safeSummary = meta.summary.isEmpty() ? (meta.appName + " (packaged by Parcel)") : meta.summary;
    safeSummary.replace('\n', ' ').replace('%', "%%");
    const QString resolvedCat = MenuManager::inferMenuCategory(meta.appName, meta.summary, {}, menuCategory);

    const QString binTarget = meta.cliExecutable.isEmpty() ? meta.mainExecutable : meta.cliExecutable;
    const QString execDesktop = meta.mainExecutable.isEmpty()
                                    ? QString("/usr/bin/%1").arg(safeSlug)
                                    : QString("/opt/%1/%2").arg(safeSlug, meta.mainExecutable);

    QString extractCmd = QString("bsdtar -xf \"%1\" -C \"%{_builddir}/extracted\"").arg("%{SOURCE0}");
    QString copySnippet = meta.topDir.isEmpty()
                              ? QString("cp -a \"%{_builddir}/extracted/.\" \"%{buildroot}/opt/%1/\"\n").arg(safeSlug)
                              : QString("cp -a \"%{_builddir}/extracted/%2/.\" \"%{buildroot}/opt/%1/\"\n").arg(safeSlug, meta.topDir);

    QString chmodLines;
    if (!meta.mainExecutable.isEmpty())
        chmodLines += QString("chmod 0755 \"%{buildroot}/opt/%1/%2\"\n").arg(safeSlug, meta.mainExecutable);
    if (!meta.cliExecutable.isEmpty() && meta.cliExecutable != meta.mainExecutable)
        chmodLines += QString("chmod 0755 \"%{buildroot}/opt/%1/%2\"\n").arg(safeSlug, meta.cliExecutable);
    if (meta.hasChromeSandbox && !meta.chromeSandboxRelpath.isEmpty())
        chmodLines += QString("chmod 4755 \"%{buildroot}/opt/%1/%2\"\n").arg(safeSlug, meta.chromeSandboxRelpath);

    QString symlinkSnippet;
    if (!binTarget.isEmpty()) {
        symlinkSnippet = QString("mkdir -p \"%{buildroot}/usr/bin\"\n"
                                 "ln -sf \"/opt/%1/%2\" \"%{buildroot}/usr/bin/%1\"\n")
                             .arg(safeSlug, binTarget);
    }

    QString iconSnippet;
    QString iconName = QStringLiteral("parcel");
    QString iconFilesLine;
    if (!meta.iconRelpath.isEmpty()) {
        iconName = safeSlug;
        if (meta.iconRelpath.endsWith(".svg", Qt::CaseInsensitive)) {
            iconSnippet = QString("install -Dm644 \"%{buildroot}/opt/%1/%2\" \"%{buildroot}/usr/share/icons/hicolor/scalable/apps/%1.svg\"\n")
                              .arg(safeSlug, meta.iconRelpath);
            iconFilesLine = QString("/usr/share/icons/hicolor/scalable/apps/%1.svg\n").arg(safeSlug);
        } else {
            iconSnippet = QString("install -Dm644 \"%{buildroot}/opt/%1/%2\" \"%{buildroot}/usr/share/icons/hicolor/512x512/apps/%1.png\"\n")
                              .arg(safeSlug, meta.iconRelpath);
            iconFilesLine = QString("/usr/share/icons/hicolor/512x512/apps/%1.png\n").arg(safeSlug);
        }
    }

    const QString mimeLine = meta.urlScheme.isEmpty() ? QString() : ("MimeType=x-scheme-handler/" + meta.urlScheme + ";\n");
    const QString urlLine = meta.homepageUrl.isEmpty() ? QString() : ("URL:            " + meta.homepageUrl + "\n");
    const QString binFileLine = binTarget.isEmpty() ? QString() : QString("/usr/bin/%1\n").arg(safeSlug);

    return QString(
               "%global debug_package %{nil}\n"
               "%global __strip /bin/true\n"
               "%global _build_id_links none\n\n"
               "Name:           %1\n"
               "Version:        %2\n"
               "Release:        1%{?dist}\n"
               "Summary:        %3\n"
               "License:        LicenseRef-Proprietary\n"
               "%4"
               "Source0:        %5\n"
               "AutoReqProv:    no\n\n"
               "%description\n"
               "%3\n\n"
               "%install\n"
               "rm -rf \"%{_builddir}/extracted\"\n"
               "mkdir -p \"%{_builddir}/extracted\" \"%{buildroot}/opt/%1\" \"%{buildroot}/usr/share/applications\"\n"
               "%6\n"
               "%7%8%9%10"
               "cat > \"%{buildroot}/usr/share/applications/%1.desktop\" <<'EOF'\n"
               "[Desktop Entry]\n"
               "Name=%11\n"
               "Comment=%12\n"
               "Exec=\"%13\" %%U\n"
               "Icon=%14\n"
               "Type=Application\n"
               "Terminal=false\n"
               "StartupNotify=true\n"
               "StartupWMClass=%15\n"
               "Categories=%16;\n"
               "%17EOF\n"
               "chmod 0644 \"%{buildroot}/usr/share/applications/%1.desktop\"\n\n"
               "%files\n"
               "/opt/%1\n"
               "%18/usr/share/applications/%1.desktop\n"
               "%19")
        .arg(safeSlug, safeVer, safeSummary, urlLine, archiveFilename, extractCmd, copySnippet, chmodLines, symlinkSnippet)
        .arg(iconSnippet, meta.appName, meta.summary.isEmpty() ? meta.appName : meta.summary, execDesktop, iconName,
             meta.desktopName.isEmpty() ? safeSlug : meta.desktopName, resolvedCat, mimeLine, binFileLine, iconFilesLine);
}

QString generateRpmSpecFromDeb(const QString &debFilename,
                               const DebMetadata &meta,
                               const QString &sourceUrl) {
    Q_UNUSED(sourceUrl);
    const QString safeSlug = Parsers::sanitizeSlug(meta.slug.isEmpty() ? meta.packageName : meta.slug);
    const QString safeVer = sanitizePkgVer(meta.version.isEmpty() ? QStringLiteral("1.0.0") : meta.version);
    QString safeSummary = meta.summary.isEmpty() ? (safeSlug + " (converted from .deb by Parcel)") : meta.summary;
    safeSummary.replace('\n', ' ').replace('%', "%%");
    const QString urlLine = meta.homepage.isEmpty() ? QString() : ("URL:            " + meta.homepage + "\n");

    QString sandboxFix;
    for (const QString &sp : meta.chromeSandboxPaths)
        sandboxFix += QString("[ -f \"%{buildroot}%1\" ] && chmod 4755 \"%{buildroot}%1\"\n").arg(sp);

    return QString(
               "%global debug_package %{nil}\n"
               "%global __strip /bin/true\n"
               "%global _build_id_links none\n\n"
               "Name:           %1\n"
               "Version:        %2\n"
               "Release:        1%{?dist}\n"
               "Summary:        %3\n"
               "License:        LicenseRef-Proprietary\n"
               "%4"
               "Source0:        %5\n"
               "AutoReqProv:    no\n\n"
               "%description\n"
               "%3\n\n"
               "%install\n"
               "rm -rf \"%{_builddir}/debextract\"\n"
               "mkdir -p \"%{_builddir}/debextract\" \"%{buildroot}\"\n"
               "bsdtar -xf \"%{SOURCE0}\" -C \"%{_builddir}/debextract\"\n"
               "bsdtar -xf \"%{_builddir}/debextract\"/data.tar.* -C \"%{buildroot}\"\n"
               "rm -rf \"%{buildroot}/usr/lib/.build-id\"\n"
               "%6"
               "find \"%{buildroot}\" -mindepth 1 \\( -type f -o -type l \\) | sed \"s|^%{buildroot}||\" > \"%{_builddir}/files.list\"\n\n"
               "%files -f %{_builddir}/files.list\n")
        .arg(safeSlug, safeVer, safeSummary, urlLine, debFilename, sandboxFix);
}

QString generateRpmSpecFromAppImage(const QString &appImageFilename,
                                    const QString &slug,
                                    const QString &displayName,
                                    const QString &version,
                                    const QString &summary,
                                    const QString &homepage,
                                    const QString &menuCategory,
                                    const QString &sourceUrl) {
    Q_UNUSED(sourceUrl);
    const QString safeSlug = Parsers::sanitizeSlug(slug);
    const QString safeVer = sanitizePkgVer(version.isEmpty() ? QStringLiteral("1.0.0") : version);
    const QString title = displayName.isEmpty() ? safeSlug : displayName;
    QString safeSummary = summary.isEmpty() ? (title + " (packaged from AppImage)") : summary;
    safeSummary.replace('\n', ' ').replace('%', "%%");
    const QString resolvedCat = MenuManager::inferMenuCategory(title, summary, {}, menuCategory);
    const QString urlLine = homepage.isEmpty() ? QString() : ("URL:            " + homepage + "\n");

    return QString(
               "%global debug_package %{nil}\n"
               "%global __strip /bin/true\n"
               "%global _build_id_links none\n\n"
               "Name:           %1\n"
               "Version:        %2\n"
               "Release:        1%{?dist}\n"
               "Summary:        %3\n"
               "License:        LicenseRef-Proprietary\n"
               "%4"
               "Source0:        %5\n"
               "AutoReqProv:    no\n\n"
               "%description\n"
               "%3\n\n"
               "%install\n"
               "mkdir -p \"%{buildroot}/opt/%1\" \"%{buildroot}/usr/bin\" \"%{buildroot}/usr/share/applications\"\n"
               "cp \"%{SOURCE0}\" \"%{_builddir}/%5\"\n"
               "chmod +x \"%{_builddir}/%5\"\n"
               "_icon='parcel'\n"
               "_exec='/opt/%1/%5'\n"
               "_tmp=$(mktemp -d)\n"
               "if (cd \"$_tmp\" && \"%{_builddir}/%5\" --appimage-extract >/dev/null 2>&1) && [ -d \"$_tmp/squashfs-root\" ]; then\n"
               "  cp -a \"$_tmp/squashfs-root/.\" \"%{buildroot}/opt/%1/\"\n"
               "  chmod -R a+rX \"%{buildroot}/opt/%1\"\n"
               "  find \"%{buildroot}/opt/%1\" -name chrome-sandbox -type f -exec chmod 4755 {} +\n"
               "  if [ -x \"%{buildroot}/opt/%1/AppRun\" ]; then\n"
               "    _exec='/opt/%1/AppRun'\n"
               "  else\n"
               "    install -Dm755 \"%{_builddir}/%5\" \"%{buildroot}/opt/%1/%5\"\n"
               "  fi\n"
               "  _svg=$(ls -S \"$_tmp\"/squashfs-root/*.svg 2>/dev/null | head -n1)\n"
               "  _png=$(ls -S \"$_tmp\"/squashfs-root/*.png 2>/dev/null | head -n1)\n"
               "  if [ -n \"$_svg\" ]; then\n"
               "    install -Dm644 \"$_svg\" \"%{buildroot}/usr/share/icons/hicolor/scalable/apps/%1.svg\"\n"
               "    _icon='%1'\n"
               "  elif [ -n \"$_png\" ]; then\n"
               "    install -Dm644 \"$_png\" \"%{buildroot}/usr/share/icons/hicolor/256x256/apps/%1.png\"\n"
               "    _icon='%1'\n"
               "  fi\n"
               "else\n"
               "  install -Dm755 \"%{_builddir}/%5\" \"%{buildroot}/opt/%1/%5\"\n"
               "fi\n"
               "rm -rf \"$_tmp\"\n"
               "ln -sf \"${_exec}\" \"%{buildroot}/usr/bin/%1\"\n"
               "cat > \"%{buildroot}/usr/share/applications/%1.desktop\" <<EOF\n"
               "[Desktop Entry]\n"
               "Name=%6\n"
               "Comment=%3\n"
               "Exec=\"${_exec}\" %%U\n"
               "Icon=${_icon}\n"
               "Type=Application\n"
               "Terminal=false\n"
               "StartupNotify=true\n"
               "StartupWMClass=%1\n"
               "Categories=%7;\n"
               "EOF\n"
               "chmod 0644 \"%{buildroot}/usr/share/applications/%1.desktop\"\n"
               "find \"%{buildroot}\" -mindepth 1 \\( -type f -o -type l \\) | sed \"s|^%{buildroot}||\" > \"%{_builddir}/files.list\"\n\n"
               "%files -f %{_builddir}/files.list\n")
        .arg(safeSlug, safeVer, safeSummary, urlLine, appImageFilename, title, resolvedCat);
}

QString generateRpmSpecFromFlatpak(const QString &flatpakFilename,
                                   const FlatpakMetadata &meta,
                                   const QString &menuCategory,
                                   const QString &sourceUrl) {
    Q_UNUSED(sourceUrl);
    const QString safeSlug = Parsers::sanitizeSlug(meta.slug.isEmpty() ? deriveSlugFromAppId(meta.appId) : meta.slug);
    const QString safeVer = sanitizePkgVer(meta.version.isEmpty() ? QStringLiteral("1.0.0") : meta.version);
    const QString title = meta.appName.isEmpty() ? safeSlug : meta.appName;
    QString safeSummary = meta.summary.isEmpty() ? (title + " (converted from Flatpak by Parcel)") : meta.summary;
    safeSummary.replace('\n', ' ').replace('%', "%%");
    const QString resolvedCat = MenuManager::inferMenuCategory(title, meta.summary, {}, menuCategory);
    const QString urlLine = meta.homepage.isEmpty() ? QString() : ("URL:            " + meta.homepage + "\n");
    QString safeCmd = stripAppPrefix(meta.command);
    safeCmd.replace('"', QString()).replace('\'', QString()).replace('$', QString()).replace('`', QString());
    const QString iconFallback = meta.appId.isEmpty() ? QStringLiteral("parcel") : meta.appId;

    return QString(
               "%global debug_package %{nil}\n"
               "%global __strip /bin/true\n"
               "%global _build_id_links none\n\n"
               "Name:           %1\n"
               "Version:        %2\n"
               "Release:        1%{?dist}\n"
               "Summary:        %3\n"
               "License:        LicenseRef-Proprietary\n"
               "%4"
               "Source0:        %5\n"
               "BuildRequires:  flatpak\n"
               "AutoReqProv:    no\n\n"
               "%description\n"
               "%3\n\n"
               "%install\n"
               "rm -rf \"%{_builddir}/fpextract\"\n"
               "mkdir -p \"%{_builddir}/fpextract\" \"%{buildroot}/opt/%1\" \"%{buildroot}/usr/bin\" \"%{buildroot}/usr/share/applications\"\n"
               "FLATPAK_USER_DIR=\"%{_builddir}/fpextract\" flatpak install --user --no-deps --noninteractive -y \"%{SOURCE0}\"\n"
               "_files_dir=$(find \"%{_builddir}/fpextract/app\" \"%{_builddir}/fpextract/runtime\" -maxdepth 5 -type d -name files 2>/dev/null | head -n1)\n"
               "if [ -z \"$_files_dir\" ] || [ ! -d \"$_files_dir\" ]; then\n"
               "  echo \"Error: could not locate extracted Flatpak files/ payload\" >&2\n"
               "  exit 1\n"
               "fi\n"
               "_commit_dir=$(dirname \"$_files_dir\")\n"
               "cp -a \"$_files_dir/.\" \"%{buildroot}/opt/%1/\"\n"
               "rm -f \"%{buildroot}/opt/%1/.ref\"\n"
               "chmod -R a+rX \"%{buildroot}/opt/%1\" || true\n"
               "find \"%{buildroot}/opt/%1\" -name chrome-sandbox -type f -exec chmod 4755 {} +\n"
               "_cmd=\"%6\"\n"
               "if [ -z \"$_cmd\" ] && [ -f \"$_commit_dir/metadata\" ]; then\n"
               "  _cmd=$(sed -n 's|^command=||p' \"$_commit_dir/metadata\" | head -n1 | sed 's|^/app/||; s|^/||')\n"
               "fi\n"
               "if [ -n \"$_cmd\" ] && [ -e \"%{buildroot}/opt/%1/bin/$_cmd\" ]; then\n"
               "  _target=\"/opt/%1/bin/$_cmd\"\n"
               "elif [ -n \"$_cmd\" ] && [ -e \"%{buildroot}/opt/%1/$_cmd\" ]; then\n"
               "  _target=\"/opt/%1/$_cmd\"\n"
               "else\n"
               "  _first_bin=$(find \"%{buildroot}/opt/%1/bin\" -maxdepth 1 \\( -type f -o -type l \\) 2>/dev/null | head -n1)\n"
               "  if [ -n \"$_first_bin\" ]; then\n"
               "    _target=\"${_first_bin#%{buildroot}}\"\n"
               "  else\n"
               "    _target=\"/opt/%1/bin/%1\"\n"
               "  fi\n"
               "fi\n"
               "cat > \"%{buildroot}/usr/bin/%1\" <<'WRAPEOF'\n"
               "#!/bin/sh\n"
               "APP_ROOT=\"/opt/%1\"\n"
               "export PATH=\"$APP_ROOT/bin:$PATH\"\n"
               "export LD_LIBRARY_PATH=\"$APP_ROOT/lib:$APP_ROOT/lib64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"\n"
               "export XDG_DATA_DIRS=\"$APP_ROOT/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}\"\n"
               "[ -d \"$APP_ROOT/lib/girepository-1.0\" ] && export GI_TYPELIB_PATH=\"$APP_ROOT/lib/girepository-1.0${GI_TYPELIB_PATH:+:$GI_TYPELIB_PATH}\"\n"
               "exec \"__TARGET__\" \"$@\"\n"
               "WRAPEOF\n"
               "sed -i \"s|__TARGET__|${_target}|g\" \"%{buildroot}/usr/bin/%1\"\n"
               "chmod 0755 \"%{buildroot}/usr/bin/%1\"\n"
               "if [ -d \"%{buildroot}/opt/%1/share/icons\" ]; then\n"
               "  mkdir -p \"%{buildroot}/usr/share/icons\"\n"
               "  cp -a \"%{buildroot}/opt/%1/share/icons/.\" \"%{buildroot}/usr/share/icons/\"\n"
               "elif [ -d \"$_commit_dir/export/share/icons\" ]; then\n"
               "  mkdir -p \"%{buildroot}/usr/share/icons\"\n"
               "  cp -a \"$_commit_dir/export/share/icons/.\" \"%{buildroot}/usr/share/icons/\"\n"
               "fi\n"
               "_df_found=0\n"
               "for _src_apps in \"%{buildroot}/opt/%1/share/applications\" \"$_commit_dir/export/share/applications\"; do\n"
               "  [ -d \"$_src_apps\" ] || continue\n"
               "  for _df in \"$_src_apps/\"*.desktop; do\n"
               "    [ -f \"$_df\" ] || continue\n"
               "    _df_found=1\n"
               "    _base=$(basename \"$_df\")\n"
               "    sed -E \"s|^Exec=.*$|Exec=/usr/bin/%1 %%U|\" \"$_df\" > \"%{buildroot}/usr/share/applications/${_base}\"\n"
               "    chmod 0644 \"%{buildroot}/usr/share/applications/${_base}\"\n"
               "  done\n"
               "  [ \"$_df_found\" -eq 1 ] && break\n"
               "done\n"
               "if [ \"$_df_found\" -eq 0 ]; then\n"
               "  cat > \"%{buildroot}/usr/share/applications/%1.desktop\" <<'EOF'\n"
               "[Desktop Entry]\n"
               "Name=%7\n"
               "Comment=%3\n"
               "Exec=/usr/bin/%1 %%U\n"
               "Icon=%8\n"
               "Type=Application\n"
               "Terminal=false\n"
               "StartupNotify=true\n"
               "StartupWMClass=%1\n"
               "Categories=%9;\n"
               "EOF\n"
               "  chmod 0644 \"%{buildroot}/usr/share/applications/%1.desktop\"\n"
               "fi\n"
               "rm -rf \"%{buildroot}/usr/lib/.build-id\"\n"
               "find \"%{buildroot}\" -mindepth 1 \\( -type f -o -type l \\) | sed 's|^%{buildroot}||; s|.*|\"&\"|' > \"%{_builddir}/files.list\"\n\n"
               "%files -f %{_builddir}/files.list\n")
        .arg(safeSlug, safeVer, safeSummary, urlLine, flatpakFilename, safeCmd, title, iconFallback, resolvedCat);
}

QString injectRequiresIntoRpmSpec(const QString &specText, const QStringList &reqList) {
    if (reqList.isEmpty())
        return specText;
    QStringList cleanDeps;
    for (const QString &d : reqList) {
        const QString t = d.trimmed();
        if (!t.isEmpty() && !cleanDeps.contains(t))
            cleanDeps.append(t);
    }
    if (cleanDeps.isEmpty())
        return specText;

    QString block;
    for (const QString &d : cleanDeps)
        block += "Requires:       " + d + "\n";

    QString out = specText;
    static const QRegularExpression existingReqRe(R"((?m)^Requires:.*\n?)");
    out.remove(existingReqRe);
    static const QRegularExpression autoReqRe(R"((?m)^AutoReqProv:.*$)");
    if (auto m = autoReqRe.match(out); m.hasMatch()) {
        out.insert(m.capturedEnd(), "\n" + block.trimmed());
        return out;
    }
    static const QRegularExpression licenseRe(R"((?m)^License:.*$)");
    if (auto m = licenseRe.match(out); m.hasMatch()) {
        out.insert(m.capturedEnd(), "\n" + block.trimmed());
        return out;
    }
    return block + out;
}

LintReport lintRpmPackage(const QString &specPath, const QString &builtRpmPath) {
    LintReport rep;
    QStringList rawLines;

    if (!specPath.isEmpty() && QFileInfo::exists(specPath)) {
        QFile f(specPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString sp = QString::fromUtf8(f.readAll());
            if (!sp.contains(QRegularExpression(R"((?m)^Name:\s*\S+)")))
                rep.errors.append(QStringLiteral("RPM spec is missing Name:"));
            if (!sp.contains(QRegularExpression(R"((?m)^Version:\s*\S+)")))
                rep.errors.append(QStringLiteral("RPM spec is missing Version:"));
            if (!sp.contains(QRegularExpression(R"((?m)^Release:\s*\S+)")))
                rep.errors.append(QStringLiteral("RPM spec is missing Release:"));
            if (!sp.contains(QRegularExpression(R"((?m)^Summary:\s*\S+)")))
                rep.errors.append(QStringLiteral("RPM spec is missing Summary:"));
            if (!sp.contains(QRegularExpression(R"((?m)^License:\s*\S+)")))
                rep.errors.append(QStringLiteral("RPM spec is missing License:"));
            if (!sp.contains(QRegularExpression(R"((?m)^%install\b)")))
                rep.errors.append(QStringLiteral("RPM spec is missing %install section"));
            if (!sp.contains(QRegularExpression(R"((?m)^%files\b)")))
                rep.errors.append(QStringLiteral("RPM spec is missing %files section"));
            if (!sp.contains(QRegularExpression(R"((?m)^Requires:)")))
                rep.info.append(QStringLiteral("No explicit Requires: entries declared"));
            if (!sp.contains(QRegularExpression(R"((?m)^URL:\s*https?://)")))
                rep.info.append(QStringLiteral("Homepage URL: is empty"));
        }
    }

    const QString rpmlint = QStandardPaths::findExecutable("rpmlint");
    rep.rpmlintAvailable = !rpmlint.isEmpty();
    if (!rpmlint.isEmpty()) {
        QStringList targets;
        if (!specPath.isEmpty() && QFileInfo::exists(specPath))
            targets.append(specPath);
        if (!builtRpmPath.isEmpty() && QFileInfo::exists(builtRpmPath))
            targets.append(builtRpmPath);
        if (!targets.isEmpty()) {
            QProcess proc;
            proc.setProcessChannelMode(QProcess::MergedChannels);
            proc.start(rpmlint, targets);
            if (proc.waitForFinished(20000)) {
                const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                    const QString trimmed = line.trimmed();
                    rawLines.append(trimmed);
                    if (trimmed.contains(" E: "))
                        rep.errors.append(trimmed);
                    else if (trimmed.contains(" W: "))
                        rep.warnings.append(trimmed);
                    else if (!trimmed.startsWith("==="))
                        rep.info.append(trimmed);
                }
            }
        }
    } else {
        rep.info.append(QStringLiteral("Tip: install 'rpmlint' from Fedora repos (search 'rpmlint' in Parcel) for deeper RPM/spec linting."));
    }

    rep.rawOutput = rawLines.isEmpty() ? (rep.errors + rep.warnings + rep.info).join('\n') : rawLines.join('\n');
    rep.ok = rep.errors.isEmpty();
    return rep;
}

ChecksumResult verifyFileSha256(const QString &filePath, const QString &expectedHex) {
    ChecksumResult res;
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        res.summary = QString("File not found: %1").arg(filePath);
        return res;
    }

    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        res.summary = QString("Could not open %1 for checksum").arg(fi.fileName());
        return res;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f)) {
        res.summary = QString("Could not hash %1").arg(fi.fileName());
        return res;
    }
    res.actualSha256 = QString::fromLatin1(hash.result().toHex()).toLower();

    QString targetExpected = expectedHex.trimmed().toLower();
    if (!targetExpected.isEmpty()) {
        res.checksumSource = QStringLiteral("release checksum");
    } else {
        // Look for sibling checksum files in the same directory.
        const QDir dir = fi.absoluteDir();
        const QStringList candidates = {
            fi.fileName() + ".sha256",
            fi.fileName() + ".sha256sum",
            QStringLiteral("SHA256SUMS"),
            QStringLiteral("SHA256SUMS.txt"),
            QStringLiteral("sha256sums.txt"),
            QStringLiteral("checksums.txt"),
        };
        static const QRegularExpression hexRe(R"(^([0-9a-fA-F]{64})(?:\s+\*?(.+))?$)");
        for (const QString &cand : candidates) {
            const QString candPath = dir.filePath(cand);
            QFile cf(candPath);
            if (!cf.exists() || !cf.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            const QStringList lines = QString::fromUtf8(cf.readAll()).split('\n', Qt::SkipEmptyParts);
            for (const QString &rawLine : lines) {
                const auto m = hexRe.match(rawLine.trimmed());
                if (!m.hasMatch())
                    continue;
                const QString hex = m.captured(1).toLower();
                const QString listedName = m.captured(2).trimmed();
                // Single-file .sha256 may omit the filename; multi-file SHA256SUMS must match the filename.
                const bool isSingleFile = cand.startsWith(fi.fileName() + ".");
                if ((isSingleFile && listedName.isEmpty()) ||
                    QFileInfo(listedName).fileName() == fi.fileName()) {
                    targetExpected = hex;
                    res.checksumSource = cand;
                    break;
                }
            }
            if (!targetExpected.isEmpty())
                break;
        }
    }

    res.expectedSha256 = targetExpected;
    if (targetExpected.isEmpty()) {
        res.ok = true;
        res.verified = false;
        res.summary = QString("SHA-256: %1… (no sibling checksum file)").arg(res.actualSha256.left(16));
        return res;
    }

    if (res.actualSha256 == targetExpected) {
        res.ok = true;
        res.verified = true;
        res.mismatch = false;
        res.summary = QString("SHA-256 verified against %1").arg(res.checksumSource);
    } else {
        res.ok = false;
        res.verified = false;
        res.mismatch = true;
        res.summary = QString("SHA-256 MISMATCH against %1! File may be corrupted or tampered with.").arg(res.checksumSource);
    }
    return res;
}

void cleanupUserIcons(const QString &slug, const QString &homeDir, const LogCallback &onLog) {
    if (slug.isEmpty())
        return;
    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    QDir hicolor(home + "/.local/share/icons/hicolor");
    if (!hicolor.exists())
        return;
    for (const QFileInfo &sizeDir : hicolor.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir appsIcons(sizeDir.absoluteFilePath() + "/apps");
        if (!appsIcons.exists())
            continue;
        for (const char *ext : {".png", ".svg", ".xpm", ".ico"}) {
            const QString iconFile = appsIcons.filePath(slug + QLatin1String(ext));
            if (QFileInfo::exists(iconFile) || QFileInfo(iconFile).isSymLink()) {
                if (QFile::remove(iconFile) && onLog)
                    onLog("Removed icon: " + iconFile + "\n");
            }
        }
    }
}

void cleanupLocalBinLinks(const QString &targetRoot, const QString &homeDir, const LogCallback &onLog) {
    if (targetRoot.isEmpty())
        return;
    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    QDir binDir(home + "/.local/bin");
    if (!binDir.exists())
        return;

    const QString cleanRoot = QDir::cleanPath(targetRoot);
    const QString canonRoot = QFileInfo(targetRoot).canonicalFilePath();

    for (const QFileInfo &entry : binDir.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
        if (!entry.isSymLink())
            continue;
        const QString rawTarget = QDir::cleanPath(entry.symLinkTarget());
        const bool match = rawTarget == cleanRoot || rawTarget.startsWith(cleanRoot + "/") ||
                           (!canonRoot.isEmpty() && (rawTarget == canonRoot || rawTarget.startsWith(canonRoot + "/")));
        if (match && QFile::remove(entry.absoluteFilePath()) && onLog)
            onLog("Removed CLI symlink: " + entry.absoluteFilePath() + "\n");
    }
}

QStringList uninstallLocalOptDir(const QString &slug,
                                 const QString &localPath,
                                 const QString &homeDir,
                                 const LogCallback &onLog) {
    QStringList extraDesktopNames;
    const QString home = homeDir.isEmpty() ? QDir::homePath() : homeDir;
    const QString localOpt = home + "/.local/opt";
    const QString iconsRoot = home + "/.local/share/icons";

    QString targetDir;
    if (!localPath.isEmpty() && isStrictlyWithin(localPath, localOpt))
        targetDir = localPath;
    else if (!slug.isEmpty())
        targetDir = localOpt + "/" + slug;

    if (!targetDir.isEmpty()) {
        if (QDir(targetDir).exists()) {
            for (const QString &appsSub : {QStringLiteral("/usr/share/applications"), QStringLiteral("/share/applications")}) {
                QDir subApps(targetDir + appsSub);
                if (subApps.exists()) {
                    for (const QFileInfo &df : subApps.entryInfoList({"*.desktop"}, QDir::Files))
                        extraDesktopNames.append(df.fileName());
                }
            }

            for (const QString &iconsSub : {QStringLiteral("/usr/share/icons"), QStringLiteral("/share/icons")}) {
                const QString pkgIcons = targetDir + iconsSub;
                if (QDir(pkgIcons).exists() && QDir(iconsRoot).exists()) {
                    QDirIterator it(pkgIcons, QDir::Files, QDirIterator::Subdirectories);
                    while (it.hasNext()) {
                        it.next();
                        const QString rel = QDir(pkgIcons).relativeFilePath(it.filePath());
                        const QString userIcon = QDir(iconsRoot).filePath(rel);
                        if (QFileInfo::exists(userIcon) && isStrictlyWithin(userIcon, iconsRoot)) {
                            if (QFile::remove(userIcon) && onLog)
                                onLog("Removed icon: " + userIcon + "\n");
                        }
                    }
                }
            }
        }

        cleanupLocalBinLinks(targetDir, home, onLog);

        if (QDir(targetDir).exists() && isStrictlyWithin(targetDir, localOpt)) {
            if (QDir(targetDir).removeRecursively() && onLog)
                onLog("Removed local installation directory: " + targetDir + "\n");
        }
    }

    cleanupUserIcons(slug, home, onLog);
    return extraDesktopNames;
}

} // namespace PackageInspector
