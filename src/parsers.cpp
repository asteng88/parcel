#include "parsers.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

QVariantMap SearchResult::toVariantMap() const {
    return {
        {"id", id},
        {"name", name},
        {"displayName", displayName.isEmpty() ? name : displayName},
        {"source", source},
        {"kind", kind.isEmpty() ? source : kind},
        {"repository", repository},
        {"packageId", packageId.isEmpty() ? name : packageId},
        {"version", version},
        {"description", description},
        {"url", url},
        {"downloadUrl", downloadUrl},
        {"localPath", localPath},
        {"filePath", localPath},
        {"assetName", assetName},
        {"arch", arch},
        {"maintainer", maintainer},
        {"sizeBytes", sizeBytes},
        {"sizeLabel", sizeBytes > 0 ? Parsers::formatByteSize(sizeBytes) : QString()},
        {"votesOrStars", votesOrStars},
        {"installedOnSystem", installedOnSystem},
        {"installedByParcel", installedByParcel},
        {"outOfDate", outOfDate},
        {"installable", installable},
        {"unavailableReason", unavailableReason},
        {"installScore", installScore},
    };
}

QVariantMap RepoEntry::toVariantMap() const {
    return {
        {"id", id},
        {"name", name.isEmpty() ? id : name},
        {"enabled", enabled},
        {"isCopr", isCopr},
        {"isRpmFusion", isRpmFusion},
    };
}

QVariantMap DnfHistoryEntry::toVariantMap() const {
    return {
        {"id", id},
        {"commandLine", commandLine},
        {"dateTime", dateTime},
        {"actions", actions},
        {"alteredCount", alteredCount},
    };
}

QVariantMap FirmwareDevice::toVariantMap() const {
    return {
        {"deviceId", deviceId},
        {"name", name},
        {"vendor", vendor},
        {"summary", summary},
        {"currentVersion", currentVersion},
        {"latestVersion", latestVersion},
        {"updateDescription", updateDescription},
        {"plugin", plugin},
        {"updatable", updatable},
        {"updateAvailable", updateAvailable},
    };
}

QVariantMap ConfigDiffEntry::toVariantMap() const {
    return {
        {"configPath", configPath},
        {"rpmFilePath", rpmFilePath},
        {"kind", kind},
        {"diffText", diffText},
    };
}

QVariantMap DowngradeCandidate::toVariantMap() const {
    return {
        {"name", name},
        {"version", version},
        {"arch", arch},
        {"repository", repository},
        {"nevra", nevra},
    };
}

namespace Parsers {

namespace {

QStringList archAliases(const QString &arch) {
    if (arch == "x86_64")
        return {"x86_64", "amd64", "x64", "linux64", "64bit", "64-bit"};
    if (arch == "aarch64")
        return {"aarch64", "arm64"};
    return {arch};
}

QStringList wrongArchTokens(const QString &arch) {
    if (arch == "x86_64")
        return {"aarch64", "arm64", "armv7", "armhf", "ppc64", "s390x", "riscv", "i386", "i686", "386"};
    if (arch == "aarch64")
        return {"x86_64", "amd64", "x64", "i386", "i686", "ppc64", "s390x", "riscv"};
    return {};
}

QString decodeHtmlEntities(QString text) {
    text.replace("&amp;", "&");
    text.replace("&lt;", "<");
    text.replace("&gt;", ">");
    text.replace("&quot;", "\"");
    text.replace("&#39;", "'");
    text.replace("&#x27;", "'");
    text.replace("&nbsp;", " ");
    static const QRegularExpression numEntRe(R"(&#(\d+);)");
    auto it = numEntRe.globalMatch(text);
    QVector<QPair<QString, QString>> replacements;
    while (it.hasNext()) {
        const auto m = it.next();
        bool ok = false;
        const int code = m.captured(1).toInt(&ok);
        if (ok && code > 0 && code < 0x10000)
            replacements.append({m.captured(0), QString(QChar(code))});
    }
    for (const auto &r : replacements)
        text.replace(r.first, r.second);
    return text;
}

QString stripHtmlTags(QString html) {
    static const QRegularExpression tagRe(R"(<[^>]*>)");
    html.remove(tagRe);
    html = decodeHtmlEntities(html);
    static const QRegularExpression wsRe(R"(\s+)");
    html.replace(wsRe, " ");
    return html.trimmed();
}

} // namespace

QString hostArch() {
    const QString m = QSysInfo::currentCpuArchitecture().toLower();
    if (m == "x86_64" || m == "amd64")
        return QStringLiteral("x86_64");
    if (m == "aarch64" || m == "arm64")
        return QStringLiteral("aarch64");
    return m;
}

QString classifyFilename(const QString &fileName) {
    const QString lower = fileName.trimmed().toLower();
    if (lower.isEmpty())
        return {};

    static const QStringList kIgnoredExts = {
        ".sha256", ".sha512", ".md5", ".sig", ".asc", ".zsync",
        ".part", ".crdownload", ".tmp", ".exe", ".msi", ".dmg",
        ".pkg", ".blockmap", ".pdf", ".txt", ".md"
    };
    for (const QString &ext : kIgnoredExts) {
        if (lower.endsWith(ext))
            return {};
    }

    if (lower.endsWith(".appimage"))
        return QStringLiteral("appimage");

    static const QRegularExpression archPkgRe(
        R"(\.pkg\.tar(?:\.(?:zst|xz|gz|bz2|lz4|lzo|lz|z))?$)");
    if (archPkgRe.match(lower).hasMatch())
        return QStringLiteral("pkg");

    if (lower.endsWith(".deb"))
        return QStringLiteral("deb");

    if (lower.endsWith(".rpm"))
        return QStringLiteral("rpm");

    if (lower.endsWith(".flatpakref"))
        return QStringLiteral("flatpakref");

    for (const char *ext : {".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.bz2", ".tbz2", ".tar.zst", ".zip"}) {
        if (lower.endsWith(QLatin1String(ext)))
            return QStringLiteral("archive");
    }

    for (const char *ext : {".sh", ".run", ".bin"}) {
        if (lower.endsWith(QLatin1String(ext)))
            return QStringLiteral("script");
    }

    return {};
}

bool isLinuxAssetName(const QString &fileName, const QString &arch) {
    const QString lower = fileName.toLower();
    const QString kind = classifyFilename(lower);
    if (kind.isEmpty())
        return false;

    static const QStringList kNonLinux = {
        "windows", "win32", "win64", "mingw", "msvc", "macos", "darwin",
        "osx", "apple", "android", "ios", "freebsd", "openbsd", "netbsd"
    };
    for (const QString &tok : kNonLinux) {
        if (lower.contains(tok))
            return false;
    }

    const QString targetArch = arch.isEmpty() ? hostArch() : arch.toLower();
    const QString normArch = (targetArch.contains("arm64") || targetArch.contains("aarch64"))
                                 ? QStringLiteral("aarch64")
                                 : QStringLiteral("x86_64");
    for (const QString &tok : wrongArchTokens(normArch)) {
        if (lower.contains(tok))
            return false;
    }

    if (kind == "pkg" || kind == "appimage" || kind == "deb" || kind == "rpm" || kind == "flatpakref")
        return true;

    // For archives / scripts, exclude source tarballs and require Linux or matching arch hints.
    if (lower.contains("-src.") || lower.contains("_src.") || lower.contains("source") || lower.contains("sources"))
        return false;

    QStringList hints = {"linux", "arch", "ubuntu", "debian", "fedora", "gnu"};
    hints.append(archAliases(normArch));
    for (const QString &tok : hints) {
        if (lower.contains(tok))
            return true;
    }
    return false;
}

int assetRank(const QString &kind, const QString &fileName, const QString &arch, const QString &preferKind) {
    const QString lower = fileName.toLower();
    const QString targetArch = arch.isEmpty() ? hostArch() : arch.toLower();
    const QString normArch = (targetArch.contains("arm64") || targetArch.contains("aarch64"))
                                 ? QStringLiteral("aarch64")
                                 : QStringLiteral("x86_64");

    int base = 10;
    if (kind == "rpm") base = 100;
    else if (kind == "appimage") base = 92;
    else if (kind == "flatpakref") base = 82;
    else if (kind == "archive") base = 70;
    else if (kind == "deb") base = 64;
    else if (kind == "pkg") base = 58;
    else if (kind == "script") base = 35;

    if (!preferKind.isEmpty()) {
        if (kind == preferKind)
            base += 40;
        else if ((preferKind == "archive" || preferKind == "deb" || preferKind == "rpm" || preferKind == "pkg") &&
                 (kind == "rpm" || kind == "archive" || kind == "deb" || kind == "pkg"))
            base += 15;
    }

    for (const QString &tok : archAliases(normArch)) {
        if (lower.contains(tok)) {
            base += 15;
            break;
        }
    }
    if (lower.contains("fedora") || lower.contains(".fc")) base += 15;
    if (lower.contains("linux")) base += 10;
    if (lower.contains("musl")) base -= 5;
    return base;
}

QString extractVersionFromText(const QString &text) {
    if (text.isEmpty())
        return {};
    static const QRegularExpression archNoiseRe(
        R"((?:x86_64|amd64|arm64|aarch64|fc\d+|el\d+|win64|win32|64bit|32bit))",
        QRegularExpression::CaseInsensitiveOption);
    QString cleaned = text;
    cleaned.replace(archNoiseRe, " ");
    static const QRegularExpression verRe(R"((?:^|[^0-9A-Za-z])v?(\d+\.\d+(?:\.\d+){0,2})(?:$|[^0-9]))");
    if (auto m = verRe.match(cleaned); m.hasMatch())
        return m.captured(1);
    return {};
}

QVector<SearchResult> parseDnfRepoquery(const QString &output) {
    QVector<SearchResult> results;
    QHash<QString, int> indexByName;
    const QString arch = hostArch();

    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList cols = rawLine.split('\t');
        if (cols.size() < 4)
            continue;
        const QString name = cols[0].trimmed();
        const QString evr = cols[1].trimmed();
        const QString pkgArch = cols[2].trimmed();
        const QString repo = cols[3].trimmed();
        const QString summary = cols.size() > 4 ? cols[4].trimmed() : QString();
        const QString url = cols.size() > 5 ? cols[5].trimmed() : QString();

        if (name.isEmpty())
            continue;
        if (!pkgArch.isEmpty() && pkgArch != arch && pkgArch != "noarch" && pkgArch != "src")
            continue;

        SearchResult item;
        item.source = repo.startsWith("copr:") ? QStringLiteral("copr") : QStringLiteral("repo");
        item.kind = item.source;
        item.repository = repo.isEmpty() ? QStringLiteral("fedora") : repo;
        item.name = name;
        item.displayName = name;
        item.packageId = name;
        item.id = item.source + ":" + name;
        item.version = evr;
        item.arch = pkgArch.isEmpty() ? arch : pkgArch;
        item.description = summary;
        item.url = url;

        if (indexByName.contains(name)) {
            // Keep the newest version when both 'fedora' and 'updates' list the same package.
            const int idx = indexByName.value(name);
            if (compareVersions(evr, results[idx].version) > 0)
                results[idx] = item;
        } else {
            indexByName.insert(name, results.size());
            results.append(item);
        }
    }
    return results;
}

QVector<SearchResult> parseDnfSearch(const QString &output) {
    QVector<SearchResult> results;
    QSet<QString> seen;
    const QString arch = hostArch();
    // Matches both dnf5 (" ripgrep.x86_64\tLine-oriented search tool") and dnf4 ("ripgrep.x86_64 : Line-oriented search tool").
    static const QRegularExpression dnf5Re(R"(^\s*([^\s.]+)\.([A-Za-z0-9_]+)\t+(.*)$)");
    static const QRegularExpression dnf4Re(R"(^\s*([^\s.]+)\.([A-Za-z0-9_]+)\s*:\s*(.*)$)");

    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        if (rawLine.startsWith("Matched fields:") || rawLine.startsWith("===") || rawLine.startsWith("Last metadata"))
            continue;
        auto m = dnf5Re.match(rawLine);
        if (!m.hasMatch())
            m = dnf4Re.match(rawLine);
        if (!m.hasMatch())
            continue;
        const QString name = m.captured(1).trimmed();
        const QString pkgArch = m.captured(2).trimmed();
        const QString summary = m.captured(3).trimmed();
        if (name.isEmpty() || seen.contains(name))
            continue;
        if (pkgArch != arch && pkgArch != "noarch")
            continue;
        seen.insert(name);

        SearchResult item;
        item.source = "repo";
        item.kind = "repo";
        item.repository = "fedora";
        item.name = name;
        item.displayName = name;
        item.packageId = name;
        item.id = "repo:" + name;
        item.arch = pkgArch;
        item.description = summary;
        results.append(item);
    }
    return results;
}

QVector<SearchResult> parseCoprSearchJson(const QByteArray &json, QString *error) {
    QVector<SearchResult> results;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid Fedora COPR response";
        return results;
    }

    const QJsonArray items = doc.object().value("items").toArray();
    const QString arch = hostArch();
    QSet<QString> seen;

    for (const auto &val : items) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        const QString owner = obj.value("ownername").toString().trimmed();
        const QString projName = obj.value("name").toString().trimmed();
        const QString fullName = obj.value("full_name").toString(!owner.isEmpty() && !projName.isEmpty() ? (owner + "/" + projName) : QString()).trimmed();
        if (fullName.isEmpty() || seen.contains(fullName))
            continue;

        // Filter to projects that have at least one Fedora chroot when chroot_repos is present.
        const QJsonObject chroots = obj.value("chroot_repos").toObject();
        bool hasFedoraChroot = chroots.isEmpty();
        for (auto it = chroots.constBegin(); it != chroots.constEnd(); ++it) {
            if (it.key().startsWith("fedora-")) {
                hasFedoraChroot = true;
                break;
            }
        }
        if (!hasFedoraChroot)
            continue;

        seen.insert(fullName);
        SearchResult item;
        item.source = "copr";
        item.kind = "copr";
        item.repository = "copr:" + fullName;
        item.name = projName.isEmpty() ? fullName : projName;
        item.displayName = fullName;
        item.packageId = projName.isEmpty() ? fullName : projName;
        item.id = "copr:" + fullName;
        item.maintainer = owner;
        item.description = obj.value("description").toString().trimmed();
        if (item.description.isEmpty())
            item.description = QString("Fedora COPR repository %1").arg(fullName);
        item.url = obj.value("homepage").toString().trimmed();
        if (item.url.isEmpty())
            item.url = "https://copr.fedorainfracloud.org/coprs/" + fullName + "/";
        item.arch = arch;
        results.append(item);
        if (results.size() >= 25)
            break;
    }
    return results;
}

QHash<QString, QString> parseRpmInstalled(const QString &output) {
    QHash<QString, QString> installed;
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList cols = rawLine.split('\t');
        if (cols.size() >= 2) {
            const QString name = cols[0].trimmed();
            const QString ver = cols[1].trimmed();
            if (!name.isEmpty())
                installed.insert(name, ver);
        } else {
            const QStringList parts = rawLine.trimmed().split(' ', Qt::SkipEmptyParts);
            if (parts.size() >= 2)
                installed.insert(parts[0], parts[1]);
        }
    }
    return installed;
}

QHash<QString, QString> parseDnfCheckUpgrade(const QString &output) {
    QHash<QString, QString> updates;
    static const QRegularExpression lineRe(R"(^([^\s.]+)\.(?:x86_64|aarch64|noarch|i686|armv7hl)\s+(\S+)\s+(\S+))");
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith("Upgrades") || line.startsWith("Obsoleting") ||
            line.startsWith("Last metadata") || line.startsWith("Updating and loading")) {
            continue;
        }
        if (auto m = lineRe.match(line); m.hasMatch())
            updates.insert(m.captured(1), m.captured(2));
    }
    return updates;
}

QVector<RepoEntry> parseDnfRepolist(const QString &output) {
    QVector<RepoEntry> repos;
    static const QRegularExpression rowRe(R"(^(\S+)\s+(.+?)\s+(enabled|disabled)\s*$)");
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith("repo id", Qt::CaseInsensitive) || line.startsWith("Updating "))
            continue;
        const auto m = rowRe.match(line);
        if (!m.hasMatch())
            continue;
        RepoEntry r;
        r.id = m.captured(1).trimmed();
        r.name = m.captured(2).trimmed();
        r.enabled = (m.captured(3).compare("enabled", Qt::CaseInsensitive) == 0);
        r.isCopr = r.id.startsWith("copr:", Qt::CaseInsensitive);
        r.isRpmFusion = r.id.contains("rpmfusion", Qt::CaseInsensitive);
        repos.append(r);
    }
    return repos;
}

QVector<DnfHistoryEntry> parseDnfHistoryList(const QString &output) {
    QVector<DnfHistoryEntry> entries;
    // Matches both dnf5 (" 2 dnf5 install foo  2026-11-01 06:47:42  1")
    // and dnf4 (" 2 | install foo | 2026-11-01 06:47 | Install | 1").
    static const QRegularExpression dnf4Re(R"(^\s*(\d+)\s*\|\s*(.+?)\s*\|\s*([^|]+?)\s*\|\s*([^|]+?)\s*\|\s*(\d+))");
    static const QRegularExpression dnf5Re(R"(^\s*(\d+)\s+(.+?)\s+(\d{4}-\d{2}-\d{2}\s+\d{2}:\d{2}:\d{2})(?:\s+([A-Za-z][A-Za-z,\s-]*?))?\s+(\d+)\s*$)");
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        if (rawLine.contains("Command line") || rawLine.trimmed().startsWith("---"))
            continue;
        if (auto m = dnf4Re.match(rawLine); m.hasMatch()) {
            DnfHistoryEntry e;
            e.id = m.captured(1).toInt();
            e.commandLine = m.captured(2).trimmed();
            e.dateTime = m.captured(3).trimmed();
            e.actions = m.captured(4).trimmed();
            e.alteredCount = m.captured(5).toInt();
            entries.append(e);
        } else if (auto m = dnf5Re.match(rawLine); m.hasMatch()) {
            DnfHistoryEntry e;
            e.id = m.captured(1).toInt();
            e.commandLine = m.captured(2).trimmed();
            e.dateTime = m.captured(3).trimmed();
            e.actions = m.captured(4).trimmed();
            e.alteredCount = m.captured(5).toInt();
            if (e.actions.isEmpty()) {
                if (e.commandLine.contains("install", Qt::CaseInsensitive)) e.actions = "Install";
                else if (e.commandLine.contains("upgrade", Qt::CaseInsensitive)) e.actions = "Upgrade";
                else if (e.commandLine.contains("remove", Qt::CaseInsensitive)) e.actions = "Remove";
                else if (e.commandLine.contains("downgrade", Qt::CaseInsensitive)) e.actions = "Downgrade";
                else e.actions = "Transaction";
            }
            entries.append(e);
        }
    }
    return entries;
}

QSet<QString> parseVersionlockList(const QString &output) {
    QSet<QString> locked;
    static const QRegularExpression pkgNameRe(R"(^Package name:\s*(\S+))");
    static const QRegularExpression nevraRe(R"(^(?:\d+:)?([A-Za-z0-9_+.-]+?)-[0-9])");
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith("Updating "))
            continue;
        if (auto m = pkgNameRe.match(line); m.hasMatch()) {
            locked.insert(m.captured(1).trimmed());
            continue;
        }
        if (auto m = nevraRe.match(line); m.hasMatch()) {
            locked.insert(m.captured(1).trimmed());
        }
    }
    return locked;
}

QVector<DowngradeCandidate> parseDowngradeCandidates(const QString &output, const QString &installedVersion) {
    QVector<DowngradeCandidate> candidates;
    QSet<QString> seenEvr;
    const QString arch = hostArch();
    for (const QString &rawLine : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList cols = rawLine.split('\t');
        if (cols.size() < 4)
            continue;
        const QString name = cols[0].trimmed();
        const QString evr = cols[1].trimmed();
        const QString pkgArch = cols[2].trimmed();
        const QString repo = cols[3].trimmed();
        if (name.isEmpty() || evr.isEmpty() || seenEvr.contains(evr))
            continue;
        if (!pkgArch.isEmpty() && pkgArch != arch && pkgArch != "noarch")
            continue;
        if (!installedVersion.isEmpty() && compareVersions(evr, installedVersion) >= 0)
            continue;
        seenEvr.insert(evr);
        DowngradeCandidate c;
        c.name = name;
        c.version = evr;
        c.arch = pkgArch;
        c.repository = repo;
        c.nevra = QString("%1-%2.%3").arg(name, evr, pkgArch);
        candidates.append(c);
    }
    std::sort(candidates.begin(), candidates.end(), [](const DowngradeCandidate &a, const DowngradeCandidate &b) {
        return compareVersions(a.version, b.version) > 0;
    });
    return candidates;
}

QVector<FirmwareDevice> parseFwupdDevicesJson(const QByteArray &json, QString *error) {
    QVector<FirmwareDevice> devices;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid fwupdmgr JSON response";
        return devices;
    }
    const QJsonArray arr = doc.object().value("Devices").toArray();
    for (const auto &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        FirmwareDevice d;
        d.deviceId = obj.value("DeviceId").toString();
        d.name = obj.value("Name").toString();
        d.vendor = obj.value("Vendor").toString();
        d.summary = obj.value("Summary").toString();
        d.currentVersion = obj.value("Version").toString();
        d.plugin = obj.value("Plugin").toString();

        const QJsonArray flags = obj.value("Flags").toArray();
        for (const auto &f : flags) {
            if (f.toString() == "updatable")
                d.updatable = true;
        }
        const QJsonArray releases = obj.value("Releases").toArray();
        if (!releases.isEmpty() && releases.first().isObject()) {
            const QJsonObject rel = releases.first().toObject();
            const QString relVer = rel.value("Version").toString();
            if (!relVer.isEmpty() && relVer != d.currentVersion && compareVersions(relVer, d.currentVersion) > 0) {
                d.latestVersion = relVer;
                d.updateDescription = stripHtmlTags(rel.value("Description").toString());
                d.updateAvailable = true;
            }
        }
        if (!d.name.isEmpty())
            devices.append(d);
    }
    return devices;
}

QVector<FirmwareDevice> parseFwupdUpdatesJson(const QByteArray &json, QString *error) {
    QVector<FirmwareDevice> devices = parseFwupdDevicesJson(json, error);
    QVector<FirmwareDevice> updates;
    for (auto &d : devices) {
        if (!d.latestVersion.isEmpty() || d.updateAvailable) {
            d.updateAvailable = true;
            updates.append(d);
        }
    }
    return updates;
}

QVector<SearchResult> parsePacmanSearch(const QString &output) {
    QVector<SearchResult> results;
    const QStringList lines = output.split('\n');
    // Header line: "extra/jq 1.8.2-1 [installed]" or "omarchy/foo 1.0-1 (group) [installed: 0.9-1]"
    static const QRegularExpression headerRe(R"(^([^/\s]+)/([^\s]+)\s+([^\s]+)(.*)$)");

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i];
        if (line.isEmpty() || line.startsWith(' ') || line.startsWith('\t'))
            continue;
        const auto match = headerRe.match(line);
        if (!match.hasMatch())
            continue;

        SearchResult item;
        item.source = "repo";
        item.kind = "repo";
        item.repository = match.captured(1);
        item.name = match.captured(2);
        item.displayName = item.name;
        item.packageId = item.name;
        item.id = "repo:" + item.name;
        item.version = match.captured(3);
        item.arch = hostArch();
        const QString rest = match.captured(4);
        item.installedOnSystem = rest.contains("[installed");

        if (i + 1 < lines.size() && (lines[i + 1].startsWith(' ') || lines[i + 1].startsWith('\t'))) {
            item.description = lines[i + 1].trimmed();
            ++i;
        }
        results.append(item);
    }
    return results;
}

QVector<SearchResult> parseAurSearchJson(const QByteArray &json, QString *error) {
    QVector<SearchResult> results;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid AUR response";
        return results;
    }

    const QJsonObject root = doc.object();
    if (root.value("type").toString() == "error") {
        if (error)
            *error = root.value("error").toString("AUR search error");
        return results;
    }

    const QJsonArray arr = root.value("results").toArray();
    struct Scored {
        SearchResult item;
        double popularity = 0.0;
    };
    QVector<Scored> scored;
    scored.reserve(arr.size());

    for (const auto &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        SearchResult item;
        item.source = "aur";
        item.kind = "aur";
        item.repository = "aur";
        item.name = obj.value("Name").toString();
        item.displayName = item.name;
        item.packageId = obj.value("PackageBase").toString(item.name);
        item.id = "aur:" + item.name;
        item.version = obj.value("Version").toString();
        item.description = obj.value("Description").toString();
        item.url = obj.value("URL").toString();
        if (item.url.isEmpty())
            item.url = "https://aur.archlinux.org/packages/" + item.name;
        item.maintainer = obj.value("Maintainer").toString();
        item.votesOrStars = obj.value("NumVotes").toInt();
        item.arch = hostArch();
        item.outOfDate = !obj.value("OutOfDate").isNull() && obj.value("OutOfDate").toInt() > 0;
        if (!item.name.isEmpty())
            scored.append({item, obj.value("Popularity").toDouble()});
    }

    std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
        if (a.popularity != b.popularity)
            return a.popularity > b.popularity;
        return a.item.votesOrStars > b.item.votesOrStars;
    });

    const int limit = std::min<int>(scored.size(), 40);
    results.reserve(limit);
    for (int i = 0; i < limit; ++i)
        results.append(scored[i].item);
    return results;
}

QHash<QString, QString> parseAurInfoVersions(const QByteArray &json, QString *error) {
    QHash<QString, QString> versions;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid AUR info response";
        return versions;
    }

    const QJsonObject root = doc.object();
    if (root.value("type").toString() == "error") {
        if (error)
            *error = root.value("error").toString("AUR info error");
        return versions;
    }

    const QJsonArray arr = root.value("results").toArray();
    for (const auto &val : arr) {
        const QJsonObject obj = val.toObject();
        const QString name = obj.value("Name").toString();
        const QString version = obj.value("Version").toString();
        if (!name.isEmpty() && !version.isEmpty())
            versions.insert(name, version);
    }
    return versions;
}

QVector<SearchResult> parseFlathubSearchJson(const QByteArray &json, const QString &arch, QString *error) {
    QVector<SearchResult> results;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid Flathub response";
        return results;
    }

    const QString targetArch = arch.isEmpty() ? hostArch() : arch;
    const QJsonArray hits = doc.object().value("hits").toArray();
    const int limit = std::min<int>(hits.size(), 15);

    for (int i = 0; i < limit; ++i) {
        const QJsonObject hit = hits[i].toObject();
        const QJsonArray arches = hit.value("arches").toArray();
        if (!arches.isEmpty()) {
            bool matchesArch = false;
            for (const auto &a : arches) {
                if (a.toString() == targetArch) {
                    matchesArch = true;
                    break;
                }
            }
            if (!matchesArch)
                continue;
        }
        const QString appId = hit.value("app_id").toString();
        if (appId.isEmpty())
            continue;

        SearchResult item;
        item.source = "flatpak";
        item.kind = "flatpak";
        item.repository = "flathub";
        item.packageId = appId;
        item.name = appId;
        item.displayName = hit.value("name").toString(appId);
        item.id = "flatpak:" + appId;
        item.description = hit.value("summary").toString();
        item.url = "https://flathub.org/apps/" + appId;
        item.arch = targetArch;
        item.votesOrStars = hit.value("installs_last_month").toInt();
        results.append(item);
    }
    return results;
}

QVector<SearchResult> parseFlatpakSearchOutput(const QString &output) {
    QVector<SearchResult> results;
    for (const QString &line : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList parts = line.split('\t');
        if (parts.size() < 3)
            continue;
        const QString name = parts[0].trimmed();
        const QString desc = parts[1].trimmed();
        const QString appId = parts[2].trimmed();
        const QString ver = parts.size() > 3 ? parts[3].trimmed() : QString();
        const QString remote = parts.size() > 4 ? parts[4].trimmed() : QStringLiteral("flathub");
        if (appId.isEmpty() || appId.compare("Application ID", Qt::CaseInsensitive) == 0)
            continue;

        SearchResult item;
        item.source = "flatpak";
        item.kind = "flatpak";
        item.repository = remote.isEmpty() ? QStringLiteral("flathub") : remote;
        item.packageId = appId;
        item.name = appId;
        item.displayName = name.isEmpty() ? appId : name;
        item.id = "flatpak:" + appId;
        item.version = ver;
        item.description = desc;
        item.url = "https://flathub.org/apps/" + appId;
        item.arch = hostArch();
        results.append(item);
        if (results.size() >= 15)
            break;
    }
    return results;
}

QVector<FlatpakInstalledEntry> parseFlatpakListOutput(const QString &output) {
    QVector<FlatpakInstalledEntry> list;
    for (const QString &line : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList parts = line.split('\t');
        if (parts.isEmpty())
            continue;
        const QString appId = parts[0].trimmed();
        if (appId.isEmpty() || appId.compare("Application ID", Qt::CaseInsensitive) == 0)
            continue;
        FlatpakInstalledEntry e;
        e.appId = appId;
        e.name = parts.size() > 1 ? parts[1].trimmed() : appId;
        e.version = parts.size() > 2 ? parts[2].trimmed() : QString();
        e.origin = parts.size() > 3 ? parts[3].trimmed() : QStringLiteral("flathub");
        e.systemScope = parts.size() > 4 && parts[4].trimmed().contains("system", Qt::CaseInsensitive);
        list.append(e);
    }
    return list;
}

QHash<QString, QString> parseFlatpakUpdatesOutput(const QString &output) {
    QHash<QString, QString> updates;
    for (const QString &line : output.split('\n', Qt::SkipEmptyParts)) {
        const QStringList parts = line.split('\t');
        if (parts.isEmpty())
            continue;
        const QString appId = parts[0].trimmed();
        if (appId.isEmpty())
            continue;
        const QString ver = (parts.size() > 1 && !parts[1].trimmed().isEmpty())
                                ? parts[1].trimmed()
                                : QStringLiteral("newer");
        updates.insert(appId, ver);
    }
    return updates;
}

QString parseFlatpakRefAppId(const QString &content) {
    bool inSection = false;
    for (const QString &rawLine : content.split('\n')) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[')) {
            inSection = (line == QLatin1String("[Flatpak Ref]"));
            continue;
        }
        if (inSection && line.startsWith("Name="))
            return line.mid(5).trimmed();
    }
    return {};
}

QVector<SearchResult> parseGithubSearchJson(const QByteArray &json, QString *error) {
    QVector<SearchResult> results;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = "Invalid GitHub response";
        return results;
    }

    const QJsonObject root = doc.object();
    if (root.contains("message") && !root.contains("items")) {
        if (error)
            *error = root.value("message").toString("GitHub API error");
        return results;
    }

    const QJsonArray items = root.value("items").toArray();
    for (const auto &val : items) {
        const QJsonObject obj = val.toObject();
        const QString fullName = obj.value("full_name").toString();
        if (fullName.isEmpty())
            continue;
        SearchResult item;
        item.source = "github";
        item.kind = "appimage";
        item.repository = fullName;
        item.name = obj.value("name").toString();
        item.displayName = item.name;
        item.packageId = fullName;
        item.id = "github:" + fullName.toLower();
        item.description = obj.value("description").toString();
        item.url = obj.value("html_url").toString();
        item.votesOrStars = obj.value("stargazers_count").toInt();
        item.maintainer = obj.value("owner").toObject().value("login").toString();
        item.arch = hostArch();
        results.append(item);
    }
    return results;
}

GithubReleaseInfo parseGithubReleaseJson(const QByteArray &json, const QString &arch, const QString &preferKind) {
    GithubReleaseInfo info;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        info.error = "Invalid GitHub release response";
        return info;
    }

    const QJsonObject root = doc.object();
    if (root.contains("message") && !root.contains("tag_name")) {
        info.error = root.value("message").toString("No published release found");
        return info;
    }

    info.tagName = root.value("tag_name").toString();
    info.releaseName = root.value("name").toString(info.tagName);
    info.htmlUrl = root.value("html_url").toString();

    const QString targetArch = arch.isEmpty() ? hostArch() : arch.toLower();
    int bestScore = -1000;
    const QJsonArray assets = root.value("assets").toArray();
    for (const auto &val : assets) {
        const QJsonObject asset = val.toObject();
        const QString name = asset.value("name").toString();
        const QString url = asset.value("browser_download_url").toString();
        if (name.isEmpty() || url.isEmpty())
            continue;
        if (!isLinuxAssetName(name, targetArch))
            continue;

        const QString kind = classifyFilename(name);
        if (kind.isEmpty() || kind == "script")
            continue;

        const int score = assetRank(kind, name, targetArch, preferKind);
        if (score > bestScore) {
            bestScore = score;
            info.assetName = name;
            info.assetKind = kind;
            info.downloadUrl = url;
            info.assetSize = asset.value("size").toVariant().toLongLong();
        }
    }

    if (bestScore < 0 || info.downloadUrl.isEmpty()) {
        info.error = "No compatible Linux release asset (.AppImage, .pkg.tar.*, .deb, or archive) found in the latest release";
        return info;
    }

    info.valid = true;
    return info;
}

QVector<SearchResult> parseGithubReleaseAssets(const QByteArray &json,
                                               const QString &fullName,
                                               const QString &repoName,
                                               const QString &repoDescription,
                                               int stars,
                                               const QString &arch) {
    QVector<SearchResult> results;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return results;
    const QJsonObject rel = doc.object();
    if (rel.contains("message") && !rel.contains("tag_name"))
        return results;

    const QString targetArch = arch.isEmpty() ? hostArch() : arch;
    const QString tag = rel.value("tag_name").toString();
    const QString htmlUrl = rel.value("html_url").toString();
    const QJsonArray assets = rel.value("assets").toArray();

    struct Ranked {
        int rank = 0;
        SearchResult item;
    };
    QVector<Ranked> matched;

    for (const auto &val : assets) {
        const QJsonObject asset = val.toObject();
        const QString aname = asset.value("name").toString();
        const QString dlUrl = asset.value("browser_download_url").toString();
        if (aname.isEmpty() || dlUrl.isEmpty() || !isLinuxAssetName(aname, targetArch))
            continue;
        const QString kind = classifyFilename(aname);
        if (kind.isEmpty())
            continue;

        SearchResult item;
        item.source = "github";
        item.kind = kind;
        item.repository = fullName;
        item.name = repoName.isEmpty() ? fullName : repoName;
        item.displayName = item.name + " — " + aname;
        item.packageId = fullName;
        item.id = "github:" + fullName.toLower();
        item.version = tag;
        item.description = repoDescription.isEmpty() ? ("GitHub release from " + fullName) : repoDescription;
        item.url = htmlUrl.isEmpty() ? ("https://github.com/" + fullName) : htmlUrl;
        item.downloadUrl = dlUrl;
        item.assetName = aname;
        item.sizeBytes = asset.value("size").toVariant().toLongLong();
        item.votesOrStars = stars;
        item.arch = targetArch;
        matched.append({assetRank(kind, aname, targetArch), item});
    }

    std::sort(matched.begin(), matched.end(), [](const Ranked &a, const Ranked &b) {
        return a.rank > b.rank;
    });

    const int limit = std::min<int>(matched.size(), 3);
    for (int i = 0; i < limit; ++i)
        results.append(matched[i].item);
    return results;
}

QVector<SearchResult> parseDuckDuckGoHtml(const QString &html, const QString &arch, int limit) {
    QVector<SearchResult> results;
    const QString targetArch = arch.isEmpty() ? hostArch() : arch;

    // Match result links (<a ... class="result__a" ... href="...">title</a>) and nearby snippet.
    static const QRegularExpression linkRe(
        R"re(<a[^>]*class="[^"]*result__a[^"]*"[^>]*href="([^"]+)"[^>]*>(.*?)</a>)re",
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression snippetRe(
        R"re(class="[^"]*result__snippet[^"]*"[^>]*>(.*?)</(?:a|div|span)>)re",
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);

    QSet<QString> seenUrls;
    auto it = linkRe.globalMatch(html);
    while (it.hasNext() && results.size() < limit) {
        const auto m = it.next();
        QString href = decodeHtmlEntities(m.captured(1).trimmed());
        if (href.contains("uddg=")) {
            const QUrl u(href.startsWith("//") ? ("https:" + href) : href);
            const QUrlQuery q(u);
            if (q.hasQueryItem("uddg"))
                href = QUrl::fromPercentEncoding(q.queryItemValue("uddg").toUtf8());
        }
        if ((!href.startsWith("http://") && !href.startsWith("https://")) || seenUrls.contains(href))
            continue;
        seenUrls.insert(href);

        const QString title = stripHtmlTags(m.captured(2));
        // Look ahead up to 1500 chars for the corresponding snippet.
        const QString tail = html.mid(m.capturedEnd(), 1500);
        QString snippet;
        if (auto sm = snippetRe.match(tail); sm.hasMatch())
            snippet = stripHtmlTags(sm.captured(1));

        const QString pathName = QFileInfo(QUrl(href).path()).fileName();
        const QString directKind = pathName.isEmpty() ? QString() : classifyFilename(pathName);

        SearchResult item;
        item.source = "web";
        item.repository = QUrl(href).host();
        item.url = href;
        item.arch = targetArch;
        item.description = snippet.isEmpty() ? href : snippet;

        if (!directKind.isEmpty() && isLinuxAssetName(pathName, targetArch)) {
            item.kind = directKind;
            item.name = sanitizeSlug(pathName);
            item.displayName = title.isEmpty() ? pathName : (title + " (" + pathName + ")");
            item.assetName = pathName;
            item.downloadUrl = href;
            item.version = extractVersionFromText(pathName);
            item.id = "web:" + href;
        } else {
            item.kind = "webpage";
            item.name = title.isEmpty() ? item.repository : title;
            item.displayName = item.name;
            item.id = "web:" + href;
        }
        results.append(item);
    }

    return results;
}

QVector<SearchResult> parseWebpageLinuxDownloads(const QString &html, const QString &baseUrl, const QString &arch, int limit) {
    QVector<SearchResult> results;
    const QString targetArch = arch.isEmpty() ? hostArch() : arch;
    const QUrl base(baseUrl);
    const QString host = base.host();

    static const QRegularExpression anchorRe(
        R"re(<a\b[^>]*\bhref\s*=\s*(?:"([^"]+)"|'([^']+)'|([^\s>]+))[^>]*>(.*?)</a>)re",
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);

    struct Ranked {
        int rank = 0;
        SearchResult item;
    };
    QVector<Ranked> found;
    QSet<QString> seen;

    auto it = anchorRe.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        QString rawHref = m.captured(1);
        if (rawHref.isEmpty()) rawHref = m.captured(2);
        if (rawHref.isEmpty()) rawHref = m.captured(3);
        rawHref = decodeHtmlEntities(rawHref.trimmed());
        if (rawHref.isEmpty() || rawHref.startsWith('#') || rawHref.startsWith("javascript:", Qt::CaseInsensitive))
            continue;

        const QUrl resolved = base.resolved(QUrl(rawHref));
        const QString fullUrl = resolved.toString();
        if ((!fullUrl.startsWith("http://") && !fullUrl.startsWith("https://")) || seen.contains(fullUrl))
            continue;

        const QString filename = QUrl::fromPercentEncoding(QFileInfo(resolved.path()).fileName().toUtf8());
        if (filename.isEmpty())
            continue;
        const QString kind = classifyFilename(filename);
        if (kind.isEmpty())
            continue;

        const QString linkText = stripHtmlTags(m.captured(4));
        if (!isLinuxAssetName(filename, targetArch)) {
            const QString combined = (filename + " " + linkText).toLower();
            const bool hasHint = combined.contains("linux") || combined.contains("arch") ||
                                 combined.contains("ubuntu") || combined.contains("debian") ||
                                 combined.contains("deb") || combined.contains("appimage");
            const bool hasBad = combined.contains("windows") || combined.contains("macos") ||
                                combined.contains("darwin") || combined.contains(".exe") ||
                                combined.contains(".dmg") || combined.contains(".msi");
            if (!hasHint || hasBad)
                continue;
        }

        seen.insert(fullUrl);
        SearchResult item;
        item.source = "web";
        item.kind = kind;
        item.repository = host;
        item.name = sanitizeSlug(filename);
        item.displayName = filename;
        item.assetName = filename;
        item.version = extractVersionFromText(filename);
        item.description = QString("Direct link found on %1").arg(host) +
                           (linkText.isEmpty() ? QString() : QString(" (%1)").arg(linkText));
        item.downloadUrl = fullUrl;
        item.url = baseUrl;
        item.arch = targetArch;
        item.id = "web:" + fullUrl;
        found.append({assetRank(kind, filename, targetArch), item});
    }

    std::sort(found.begin(), found.end(), [](const Ranked &a, const Ranked &b) {
        return a.rank > b.rank;
    });

    const int n = std::min<int>(found.size(), limit);
    for (int i = 0; i < n; ++i)
        results.append(found[i].item);
    return results;
}

ElectronManifestInfo parseElectronUpdateManifest(const QString &text,
                                                 const QString &baseUrl,
                                                 const QString &arch,
                                                 const QString &preferKind) {
    ElectronManifestInfo info;
    const QString stripped = text.trimmed();
    if (stripped.isEmpty())
        return info;

    const QString targetArch = arch.isEmpty() ? hostArch() : arch;
    const QString normArch = (targetArch.contains("arm64") || targetArch.contains("aarch64"))
                                 ? QStringLiteral("aarch64")
                                 : QStringLiteral("x86_64");
    const QStringList badArch = wrongArchTokens(normArch);

    QString version;
    QStringList rawUrls;

    if (stripped.startsWith('{')) {
        const QJsonDocument doc = QJsonDocument::fromJson(stripped.toUtf8());
        if (!doc.isObject())
            return info;
        const QJsonObject data = doc.object();
        version = data.value("version").toString(
            data.value("tag_name").toString(data.value("name").toString())).trimmed();
        for (const char *key : {"url", "download_url", "path"}) {
            const QString v = data.value(QLatin1String(key)).toString().trimmed();
            if (!v.isEmpty())
                rawUrls.append(v);
        }
        const QJsonArray files = data.value("files").toArray();
        for (const auto &val : files) {
            if (val.isObject()) {
                const QJsonObject fObj = val.toObject();
                const QString u = fObj.value("url").toString(fObj.value("path").toString()).trimmed();
                if (!u.isEmpty())
                    rawUrls.append(u);
            } else if (val.isString() && !val.toString().trimmed().isEmpty()) {
                rawUrls.append(val.toString().trimmed());
            }
        }
    } else {
        static const QRegularExpression verRe(R"(^version\s*:\s*['"]?([^'"#]+?)['"]?\s*$)", QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression urlRe(R"(^(?:-\s*)?(?:url|path)\s*:\s*['"]?([^'"#]+?)['"]?\s*$)", QRegularExpression::CaseInsensitiveOption);
        for (const QString &rawLine : stripped.split('\n')) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            if (version.isEmpty()) {
                if (auto m = verRe.match(line); m.hasMatch()) {
                    version = m.captured(1).trimmed();
                    continue;
                }
            }
            if (auto m = urlRe.match(line); m.hasMatch()) {
                const QString u = m.captured(1).trimmed();
                if (!u.isEmpty())
                    rawUrls.append(u);
            }
        }
    }

    if (version.isEmpty())
        return info;

    const QUrl base(baseUrl);
    QVector<QPair<int, QString>> candidates;
    QSet<QString> seen;

    for (const QString &relU : rawUrls) {
        const QString fullU = base.resolved(QUrl(relU)).toString();
        if (seen.contains(fullU) || (!fullU.startsWith("http://") && !fullU.startsWith("https://")))
            continue;
        seen.insert(fullU);

        const QString fname = QUrl::fromPercentEncoding(QFileInfo(QUrl(fullU).path()).fileName().toUtf8());
        const QString low = fname.toLower();
        bool wrong = false;
        for (const QString &tok : badArch) {
            if (low.contains(tok)) {
                wrong = true;
                break;
            }
        }
        if (wrong)
            continue;
        if (low.endsWith(".exe") || low.endsWith(".msi") || low.endsWith(".dmg") ||
            low.endsWith(".pkg") || low.endsWith(".blockmap") || low.endsWith(".sha256") || low.endsWith(".sha512"))
            continue;

        const QString kind = fname.isEmpty() ? QString() : classifyFilename(fname);
        if (!kind.isEmpty())
            candidates.append({assetRank(kind, fname, normArch, preferKind), fullU});
        else if (candidates.isEmpty())
            candidates.append({1, fullU});
    }

    std::sort(candidates.begin(), candidates.end(), [](const auto &a, const auto &b) {
        return a.first > b.first;
    });

    if (version.startsWith('v') || version.startsWith('V')) {
        if (version.size() > 1 && version[1].isDigit())
            version = version.mid(1);
    }

    info.valid = true;
    info.version = version;
    if (!candidates.isEmpty())
        info.downloadUrl = candidates.first().second;
    return info;
}

ManualOnlineSource parseManualOnlineSource(const QString &rawInput) {
    ManualOnlineSource out;
    const QString raw = rawInput.trimmed();
    if (raw.isEmpty()) {
        out.valid = true;
        out.cleared = true;
        return out;
    }

    if (raw.startsWith("aur:", Qt::CaseInsensitive)) {
        QString pkg = raw.mid(4).trimmed();
        while (pkg.startsWith('/')) pkg.remove(0, 1);
        while (pkg.endsWith('/')) pkg.chop(1);
        if (!pkg.isEmpty()) {
            out.valid = true;
            out.aurPkgbase = pkg;
            out.sourceLabel = QString("AUR (%1)").arg(pkg);
            return out;
        }
    }

    static const QRegularExpression aurUrlRe(
        R"(^https?://aur\.archlinux\.org/packages/([A-Za-z0-9@._+-]+)/?$)",
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = aurUrlRe.match(raw); m.hasMatch()) {
        out.valid = true;
        out.aurPkgbase = m.captured(1);
        out.sourceLabel = QString("AUR (%1)").arg(out.aurPkgbase);
        return out;
    }

    const QString gh = parseGithubRepoReference(raw);
    if (!gh.isEmpty()) {
        out.valid = true;
        out.githubRepo = gh;
        out.sourceLabel = QString("GitHub (%1)").arg(gh);
        return out;
    }

    if (raw.startsWith("http://") || raw.startsWith("https://")) {
        const QString host = QUrl(raw).host();
        out.valid = true;
        out.updateFeedUrl = raw;
        out.sourceLabel = QString("Online URL (%1)").arg(host.isEmpty() ? raw : host);
        return out;
    }

    out.error = QStringLiteral("Enter a valid https:// URL, GitHub 'owner/repo', 'aur:package-name', or leave blank for auto-detection.");
    return out;
}

QHash<QString, QString> parseCheckupdatesOutput(const QString &output) {
    QHash<QString, QString> updates;
    const QStringList lines = output.split('\n', Qt::SkipEmptyParts);
    static const QRegularExpression re(R"(^([^\s]+)\s+([^\s]+)\s+->\s+([^\s]+)$)");
    for (const QString &line : lines) {
        const auto match = re.match(line.trimmed());
        if (match.hasMatch())
            updates.insert(match.captured(1), match.captured(3));
    }
    return updates;
}

QHash<QString, QString> parsePacmanInstalled(const QString &output) {
    QHash<QString, QString> installed;
    const QStringList lines = output.split('\n', Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const int sep = line.indexOf(' ');
        if (sep > 0)
            installed.insert(line.left(sep), line.mid(sep + 1).trimmed());
    }
    return installed;
}

namespace {

int compareVersionSegment(const QString &a, const QString &b) {
    int i = 0, j = 0;
    const int n = a.size(), m = b.size();
    while (i < n || j < m) {
        while (i < n && !a[i].isLetterOrNumber()) ++i;
        while (j < m && !b[j].isLetterOrNumber()) ++j;
        if (i >= n && j >= m)
            return 0;
        if (i >= n)
            return -1;
        if (j >= m)
            return 1;

        const bool digitA = a[i].isDigit();
        const bool digitB = b[j].isDigit();
        if (digitA != digitB)
            return digitA ? 1 : -1;

        if (digitA) {
            int startA = i;
            while (i < n && a[i].isDigit()) ++i;
            int startB = j;
            while (j < m && b[j].isDigit()) ++j;
            QStringView numA = QStringView(a).mid(startA, i - startA);
            QStringView numB = QStringView(b).mid(startB, j - startB);
            while (numA.size() > 1 && numA.startsWith('0')) numA = numA.mid(1);
            while (numB.size() > 1 && numB.startsWith('0')) numB = numB.mid(1);
            if (numA.size() != numB.size())
                return numA.size() < numB.size() ? -1 : 1;
            const int cmp = numA.compare(numB);
            if (cmp != 0)
                return cmp < 0 ? -1 : 1;
        } else {
            int startA = i;
            while (i < n && a[i].isLetter()) ++i;
            int startB = j;
            while (j < m && b[j].isLetter()) ++j;
            const int cmp = QStringView(a).mid(startA, i - startA).compare(QStringView(b).mid(startB, j - startB));
            if (cmp != 0)
                return cmp < 0 ? -1 : 1;
        }
    }
    return 0;
}

void splitEpochPkgrel(QString v, int &epoch, QString &ver, QString &rel) {
    v = v.trimmed();
    if ((v.startsWith('v') || v.startsWith('V')) && v.size() > 1 && v[1].isDigit())
        v = v.mid(1);
    epoch = 0;
    const int colon = v.indexOf(':');
    if (colon > 0) {
        bool ok = false;
        const int parsed = v.left(colon).toInt(&ok);
        if (ok) {
            epoch = parsed;
            v = v.mid(colon + 1);
        }
    }
    const int dash = v.lastIndexOf('-');
    if (dash > 0) {
        ver = v.left(dash);
        rel = v.mid(dash + 1);
    } else {
        ver = v;
        rel.clear();
    }
}

} // namespace

int compareVersions(const QString &a, const QString &b) {
    if (a == b)
        return 0;
    int epochA = 0, epochB = 0;
    QString verA, relA, verB, relB;
    splitEpochPkgrel(a, epochA, verA, relA);
    splitEpochPkgrel(b, epochB, verB, relB);

    if (epochA != epochB)
        return epochA < epochB ? -1 : 1;
    const int verCmp = compareVersionSegment(verA, verB);
    if (verCmp != 0)
        return verCmp;
    if (relA.isEmpty() && relB.isEmpty())
        return 0;
    if (relA.isEmpty())
        return -1;
    if (relB.isEmpty())
        return 1;
    return compareVersionSegment(relA, relB);
}

QString parseGithubRepoReference(const QString &input) {
    QString trimmed = input.trimmed();
    if (trimmed.startsWith("git+"))
        trimmed = trimmed.mid(4);
    static const QRegularExpression urlRe(R"(^https?://(?:www\.)?github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?(?:/.*|#.*|\?.*)?$)");
    auto match = urlRe.match(trimmed);
    if (match.hasMatch()) {
        const QString owner = match.captured(1);
        static const QSet<QString> kReserved = {"features", "topics", "orgs", "sponsors", "settings", "explore"};
        if (!kReserved.contains(owner.toLower()))
            return owner + "/" + match.captured(2);
    }

    static const QRegularExpression slugRe(R"(^([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+)$)");
    match = slugRe.match(trimmed);
    if (match.hasMatch())
        return match.captured(1) + "/" + match.captured(2);
    return {};
}

QString sanitizeSlug(const QString &input) {
    QString out;
    out.reserve(input.size());
    bool lastDash = false;
    for (const QChar c : input.toLower()) {
        if (c.isLetterOrNumber()) {
            out.append(c);
            lastDash = false;
        } else if (!lastDash && !out.isEmpty()) {
            out.append('-');
            lastDash = true;
        }
    }
    while (out.endsWith('-'))
        out.chop(1);
    return out.isEmpty() ? QString("app") : out;
}

QString desktopFileContents(const QString &slug,
                            const QString &displayName,
                            const QString &description,
                            const QString &execPath,
                            const QString &iconName,
                            const QString &category,
                            const QString &mimeType,
                            const QString &extraExecFlags) {
    auto clean = [](QString s) {
        return s.replace('\n', ' ').replace('\r', ' ').trimmed();
    };
    const QString name = clean(displayName.isEmpty() ? slug : displayName);
    const QString comment = clean(description.isEmpty() ? QStringLiteral("Installed by Parcel") : description);
    const QString icon = iconName.isEmpty() ? QStringLiteral("parcel") : iconName;
    const QString cat = category.isEmpty() ? QStringLiteral("Utility") : category;
    QString out = QString(
                      "[Desktop Entry]\n"
                      "Type=Application\n"
                      "Name=%1\n"
                      "Comment=%2\n"
                      "Exec=\"%3\"%4 %%U\n"
                      "TryExec=%3\n"
                      "Icon=%5\n"
                      "Terminal=false\n"
                      "StartupNotify=true\n"
                      "Categories=%6;\n"
                      "StartupWMClass=%7\n"
                      "X-Parcel-Managed=true\n")
                      .arg(name, comment, execPath, extraExecFlags, icon, cat, slug);
    if (!mimeType.isEmpty())
        out += "MimeType=" + mimeType + "\n";
    return out;
}

QString formatByteSize(qint64 bytes, bool showSign) {
    if (bytes < 0 && !showSign)
        return {};
    const bool negative = bytes < 0;
    const double absBytes = static_cast<double>(negative ? -bytes : bytes);
    const QString prefix = negative ? QStringLiteral("-") : (showSign && bytes > 0 ? QStringLiteral("+") : QString());
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    constexpr double kTiB = 1024.0 * 1024.0 * 1024.0 * 1024.0;
    if (absBytes >= kTiB)
        return prefix + QString::number(absBytes / kTiB, 'f', 2) + " TiB";
    if (absBytes >= kGiB)
        return prefix + QString::number(absBytes / kGiB, 'f', 2) + " GiB";
    if (absBytes >= kMiB)
        return prefix + QString::number(absBytes / kMiB, 'f', 2) + " MiB";
    if (absBytes >= kKiB)
        return prefix + QString::number(absBytes / kKiB, 'f', 1) + " KiB";
    return prefix + QString::number(static_cast<qint64>(absBytes)) + " B";
}

OperationProgressUpdate parseOperationProgress(const QString &rawLine, bool isBuild, double currentProgress) {
    static const QRegularExpression ansiRe(R"(\x1B\[[0-9;?]*[ -/]*[@-~])");
    QString line = rawLine;
    line.remove(ansiRe);
    line = line.trimmed();
    if (line.isEmpty())
        return {};

    auto make = [](double progress, const QString &detail) {
        OperationProgressUpdate u;
        u.matched = true;
        u.progress = progress;
        u.detail = detail;
        return u;
    };

    static const QRegularExpression stepCountRe(R"(^\(\s*(\d+)\s*/\s*(\d+)\s*\)\s+(.+)$)");
    static const QRegularExpression dnfStepRe(R"(^\[\s*(\d+)\s*/\s*(\d+)\s*\]\s+(Installing|Upgrading|Removing|Reinstalling|Downgrading|Verifying|Running scriptlet|Preparing|Total)\b(.*)$)");
    static const QRegularExpression totalDownloadRe(R"(^Total\s*\(\s*(\d+)\s*/\s*(\d+)\s*\).*?(\d+)%)");
    static const QRegularExpression trailingPctRe(R"(\s(\d{1,3})%$)");
    static const QRegularExpression ninjaStepRe(R"(^\[\s*(\d+)\s*/\s*(\d+)\s*\]\s+(.+)$)");
    static const QRegularExpression cargoCompileRe(R"(^(Compiling|Downloading|Downloaded|Linking|Finished)\s+(.+)$)");

    // Fedora DNF5 / DNF4 / rpmbuild / fwupdmgr progress lines
    if (line.startsWith("Updating and loading repositories"))
        return make(0.08, "Updating Fedora repositories…");
    if (line.startsWith("Repositories loaded"))
        return make(0.16, "Repositories loaded");
    if (line.startsWith("Downloading Packages") || line.startsWith("Downloading packages"))
        return make(0.24, "Downloading RPM packages…");
    if (line.startsWith("Running transaction check"))
        return make(0.58, "Running RPM transaction check…");
    if (line.startsWith("Transaction check succeeded"))
        return make(0.64, "Transaction check succeeded");
    if (line.startsWith("Running transaction test"))
        return make(0.68, "Testing RPM transaction…");
    if (line.startsWith("Transaction test succeeded"))
        return make(0.73, "Transaction test succeeded");
    if (line.startsWith("Running transaction"))
        return make(0.76, "Applying RPM transaction…");
    if (line.startsWith("Complete!"))
        return make(0.99, "Transaction complete");
    if (line.startsWith("Executing(%prep)"))
        return make(0.32, "Preparing RPM build…");
    if (line.startsWith("Executing(%build)"))
        return make(0.48, "Building RPM package…");
    if (line.startsWith("Executing(%install)"))
        return make(0.65, "Staging RPM install tree…");
    if (line.startsWith("Processing files:"))
        return make(0.78, "Packaging RPM files…");
    if (line.startsWith("Wrote:") && line.endsWith(".rpm"))
        return make(0.88, "Installing built RPM…");
    if (line.startsWith("Decompressing") || line.startsWith("Writing…") || line.startsWith("Restarting device"))
        return make(0.65, line);
    if (auto m = dnfStepRe.match(line); m.hasMatch()) {
        const int cur = m.captured(1).toInt();
        const int tot = m.captured(2).toInt();
        const QString verb = m.captured(3);
        const QString rest = m.captured(4).trimmed();
        if (tot > 0 && cur >= 0 && cur <= tot) {
            const double frac = static_cast<double>(cur) / static_cast<double>(tot);
            const double base = (verb == "Total") ? 0.25 : 0.76;
            const double span = (verb == "Total") ? 0.30 : 0.22;
            return make(base + span * frac, QString("[%1/%2] %3 %4").arg(cur).arg(tot).arg(verb, rest).trimmed());
        }
    }

    if (isBuild) {
        if (line.startsWith(":: Checking for conflicts") || line.startsWith(":: Checking for inner conflicts"))
            return make(0.05, "Checking for conflicts…");
        if (line.contains("PKGBUILD up to date") || line.contains("Downloaded PKGBUILD") || line.contains("Downloading PKGBUILD"))
            return make(0.10, "Fetching PKGBUILD…");
        if (line.startsWith("==> Making package:"))
            return make(0.22, "Making package…");
        if (line.startsWith("==> Checking runtime dependencies"))
            return make(0.25, "Checking runtime dependencies…");
        if (line.startsWith("==> Checking buildtime dependencies"))
            return make(0.28, "Checking build dependencies…");
        if (line.startsWith("==> Retrieving sources"))
            return make(0.32, "Downloading sources…");
        if (line.startsWith("==> Validating source files"))
            return make(0.38, "Validating source files…");
        if (line.startsWith("==> Extracting sources"))
            return make(0.42, "Extracting sources…");
        if (line.startsWith("==> Starting prepare()"))
            return make(0.46, "Preparing sources…");
        if (line.startsWith("==> Starting build()"))
            return make(0.50, "Building from source…");
        if (line.startsWith("==> Entering fakeroot environment"))
            return make(0.78, "Packaging…");
        if (line.startsWith("==> Starting package()"))
            return make(0.80, "Packaging…");
        if (line.startsWith("==> Tidying install"))
            return make(0.83, "Tidying install…");
        if (line.startsWith("==> Creating package"))
            return make(0.86, "Creating package archive…");
        if (line.startsWith("==> Finished making:"))
            return make(0.90, "Installing built package…");

        if (auto m = ninjaStepRe.match(line); m.hasMatch()) {
            const int cur = m.captured(1).toInt();
            const int tot = m.captured(2).toInt();
            if (tot > 0 && cur >= 0 && cur <= tot) {
                const double frac = static_cast<double>(cur) / static_cast<double>(tot);
                return make(0.50 + 0.27 * frac, QString("[%1/%2] %3").arg(cur).arg(tot).arg(m.captured(3)));
            }
        }

        if (auto m = cargoCompileRe.match(line); m.hasMatch()) {
            const QString verb = m.captured(1);
            QString target = m.captured(2).trimmed();
            const int parenIdx = target.indexOf(" (");
            if (parenIdx > 0)
                target = target.left(parenIdx);
            const double next = (verb == "Finished")
                                    ? 0.77
                                    : (currentProgress < 0.50 ? 0.52 : std::min(0.76, currentProgress + 0.002));
            return make(next, verb + " " + target);
        }

        const bool finalInstall = currentProgress >= 0.88;
        if (line.startsWith("resolving dependencies"))
            return make(finalInstall ? 0.91 : 0.12, "Resolving dependencies…");
        if (line.startsWith(":: Retrieving packages"))
            return make(finalInstall ? 0.92 : 0.14, finalInstall ? "Retrieving packages…" : "Downloading dependencies…");
        if (line.startsWith("loading package files"))
            return make(finalInstall ? 0.92 : 0.16, "Loading package files…");
        if (line.startsWith("checking for file conflicts"))
            return make(finalInstall ? 0.93 : 0.17, "Checking for file conflicts…");
        if (line.startsWith(":: Processing package changes"))
            return make(finalInstall ? 0.94 : 0.18, finalInstall ? "Installing package…" : "Installing dependencies…");
        if (line.startsWith(":: Running post-transaction hooks"))
            return make(finalInstall ? 0.97 : 0.20, "Running post-transaction hooks…");
        if (auto m = stepCountRe.match(line); m.hasMatch()) {
            const int cur = m.captured(1).toInt();
            const int tot = m.captured(2).toInt();
            if (tot > 0 && cur >= 0 && cur <= tot) {
                const double frac = static_cast<double>(cur) / static_cast<double>(tot);
                const QString rest = m.captured(3).trimmed();
                if (finalInstall) {
                    const double base = currentProgress >= 0.97 ? 0.97 : 0.94;
                    const double span = currentProgress >= 0.97 ? 0.02 : 0.03;
                    return make(base + span * frac, QString("(%1/%2) %3").arg(cur).arg(tot).arg(rest));
                }
                return make(0.18 + 0.03 * frac, QString("(%1/%2) %3").arg(cur).arg(tot).arg(rest));
            }
        }
        return {};
    }

    // Repo pacman / flatpak install / update / uninstall
    if (line.startsWith(":: Synchronizing package databases"))
        return make(0.05, "Synchronizing package databases…");
    if (line.startsWith("resolving dependencies"))
        return make(0.10, "Resolving dependencies…");
    if (line.startsWith("looking for conflicting packages"))
        return make(0.15, "Checking for conflicts…");
    if (line.startsWith(":: Retrieving packages"))
        return make(0.20, "Downloading packages…");
    if (auto m = totalDownloadRe.match(line); m.hasMatch()) {
        const int pct = std::clamp(m.captured(3).toInt(), 0, 100);
        return make(0.20 + 0.35 * (pct / 100.0),
                    QString("Downloading packages (%1/%2)…").arg(m.captured(1), m.captured(2)));
    }
    if (currentProgress >= 0.19 && currentProgress < 0.56) {
        if (auto m = trailingPctRe.match(line); m.hasMatch()) {
            const int pct = std::clamp(m.captured(1).toInt(), 0, 100);
            const QString pkg = line.section(' ', 0, 0);
            if (!pkg.isEmpty())
                return make(0.20 + 0.35 * (pct / 100.0), QString("Downloading %1 (%2%)").arg(pkg).arg(pct));
        }
    }
    if (line.startsWith("checking keys in keyring"))
        return make(0.58, "Checking keyring…");
    if (line.startsWith("checking package integrity"))
        return make(0.62, "Verifying package integrity…");
    if (line.startsWith("loading package files"))
        return make(0.68, "Loading package files…");
    if (line.startsWith("checking for file conflicts"))
        return make(0.73, "Checking for file conflicts…");
    if (line.startsWith("checking available disk space"))
        return make(0.77, "Checking disk space…");
    if (line.startsWith(":: Processing package changes"))
        return make(0.80, "Applying package changes…");
    if (line.startsWith(":: Running post-transaction hooks"))
        return make(0.95, "Running post-transaction hooks…");
    if (auto m = stepCountRe.match(line); m.hasMatch()) {
        const int cur = m.captured(1).toInt();
        const int tot = m.captured(2).toInt();
        if (tot > 0 && cur >= 0 && cur <= tot) {
            const double frac = static_cast<double>(cur) / static_cast<double>(tot);
            const QString rest = m.captured(3).trimmed();
            if (currentProgress >= 0.94)
                return make(0.95 + 0.04 * frac, QString("(%1/%2) %3").arg(cur).arg(tot).arg(rest));
            return make(0.80 + 0.14 * frac, QString("(%1/%2) %3").arg(cur).arg(tot).arg(rest));
        }
    }

    return {};
}

LocalPackageInfo parseLocalPackageFile(const QString &filePath) {
    LocalPackageInfo info;
    const QFileInfo fi(filePath);
    const QString fileName = fi.fileName();
    if (fileName.isEmpty())
        return info;

    const QString kind = classifyFilename(fileName);
    if (kind.isEmpty())
        return info;

    info.filePath = fi.absoluteFilePath();
    info.fileName = fileName;

    static const QRegularExpression trailingTagRe(
        R"((?:[-_ ]+(?:linux|x86_64|x86-64|amd64|x64|arm64|aarch64|i386|i686|gnu|musl|ubuntu|debian|fedora|arch|appimage))+$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression versionRe(
        R"((?:[-_ ]+)(v?\d+(?:\.\d+)+(?:[-+.][A-Za-z0-9.]+)?)(?:[-_ ].*)?$)");
    static const QRegularExpression buildSuffixRe(R"([-_]build[-_].*$)", QRegularExpression::CaseInsensitiveOption);

    auto parseStemNameAndVersion = [&](const QString &stem, QString &displayOut, QString &slugOut, QString &verOut) {
        QString cleaned = stem;
        cleaned.remove(trailingTagRe);
        QString namePart = cleaned;
        if (auto m = versionRe.match(cleaned); m.hasMatch()) {
            const QString before = cleaned.left(m.capturedStart()).trimmed();
            if (!before.isEmpty()) {
                namePart = before;
                QString ver = m.captured(1);
                ver.remove(trailingTagRe);
                ver.remove(buildSuffixRe);
                verOut = ver;
            }
        }
        namePart.remove(trailingTagRe);
        while (namePart.endsWith('-') || namePart.endsWith('_') || namePart.endsWith(' '))
            namePart.chop(1);
        if (namePart.isEmpty())
            namePart = stem;
        displayOut = namePart;
        if (!displayOut.contains(' ') && displayOut.contains('_'))
            displayOut.replace('_', ' ');
        slugOut = sanitizeSlug(namePart);
    };

    if (kind == "appimage") {
        const QString stem = fileName.left(fileName.size() - 9);
        if (stem.isEmpty())
            return info;
        parseStemNameAndVersion(stem, info.displayName, info.name, info.version);
        info.valid = true;
        info.kind = "appimage";
        info.id = "local:" + info.name;
        return info;
    }

    if (kind == "pkg") {
        static const QRegularExpression archPkgRe(
            R"(^(.+)-([^-]+-[^-]+)-([^-]+)\.pkg\.tar(?:\.(?:zst|xz|gz|bz2|lz4|lzo|lz|Z))?$)",
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = archPkgRe.match(fileName); m.hasMatch()) {
            const QString pkgName = m.captured(1);
            info.valid = true;
            info.kind = "pkg";
            info.name = pkgName;
            info.displayName = pkgName;
            info.version = m.captured(2);
            info.id = "repo:" + pkgName;
            return info;
        }
        static const QRegularExpression genericPkgRe(
            R"(^(.+)\.pkg\.tar(?:\.(?:zst|xz|gz|bz2|lz4|lzo|lz|Z))?$)",
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = genericPkgRe.match(fileName); m.hasMatch()) {
            const QString stem = m.captured(1);
            const QString slug = sanitizeSlug(stem);
            info.valid = true;
            info.kind = "pkg";
            info.name = slug;
            info.displayName = stem;
            info.id = "repo:" + slug;
            return info;
        }
        return info;
    }

    if (kind == "deb") {
        const QString stem = fileName.left(fileName.size() - 4);
        if (stem.isEmpty())
            return info;
        // Standard Debian naming: <pkg>_<version>_<arch>.deb
        const QStringList underParts = stem.split('_');
        if (underParts.size() >= 2 && !underParts[0].isEmpty()) {
            info.displayName = underParts[0];
            info.name = sanitizeSlug(underParts[0]);
            info.version = underParts[1];
        } else {
            parseStemNameAndVersion(stem, info.displayName, info.name, info.version);
        }
        info.valid = true;
        info.kind = "deb";
        info.id = "deb:" + info.name;
        return info;
    }

    if (kind == "rpm") {
        const QString stem = fileName.left(fileName.size() - 4);
        if (stem.isEmpty())
            return info;
        // Standard RPM naming: <name>-<ver>-<rel>.<arch>.rpm
        static const QRegularExpression rpmRe(R"(^(.+)-([0-9][^-]*)-([^-]+)\.([^.]+)$)");
        if (auto m = rpmRe.match(stem); m.hasMatch()) {
            info.displayName = m.captured(1);
            info.name = sanitizeSlug(m.captured(1));
            info.version = m.captured(2);
        } else {
            parseStemNameAndVersion(stem, info.displayName, info.name, info.version);
        }
        info.valid = true;
        info.kind = "rpm";
        info.id = "rpm:" + info.name;
        return info;
    }

    if (kind == "archive") {
        QString stem = fileName;
        const QString lower = fileName.toLower();
        for (const char *ext : {".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst", ".tgz", ".txz", ".tbz2", ".zip"}) {
            const QString s = QLatin1String(ext);
            if (lower.endsWith(s)) {
                stem = fileName.left(fileName.size() - s.size());
                break;
            }
        }
        if (stem.isEmpty())
            return info;
        parseStemNameAndVersion(stem, info.displayName, info.name, info.version);
        info.valid = true;
        info.kind = "archive";
        info.id = "archive:" + info.name;
        return info;
    }

    if (kind == "flatpakref") {
        const QString stem = fileName.left(fileName.size() - 11);
        const QString slug = sanitizeSlug(stem);
        info.valid = true;
        info.kind = "flatpakref";
        info.name = stem.isEmpty() ? slug : stem;
        info.displayName = stem.isEmpty() ? fileName : stem;
        info.id = "flatpak:" + info.name;
        return info;
    }

    if (kind == "script") {
        const QString stem = fi.completeBaseName();
        parseStemNameAndVersion(stem, info.displayName, info.name, info.version);
        info.valid = true;
        info.kind = "script";
        info.id = "script:" + info.name;
        return info;
    }

    return info;
}

void evaluateAndRankSearchResult(SearchResult &item,
                                 const QString &query,
                                 bool hasCoprOrHelper,
                                 bool hasBsdtar,
                                 bool hasRpmbuild) {
    Q_UNUSED(hasRpmbuild);
    const QString k = item.kind.isEmpty() ? item.source : item.kind;
    const QString arch = hostArch();
    const QString checkName = !item.assetName.isEmpty() ? item.assetName
                              : (!item.localPath.isEmpty() ? QFileInfo(item.localPath).fileName() : item.name);

    // 1. Validate installability (preserve pre-existing unavailableReason e.g. from GitHub release check).
    if (item.installable) {
        if (item.source == "copr" && !hasCoprOrHelper) {
            item.installable = false;
            item.unavailableReason = QStringLiteral("dnf copr plugin is not installed");
        } else if (item.source == "aur" && !hasCoprOrHelper) {
            item.installable = false;
            item.unavailableReason = QStringLiteral("AUR packages require Arch Linux");
        } else if ((k == "deb" || k == "archive") && !hasBsdtar) {
            item.installable = false;
            item.unavailableReason = QStringLiteral("bsdtar is required to extract this package");
        } else if (!checkName.isEmpty() && (k == "appimage" || k == "deb" || k == "rpm" || k == "archive" || k == "pkg")) {
            const QString low = checkName.toLower();
            for (const QString &bad : wrongArchTokens(arch)) {
                if (low.contains(bad)) {
                    item.installable = false;
                    item.unavailableReason = QString("Incompatible CPU architecture (%1 required)").arg(arch);
                    break;
                }
            }
            if (item.installable && item.source == "local" && !item.localPath.isEmpty() && !QFileInfo::exists(item.localPath)) {
                item.installable = false;
                item.unavailableReason = QStringLiteral("File no longer exists on disk");
            }
        }
    }

    // 2. Compute best-first ranking score.
    // Non-installable items ALWAYS get strongly negative scores so they sort to the bottom and appear greyed out.
    if (!item.installable) {
        item.installScore = -10000;
        return;
    }

    int score = 0;

    // Source & format tier (Fedora Official Repos > RPM Fusion > COPR > Local RPM > Flathub > Local AppImage > GitHub > Web)
    if (item.source == "repo") {
        if (item.repository == "fedora" || item.repository == "updates")
            score += 950;
        else if (item.repository.contains("rpmfusion", Qt::CaseInsensitive))
            score += 910;
        else
            score += 890;
    } else if (item.source == "copr") {
        score += 810;
    } else if (item.source == "local") {
        score += 750;
        if (k == "rpm") score += 95;
        else if (k == "appimage") score += 60;
        else if (k == "archive") score += 45;
        else if (k == "deb") score += 40;
        else if (k == "flatpakref") score += 35;
        else if (k == "pkg") score += 20;
        else if (k == "script") score -= 80;
    } else if (item.source == "flatpak") {
        score += 740;
    } else if (item.source == "github") {
        score += !item.downloadUrl.isEmpty() ? 670 : 560;
        if (k == "rpm") score += 70;
        else if (k == "appimage") score += 45;
        else if (k == "archive") score += 30;
        else if (k == "deb") score += 25;
        score += std::min(35, item.votesOrStars / 500);
    } else if (item.source == "web") {
        if (k == "webpage") {
            score += 200; // Web pages require scanning or manual browsing — rank below direct installers.
        } else {
            score += 640; // Direct Linux download link (or scanned from page)
            if (k == "rpm") score += 60;
            else if (k == "appimage") score += 35;
        }
    }

    // Query relevance boost so exact package/app matches rise to the very top of the list.
    const QString needle = query.trimmed().toLower();
    if (!needle.isEmpty()) {
        const QString lname = item.name.toLower();
        const QString ldisp = item.displayName.toLower();
        const QString lrepo = item.repository.toLower();
        if (lname == needle || ldisp == needle || lrepo == needle)
            score += 300;
        else if (lname == (needle + "-bin") || lname == (needle + "-appimage"))
            score += 260;
        else if (lname.startsWith(needle) || ldisp.startsWith(needle))
            score += 120;
        else if (lname.contains(needle) || ldisp.contains(needle))
            score += 60;
    }

    item.installScore = score;
}

} // namespace Parsers
