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

QVariantMap AurExportResult::toVariantMap() const {
    return {
        {"ok", ok},
        {"exportDir", exportDir},
        {"pkgbuildPath", pkgbuildPath},
        {"srcinfoPath", srcinfoPath},
        {"readmePath", readmePath},
        {"aurPkgName", aurPkgName},
        {"error", error},
    };
}

QVariantMap ElfDependencyReport::toVariantMap() const {
    return {
        {"scanned", scanned},
        {"elfFileCount", elfFileCount},
        {"neededSonames", neededSonames},
        {"archDepends", archDepends},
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
        {"namcapAvailable", namcapAvailable},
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

QByteArray readMemberViaBsdtar(const QString &archivePath, const QString &memberRawPath) {
    const QString tool = findArchiverTool();
    if (tool.isEmpty())
        return {};
    QProcess proc;
    proc.start(tool, {"-xOf", archivePath, memberRawPath});
    if (!proc.waitForFinished(15000) || proc.exitCode() != 0)
        return {};
    return proc.readAllStandardOutput();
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

QString shQuote(const QString &s) {
    QString copy = s;
    copy.replace('\'', QStringLiteral("'\\''"));
    return "'" + copy + "'";
}

} // namespace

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

    // 1. Electron chrome-sandbox & app-update.yml
    for (const char *cand : {"chrome-sandbox", "bin/chrome-sandbox"}) {
        if (relToRaw.contains(QLatin1String(cand))) {
            meta.hasChromeSandbox = true;
            meta.chromeSandboxRelpath = QLatin1String(cand);
            break;
        }
    }
    for (const char *upd : {"resources/app-update.yml", "app-update.yml"}) {
        const QString key = QLatin1String(upd);
        if (relToRaw.contains(key)) {
            const QByteArray raw = readMemberViaBsdtar(archivePath, relToRaw.value(key));
            if (!raw.isEmpty()) {
                const auto pair = parseAppUpdateYml(QString::fromUtf8(raw));
                if (!pair.first.isEmpty()) meta.updateFeedUrl = pair.first;
                if (!pair.second.isEmpty()) meta.githubRepo = pair.second;
            }
            break;
        }
    }

    // 2. VS Code / Electron product.json & package.json
    if (relToRaw.contains("resources/app/product.json")) {
        const QByteArray raw = readMemberViaBsdtar(archivePath, relToRaw.value("resources/app/product.json"));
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

    if (relToRaw.contains("resources/app/package.json")) {
        const QByteArray raw = readMemberViaBsdtar(archivePath, relToRaw.value("resources/app/package.json"));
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

    // 3. Electron resources/app.asar
    if (relToRaw.contains("resources/app.asar")) {
        meta.asarRelpath = QStringLiteral("resources/app.asar");
        QTemporaryDir asarTmp;
        if (asarTmp.isValid()) {
            QProcess exProc;
            exProc.start(tool, {"-xf", archivePath, "-C", asarTmp.path(), relToRaw.value("resources/app.asar")});
            if (exProc.waitForFinished(20000) && exProc.exitCode() == 0) {
                const QString extractedAsar = QDir(asarTmp.path()).filePath(stripLeadingDotSlash(relToRaw.value("resources/app.asar")));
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

    const QString bsdtar = QStandardPaths::findExecutable("bsdtar");
    if (bsdtar.isEmpty()) {
        meta.error = QStringLiteral("bsdtar is required to inspect .rpm packages");
        return meta;
    }

    QProcess listProc;
    listProc.start(bsdtar, {"-tf", rpmPath});
    if (!listProc.waitForFinished(30000) || listProc.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(listProc.readAllStandardError()).trimmed();
        meta.error = stderrText.isEmpty() ? QStringLiteral("Could not list .rpm contents with bsdtar") : stderrText;
        return meta;
    }

    const auto parsed = Parsers::parseLocalPackageFile(rpmPath);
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

QString generatePkgbuildFromArchive(const QString &archiveFilename,
                                    const ArchiveMetadata &meta,
                                    const QString &menuCategory,
                                    const QString &sourceUrl,
                                    const QString &sha256) {
    const QString arch = QSysInfo::currentCpuArchitecture().contains("arm64") ||
                                 QSysInfo::currentCpuArchitecture().contains("aarch64")
                             ? QStringLiteral("aarch64")
                             : QStringLiteral("x86_64");
    const QString resolvedCat = MenuManager::inferMenuCategory(meta.appName, meta.summary, {}, menuCategory);
    const QString binTarget = !meta.cliExecutable.isEmpty() ? meta.cliExecutable : meta.mainExecutable;
    const QString execDesktop = !meta.mainExecutable.isEmpty()
                                    ? ("/opt/" + meta.slug + "/" + meta.mainExecutable)
                                    : ("/usr/bin/" + meta.slug);

    QString copySnippet;
    if (!meta.topDir.isEmpty())
        copySnippet = QString("  cp -a %1/. \"$pkgdir/opt/%2/\"").arg(shQuote(meta.topDir), meta.slug);
    else
        copySnippet = QString("  cp -a . \"$pkgdir/opt/%1/\"\n  rm -f \"$pkgdir/opt/%1/%2\"").arg(meta.slug, archiveFilename);

    QString chmodLines;
    for (int i = 0; i < std::min<int>(8, meta.allExecutables.size()); ++i) {
        chmodLines += QString("  [ -f \"$pkgdir/opt/%1/%2\" ] && chmod 0755 \"$pkgdir/opt/%1/%2\"\n")
                          .arg(meta.slug, meta.allExecutables[i]);
    }
    if (meta.hasChromeSandbox && !meta.chromeSandboxRelpath.isEmpty()) {
        chmodLines += QString("  [ -f \"$pkgdir/opt/%1/%2\" ] && chmod 4755 \"$pkgdir/opt/%1/%2\"\n")
                          .arg(meta.slug, meta.chromeSandboxRelpath);
    }

    QString symlinkSnippet;
    if (!binTarget.isEmpty()) {
        symlinkSnippet = QString("  install -dm755 \"$pkgdir/usr/bin\"\n"
                                 "  ln -s \"/opt/%1/%2\" \"$pkgdir/usr/bin/%1\"\n")
                             .arg(meta.slug, binTarget);
    }

    QString iconSnippet;
    QString iconName = QStringLiteral("parcel");
    if (!meta.iconRelpath.isEmpty()) {
        const bool isSvg = meta.iconRelpath.endsWith(".svg", Qt::CaseInsensitive);
        iconName = meta.slug;
        if (isSvg) {
            iconSnippet = QString("  install -Dm644 \"$pkgdir/opt/%1/%2\" \"$pkgdir/usr/share/icons/hicolor/scalable/apps/%1.svg\"\n")
                              .arg(meta.slug, meta.iconRelpath);
        } else {
            iconSnippet = QString("  install -Dm644 \"$pkgdir/opt/%1/%2\" \"$pkgdir/usr/share/icons/hicolor/512x512/apps/%1.png\"\n")
                              .arg(meta.slug, meta.iconRelpath);
        }
    }

    const QString mimeLine = meta.urlScheme.isEmpty() ? QString() : ("MimeType=x-scheme-handler/" + meta.urlScheme + ";\n");
    QString safeSummary = meta.summary;
    safeSummary.replace('\n', ' ').replace('"', '\'');
    const QString srcEntry = !sourceUrl.isEmpty() ? (archiveFilename + "::" + sourceUrl) : archiveFilename;
    const QString sumEntry = !sha256.isEmpty() ? sha256 : QStringLiteral("SKIP");

    return QString(
               "pkgname=%1\n"
               "pkgver=%2\n"
               "pkgrel=1\n"
               "pkgdesc=%3\n"
               "arch=('%4')\n"
               "url=%5\n"
               "license=('custom')\n"
               "options=('!strip' '!debug')\n"
               "source=(%6)\n"
               "sha256sums=(%7)\n"
               "\n"
               "package() {\n"
               "  install -dm755 \"$pkgdir/opt/%1\"\n"
               "  cd \"$srcdir\"\n"
               "%8\n"
               "%9"
               "%10"
               "%11"
               "  install -dm755 \"$pkgdir/usr/share/applications\"\n"
               "  cat > \"$pkgdir/usr/share/applications/%1.desktop\" <<'EOF'\n"
               "[Desktop Entry]\n"
               "Name=%12\n"
               "Comment=%13\n"
               "Exec=\"%14\" %U\n"
               "Icon=%15\n"
               "Type=Application\n"
               "Terminal=false\n"
               "StartupNotify=true\n"
               "StartupWMClass=%16\n"
               "Categories=%17;\n"
               "%18EOF\n"
               "  chmod 0644 \"$pkgdir/usr/share/applications/%1.desktop\"\n"
               "}\n")
        .arg(meta.slug,
             meta.version,
             shQuote(safeSummary),
             arch,
             shQuote(meta.homepageUrl),
             shQuote(srcEntry),
             shQuote(sumEntry),
             copySnippet,
             chmodLines)
        .arg(symlinkSnippet,
             iconSnippet,
             meta.appName,
             safeSummary,
             execDesktop,
             iconName,
             meta.desktopName.isEmpty() ? meta.slug : meta.desktopName,
             resolvedCat,
             mimeLine);
}

QString generatePkgbuildFromDeb(const QString &debFilename,
                                const DebMetadata &meta,
                                const QString &sourceUrl,
                                const QString &sha256) {
    QString arch = QStringLiteral("x86_64");
    const QString lowArch = meta.architecture.toLower();
    if (lowArch == "all")
        arch = QStringLiteral("any");
    else if (lowArch == "arm64" || lowArch == "aarch64")
        arch = QStringLiteral("aarch64");

    QString sandboxFix;
    for (const QString &sp : meta.chromeSandboxPaths) {
        sandboxFix += QString("  [ -f \"$pkgdir%1\" ] && chmod 4755 \"$pkgdir%1\"\n").arg(sp);
    }

    QString safeSummary = meta.summary;
    safeSummary.replace('\n', ' ').replace('"', '\'');
    const QString srcEntry = !sourceUrl.isEmpty() ? (debFilename + "::" + sourceUrl) : debFilename;
    const QString sumEntry = !sha256.isEmpty() ? sha256 : QStringLiteral("SKIP");

    return QString(
               "pkgname=%1\n"
               "pkgver=%2\n"
               "pkgrel=1\n"
               "pkgdesc=%3\n"
               "arch=('%4')\n"
               "url=%5\n"
               "license=('custom')\n"
               "options=('!strip' '!debug')\n"
               "source=(%6)\n"
               "noextract=(%7)\n"
               "sha256sums=(%8)\n"
               "\n"
               "package() {\n"
               "  cd \"$srcdir\"\n"
               "  bsdtar -xf %7\n"
               "  bsdtar -xf data.tar.* -C \"$pkgdir\"\n"
               "%9"
               "}\n")
        .arg(meta.slug,
             meta.version,
             shQuote(safeSummary),
             arch,
             shQuote(meta.homepage),
             shQuote(srcEntry),
             shQuote(debFilename),
             shQuote(sumEntry),
             sandboxFix);
}

QString generatePkgbuildFromRpm(const QString &rpmFilename,
                                const RpmMetadata &meta,
                                const QString &sourceUrl,
                                const QString &sha256) {
    QString arch = QStringLiteral("x86_64");
    const QString lowArch = meta.architecture.toLower();
    if (lowArch == "noarch" || lowArch == "any")
        arch = QStringLiteral("any");
    else if (lowArch == "arm64" || lowArch == "aarch64")
        arch = QStringLiteral("aarch64");

    QString sandboxFix;
    for (const QString &sp : meta.chromeSandboxPaths) {
        sandboxFix += QString("  [ -f \"$pkgdir%1\" ] && chmod 4755 \"$pkgdir%1\"\n").arg(sp);
    }

    QString safeSummary = meta.summary;
    safeSummary.replace('\n', ' ').replace('"', '\'');
    const QString srcEntry = !sourceUrl.isEmpty() ? (rpmFilename + "::" + sourceUrl) : rpmFilename;
    const QString sumEntry = !sha256.isEmpty() ? sha256 : QStringLiteral("SKIP");

    return QString(
               "pkgname=%1\n"
               "pkgver=%2\n"
               "pkgrel=1\n"
               "pkgdesc=%3\n"
               "arch=('%4')\n"
               "url=%5\n"
               "license=('custom')\n"
               "options=('!strip' '!debug')\n"
               "source=(%6)\n"
               "noextract=(%7)\n"
               "sha256sums=(%8)\n"
               "\n"
               "package() {\n"
               "  cd \"$srcdir\"\n"
               "  bsdtar -xf %7 -C \"$pkgdir\"\n"
               "  rm -rf \"$pkgdir/usr/lib/.build-id\"\n"
               "%9"
               "}\n")
        .arg(meta.slug,
             meta.version,
             shQuote(safeSummary),
             arch,
             shQuote(meta.homepage),
             shQuote(srcEntry),
             shQuote(rpmFilename),
             shQuote(sumEntry),
             sandboxFix);
}

QString generatePkgbuildFromAppImage(const QString &appImageFilename,
                                     const QString &slug,
                                     const QString &displayName,
                                     const QString &version,
                                     const QString &summary,
                                     const QString &homepage,
                                     const QString &menuCategory,
                                     const QString &sourceUrl,
                                     const QString &sha256) {
    const QString arch = QSysInfo::currentCpuArchitecture().contains("arm64") ||
                                 QSysInfo::currentCpuArchitecture().contains("aarch64")
                             ? QStringLiteral("aarch64")
                             : QStringLiteral("x86_64");
    const QString safeSlug = Parsers::sanitizeSlug(slug);
    const QString safeVer = sanitizePkgVer(version.isEmpty() ? QStringLiteral("1.0.0") : version);
    const QString title = displayName.isEmpty() ? safeSlug : displayName;
    QString safeSummary = summary.isEmpty() ? (title + " (packaged from AppImage)") : summary;
    safeSummary.replace('\n', ' ').replace('"', '\'');
    const QString resolvedCat = MenuManager::inferMenuCategory(title, safeSummary, {}, menuCategory);
    const QString srcEntry = !sourceUrl.isEmpty() ? (appImageFilename + "::" + sourceUrl) : appImageFilename;
    const QString sumEntry = !sha256.isEmpty() ? sha256 : QStringLiteral("SKIP");

    return QString(
               "pkgname=%1\n"
               "pkgver=%2\n"
               "pkgrel=1\n"
               "pkgdesc=%3\n"
               "arch=('%4')\n"
               "url=%5\n"
               "license=('custom')\n"
               "options=('!strip' '!debug')\n"
               "source=(%6)\n"
               "noextract=(%7)\n"
               "sha256sums=(%8)\n"
               "\n"
               "package() {\n"
               "  install -dm755 \"$pkgdir/opt/%1\" \"$pkgdir/usr/bin\" \"$pkgdir/usr/share/applications\"\n"
               "  chmod +x \"$srcdir\"/%7\n"
               "  _icon='parcel'\n"
               "  _exec=\"/opt/%1/%9\"\n"
               "  _name=%10\n"
               "  _comment=%11\n"
               "  _wmclass='%1'\n"
               "  _tmp=$(mktemp -d)\n"
               "  if (cd \"$_tmp\" && \"$srcdir\"/%7 --appimage-extract >/dev/null 2>&1) && [ -d \"$_tmp/squashfs-root\" ]; then\n"
               "    cp -a \"$_tmp/squashfs-root/.\" \"$pkgdir/opt/%1/\"\n"
               "    chmod -R a+rX \"$pkgdir/opt/%1\"\n"
               "    find \"$pkgdir/opt/%1\" -name chrome-sandbox -type f -exec chmod 4755 {} +\n"
               "    if [ -x \"$pkgdir/opt/%1/AppRun\" ]; then\n"
               "      _exec=\"/opt/%1/AppRun\"\n"
               "    else\n"
               "      install -Dm755 \"$srcdir\"/%7 \"$pkgdir/opt/%1/%9\"\n"
               "    fi\n"
               "    if [ -d \"$_tmp/squashfs-root/usr/share/icons\" ]; then\n"
               "      install -dm755 \"$pkgdir/usr/share/icons\"\n"
               "      cp -a \"$_tmp/squashfs-root/usr/share/icons/.\" \"$pkgdir/usr/share/icons/\"\n"
               "    fi\n"
               "    _png=$(ls -S \"$_tmp\"/squashfs-root/*.png 2>/dev/null | head -n1)\n"
               "    _svg=$(ls -S \"$_tmp\"/squashfs-root/*.svg 2>/dev/null | head -n1)\n"
               "    if [ -n \"$_svg\" ]; then\n"
               "      install -Dm644 \"$_svg\" \"$pkgdir/usr/share/icons/hicolor/scalable/apps/%1.svg\"\n"
               "      _icon='%1'\n"
               "    elif [ -n \"$_png\" ]; then\n"
               "      install -Dm644 \"$_png\" \"$pkgdir/usr/share/icons/hicolor/256x256/apps/%1.png\"\n"
               "      _icon='%1'\n"
               "    fi\n"
               "    _df=$(ls \"$_tmp\"/squashfs-root/*.desktop 2>/dev/null | head -n1)\n"
               "    if [ -n \"$_df\" ]; then\n"
               "      _dn=$(grep -m1 '^Name=' \"$_df\" | cut -d= -f2-)\n"
               "      _dc=$(grep -m1 '^Comment=' \"$_df\" | cut -d= -f2-)\n"
               "      _dw=$(grep -m1 '^StartupWMClass=' \"$_df\" | cut -d= -f2-)\n"
               "      [ -n \"$_dn\" ] && _name=\"$_dn\"\n"
               "      [ -n \"$_dc\" ] && _comment=\"$_dc\"\n"
               "      [ -n \"$_dw\" ] && _wmclass=\"$_dw\"\n"
               "    fi\n"
               "  else\n"
               "    install -Dm755 \"$srcdir\"/%7 \"$pkgdir/opt/%1/%9\"\n"
               "  fi\n"
               "  rm -rf \"$_tmp\"\n"
               "  ln -s \"${_exec}\" \"$pkgdir/usr/bin/%1\"\n"
               "  cat > \"$pkgdir/usr/share/applications/%1.desktop\" <<EOF\n"
               "[Desktop Entry]\n"
               "Name=${_name}\n"
               "Comment=${_comment}\n"
               "Exec=\"${_exec}\" %U\n"
               "Icon=${_icon}\n"
               "Type=Application\n"
               "Terminal=false\n"
               "StartupNotify=true\n"
               "StartupWMClass=${_wmclass}\n"
               "Categories=%12;\n"
               "EOF\n"
               "  chmod 0644 \"$pkgdir/usr/share/applications/%1.desktop\"\n"
               "}\n")
        .arg(safeSlug,
             safeVer,
             shQuote(safeSummary),
             arch,
             shQuote(homepage),
             shQuote(srcEntry),
             shQuote(appImageFilename),
             shQuote(sumEntry),
             appImageFilename)
        .arg(shQuote(title),
             shQuote(safeSummary),
             resolvedCat);
}

AurExportResult exportAurPackage(const QString &pkgbuildDir,
                                 const QString &exportRoot,
                                 const QString &pkgName,
                                 const QString &downloadUrl,
                                 const QString &homepageUrl,
                                 const QString &maintainerHeader) {
    AurExportResult res;
    const QString srcPbPath = QDir(pkgbuildDir).filePath("PKGBUILD");
    if (!QFileInfo::exists(srcPbPath)) {
        res.error = QString("No verified PKGBUILD found in %1").arg(pkgbuildDir);
        return res;
    }

    QFile inFile(srcPbPath);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.error = QString("Could not read %1").arg(srcPbPath);
        return res;
    }
    QString pb = QString::fromUtf8(inFile.readAll());
    inFile.close();

    // AUR convention for prebuilt binary repackages is "<name>-bin".
    const QString baseSlug = Parsers::sanitizeSlug(pkgName);
    const QString aurName = baseSlug.endsWith("-bin") ? baseSlug : (baseSlug + "-bin");
    res.aurPkgName = aurName;

    // Extract original source filename from PKGBUILD to compute real SHA-256 if staged in pkgbuildDir.
    QString localSourceName;
    static const QRegularExpression srcLineRe(R"((?m)^source=\(([^)]+)\))");
    if (auto m = srcLineRe.match(pb); m.hasMatch()) {
        QString raw = m.captured(1).trimmed();
        raw.remove('\'').remove('"');
        const int sep = raw.indexOf("::");
        localSourceName = (sep > 0) ? raw.left(sep) : raw;
    }

    QString sha256Hex;
    if (!localSourceName.isEmpty()) {
        const QString stagedPath = QDir(pkgbuildDir).filePath(localSourceName);
        QFile sf(stagedPath);
        if (sf.exists() && sf.open(QIODevice::ReadOnly)) {
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (hash.addData(&sf))
                sha256Hex = QString::fromLatin1(hash.result().toHex());
        }
    }

    // Rewrite pkgname -> <name>-bin with provides/conflicts, plus upstream download URL & real sha256 when available.
    static const QRegularExpression pkgnameRe(R"((?m)^pkgname=.*$)");
    pb.replace(pkgnameRe, QString("pkgname=%1\nprovides=('%2')\nconflicts=('%2')").arg(aurName, baseSlug));

    if (!maintainerHeader.trimmed().isEmpty() && !pb.startsWith("# Maintainer:"))
        pb.prepend(maintainerHeader.trimmed() + "\n");

    if (!homepageUrl.isEmpty()) {
        static const QRegularExpression urlRe(R"((?m)^url=.*$)");
        if (urlRe.match(pb).hasMatch())
            pb.replace(urlRe, "url=" + shQuote(homepageUrl));
    }

    if (!downloadUrl.isEmpty() && !localSourceName.isEmpty()) {
        pb.replace(srcLineRe, QString("source=(%1)").arg(shQuote(localSourceName + "::" + downloadUrl)));
        if (!sha256Hex.isEmpty()) {
            static const QRegularExpression sumRe(R"((?m)^sha256sums=\([^)]+\))");
            pb.replace(sumRe, QString("sha256sums=(%1)").arg(shQuote(sha256Hex)));
        }
    } else if (!sha256Hex.isEmpty()) {
        static const QRegularExpression sumRe(R"((?m)^sha256sums=\([^)]+\))");
        pb.replace(sumRe, QString("sha256sums=(%1)").arg(shQuote(sha256Hex)));
    }

    const QString outDir = QDir(exportRoot).filePath(aurName);
    QDir(outDir).removeRecursively();
    if (!QDir().mkpath(outDir)) {
        res.error = QString("Could not create export directory %1").arg(outDir);
        return res;
    }

    const QString outPbPath = QDir(outDir).filePath("PKGBUILD");
    QSaveFile outPb(outPbPath);
    if (!outPb.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        outPb.write(pb.toUtf8()) < 0 || !outPb.commit()) {
        res.error = QString("Could not write %1").arg(outPbPath);
        return res;
    }

    // Generate .SRCINFO via makepkg --printsrcinfo (required for AUR git push).
    const QString outSrcInfoPath = QDir(outDir).filePath(".SRCINFO");
    const QString makepkg = QStandardPaths::findExecutable("makepkg");
    if (!makepkg.isEmpty()) {
        QProcess siProc;
        siProc.setWorkingDirectory(outDir);
        siProc.start(makepkg, {"--printsrcinfo"});
        if (siProc.waitForFinished(15000) && siProc.exitCode() == 0) {
            QSaveFile siFile(outSrcInfoPath);
            if (siFile.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                siFile.write(siProc.readAllStandardOutput()) >= 0 && siFile.commit()) {
                res.srcinfoPath = outSrcInfoPath;
            }
        }
    }

    const QString readmePath = QDir(outDir).filePath("PUBLISH_TO_AUR.md");
    const QString urlNote = downloadUrl.isEmpty()
                                ? QStringLiteral("> Note: This package was converted from a local file without a recorded download URL.\n"
                                                 "> Before pushing to the AUR, replace the `source=(...)` entry in `PKGBUILD` with the\n"
                                                 "> public upstream download URL and run `updpkgsums && makepkg --printsrcinfo > .SRCINFO`.\n\n")
                                : QString();
    const QString readme = QString(
                               "# Publishing `%1` for All Arch & Omarchy Users\n\n"
                               "Official Arch Linux `core`/`extra` repositories only accept packages directly from\n"
                               "Arch Package Maintainers. The standard community repository for sharing verified\n"
                               "Arch packages with everyone (installable via Parcel, `yay`, or `paru`) is the **AUR**\n"
                               "(Arch User Repository) — packages that gain wide adoption there can later be promoted\n"
                               "into Arch `extra` or Omarchy's own repository.\n\n"
                               "%2"
                               "## Steps to Publish to the AUR\n\n"
                               "1. Create an account at https://aur.archlinux.org and add your SSH public key.\n"
                               "2. Review `PKGBUILD` and `.SRCINFO` in this folder.\n"
                               "3. Push the package repository:\n\n"
                               "```bash\n"
                               "git clone ssh://aur@aur.archlinux.org/%1.git /tmp/%1-aur\n"
                               "cp %3/PKGBUILD %3/.SRCINFO /tmp/%1-aur/\n"
                               "cd /tmp/%1-aur\n"
                               "git add PKGBUILD .SRCINFO\n"
                               "git commit -m \"Initial upload of %1\"\n"
                               "git push -u origin master\n"
                               "```\n")
                               .arg(aurName, urlNote, outDir);
    QSaveFile rmFile(readmePath);
    if (rmFile.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        rmFile.write(readme.toUtf8()) >= 0 && rmFile.commit()) {
        res.readmePath = readmePath;
    }

    res.ok = true;
    res.exportDir = outDir;
    res.pkgbuildPath = outPbPath;
    return res;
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

    // Map resolved system library paths -> native packages via rpm -qf (Fedora) or pacman -Qoq (fallback).
    const QString rpm = QStandardPaths::findExecutable("rpm");
    const QString pacman = QStandardPaths::findExecutable("pacman");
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
        report.archDepends = QStringList(pkgSet.cbegin(), pkgSet.cend());
        report.archDepends.sort();
    } else if (!pacman.isEmpty() && !resolvedPaths.isEmpty()) {
        QSet<QString> pkgSet;
        for (int offset = 0; offset < resolvedPaths.size(); offset += 40) {
            QStringList args = {"-Qoq"};
            const int end = std::min<int>(resolvedPaths.size(), offset + 40);
            for (int i = offset; i < end; ++i)
                args.append(resolvedPaths[i]);
            QProcess pProc;
            pProc.start(pacman, args);
            if (!pProc.waitForFinished(10000)) {
                pProc.kill();
                continue;
            }
            for (const QString &pkg : QString::fromUtf8(pProc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const QString trimmed = pkg.trimmed();
                if (!trimmed.isEmpty())
                    pkgSet.insert(trimmed);
            }
        }
        report.archDepends = QStringList(pkgSet.cbegin(), pkgSet.cend());
        report.archDepends.sort();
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
    rep.namcapAvailable = !rpmlint.isEmpty();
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

QString injectDependsIntoPkgbuild(const QString &pkgbuildText, const QStringList &depends) {
    if (depends.isEmpty())
        return pkgbuildText;

    QStringList quoted;
    quoted.reserve(depends.size());
    for (const QString &d : depends) {
        const QString clean = d.trimmed();
        if (!clean.isEmpty())
            quoted.append(shQuote(clean));
    }
    if (quoted.isEmpty())
        return pkgbuildText;

    const QString dependsLine = QString("depends=(%1)").arg(quoted.join(' '));
    QString out = pkgbuildText;
    static const QRegularExpression existingDepRe(R"((?m)^depends=\([^)]*\)$)");
    if (existingDepRe.match(out).hasMatch()) {
        out.replace(existingDepRe, dependsLine);
        return out;
    }

    static const QRegularExpression licenseRe(R"((?m)^license=\([^)]*\)$)");
    if (auto m = licenseRe.match(out); m.hasMatch()) {
        out.insert(m.capturedEnd(), "\n" + dependsLine);
        return out;
    }
    return dependsLine + "\n" + out;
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

LintReport lintArchPackage(const QString &pkgbuildPath, const QString &builtPkgPath) {
    LintReport rep;
    QStringList rawLines;

    // 1. Built-in static PKGBUILD checks (always available even if namcap is not installed).
    if (!pkgbuildPath.isEmpty() && QFileInfo::exists(pkgbuildPath)) {
        QFile f(pkgbuildPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString pb = QString::fromUtf8(f.readAll());
            if (!pb.contains(QRegularExpression(R"((?m)^pkgname=)")))
                rep.errors.append(QStringLiteral("PKGBUILD is missing pkgname="));
            if (!pb.contains(QRegularExpression(R"((?m)^pkgver=)")))
                rep.errors.append(QStringLiteral("PKGBUILD is missing pkgver="));
            if (!pb.contains(QRegularExpression(R"((?m)^arch=\()")))
                rep.errors.append(QStringLiteral("PKGBUILD is missing arch=()"));
            if (!pb.contains(QRegularExpression(R"((?m)^package\(\))")))
                rep.errors.append(QStringLiteral("PKGBUILD is missing package() function"));
            if (pb.contains("%%U") || pb.contains("%%F"))
                rep.warnings.append(QStringLiteral("Found double '%%U'/'%%F' placeholder in PKGBUILD (should be single '%U'/'%F')"));
            if (pb.contains("sha256sums=('SKIP')"))
                rep.warnings.append(QStringLiteral("sha256sums uses 'SKIP' (Parcel replaces this with a real SHA-256 when exporting for AUR)"));
            if (!pb.contains(QRegularExpression(R"((?m)^depends=\()")))
                rep.info.append(QStringLiteral("No explicit depends=() array declared"));
            if (!pb.contains(QRegularExpression(R"((?m)^url='https?://)")))
                rep.info.append(QStringLiteral("Homepage url= is empty (recommended before publishing to the AUR)"));
            if (!pb.contains("# Maintainer:"))
                rep.info.append(QStringLiteral("No '# Maintainer:' header yet (added automatically when exporting/publishing to AUR)"));
        }
    }

    // 2. Run Arch's official namcap linter if installed.
    const QString namcap = QStandardPaths::findExecutable("namcap");
    rep.namcapAvailable = !namcap.isEmpty();
    if (!namcap.isEmpty()) {
        QStringList targets;
        if (!pkgbuildPath.isEmpty() && QFileInfo::exists(pkgbuildPath))
            targets.append(pkgbuildPath);
        if (!builtPkgPath.isEmpty() && QFileInfo::exists(builtPkgPath))
            targets.append(builtPkgPath);
        if (!targets.isEmpty()) {
            QProcess proc;
            proc.setProcessChannelMode(QProcess::MergedChannels);
            proc.start(namcap, targets);
            if (proc.waitForFinished(20000)) {
                const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                if (!out.isEmpty()) {
                    for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                        const QString trimmed = line.trimmed();
                        rawLines.append(trimmed);
                        if (trimmed.contains(" E: "))
                            rep.errors.append(trimmed);
                        else if (trimmed.contains(" W: "))
                            rep.warnings.append(trimmed);
                        else
                            rep.info.append(trimmed);
                    }
                }
            }
        }
    } else {
        rep.info.append(QStringLiteral("Tip: install 'namcap' from Arch repos (search 'namcap' in Parcel) for deeper ELF/packaging linting."));
    }

    rep.rawOutput = rawLines.isEmpty()
                        ? (rep.errors + rep.warnings + rep.info).join('\n')
                        : rawLines.join('\n');
    rep.ok = rep.errors.isEmpty();
    return rep;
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
            QDir debApps(targetDir + "/usr/share/applications");
            if (debApps.exists()) {
                for (const QFileInfo &df : debApps.entryInfoList({"*.desktop"}, QDir::Files))
                    extraDesktopNames.append(df.fileName());
            }

            const QString debIcons = targetDir + "/usr/share/icons";
            if (QDir(debIcons).exists() && QDir(iconsRoot).exists()) {
                QDirIterator it(debIcons, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next();
                    const QString rel = QDir(debIcons).relativeFilePath(it.filePath());
                    const QString userIcon = QDir(iconsRoot).filePath(rel);
                    if (QFileInfo::exists(userIcon) && isStrictlyWithin(userIcon, iconsRoot)) {
                        if (QFile::remove(userIcon) && onLog)
                            onLog("Removed icon: " + userIcon + "\n");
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
