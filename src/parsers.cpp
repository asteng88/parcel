#include "parsers.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSysInfo>
#include <algorithm>

QVariantMap SearchResult::toVariantMap() const {
    return {
        {"id", id},
        {"name", name},
        {"displayName", displayName.isEmpty() ? name : displayName},
        {"source", source},
        {"repository", repository},
        {"version", version},
        {"description", description},
        {"url", url},
        {"maintainer", maintainer},
        {"votesOrStars", votesOrStars},
        {"installedOnSystem", installedOnSystem},
        {"installedByParcel", installedByParcel},
        {"outOfDate", outOfDate},
    };
}

namespace Parsers {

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
        item.repository = match.captured(1);
        item.name = match.captured(2);
        item.displayName = item.name;
        item.id = "repo:" + item.name;
        item.version = match.captured(3);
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
        item.repository = "aur";
        item.name = obj.value("Name").toString();
        item.displayName = item.name;
        item.id = "aur:" + item.name;
        item.version = obj.value("Version").toString();
        item.description = obj.value("Description").toString();
        item.url = obj.value("URL").toString();
        if (item.url.isEmpty())
            item.url = "https://aur.archlinux.org/packages/" + item.name;
        item.maintainer = obj.value("Maintainer").toString();
        item.votesOrStars = obj.value("NumVotes").toInt();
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
        item.repository = fullName;
        item.name = obj.value("name").toString();
        item.displayName = item.name;
        item.id = "github:" + fullName.toLower();
        item.description = obj.value("description").toString();
        item.url = obj.value("html_url").toString();
        item.votesOrStars = obj.value("stargazers_count").toInt();
        item.maintainer = obj.value("owner").toObject().value("login").toString();
        results.append(item);
    }
    return results;
}

GithubReleaseInfo parseGithubReleaseJson(const QByteArray &json, const QString &arch) {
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

    const QString hostArch = arch.isEmpty() ? QSysInfo::currentCpuArchitecture().toLower() : arch.toLower();
    const bool isArm64 = hostArch.contains("arm64") || hostArch.contains("aarch64");

    int bestScore = -1000;
    const QJsonArray assets = root.value("assets").toArray();
    for (const auto &val : assets) {
        const QJsonObject asset = val.toObject();
        const QString name = asset.value("name").toString();
        const QString lower = name.toLower();
        const QString url = asset.value("browser_download_url").toString();
        if (name.isEmpty() || url.isEmpty())
            continue;

        // Only installable Linux AppImage binaries are auto-installed cleanly
        // into user space; skip checksums, signatures, and delta files.
        if (!lower.endsWith(".appimage"))
            continue;
        if (lower.endsWith(".zsync") || lower.endsWith(".sha256") || lower.endsWith(".asc") || lower.endsWith(".sig"))
            continue;

        int score = 10;
        const bool mentionsX64 = lower.contains("x86_64") || lower.contains("amd64") || lower.contains("x64");
        const bool mentionsArm64 = lower.contains("arm64") || lower.contains("aarch64");
        const bool mentions32 = lower.contains("i386") || lower.contains("i686") || lower.contains("armv7") || lower.contains("armhf");

        if (mentions32)
            score -= 50;
        if (isArm64) {
            if (mentionsArm64) score += 30;
            else if (mentionsX64) score -= 100;
        } else {
            if (mentionsX64) score += 30;
            else if (mentionsArm64) score -= 100;
        }
        if (lower.contains("linux"))
            score += 5;

        if (score > bestScore) {
            bestScore = score;
            info.assetName = name;
            info.downloadUrl = url;
            info.assetSize = asset.value("size").toVariant().toLongLong();
        }
    }

    if (bestScore < 0 || info.downloadUrl.isEmpty()) {
        info.error = "No compatible Linux AppImage asset found in the latest release";
        return info;
    }

    info.valid = true;
    return info;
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
    const QString trimmed = input.trimmed();
    static const QRegularExpression urlRe(R"(^https?://(?:www\.)?github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?(?:/.*)?$)");
    auto match = urlRe.match(trimmed);
    if (match.hasMatch())
        return match.captured(1) + "/" + match.captured(2);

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

QString desktopFileContents(const QString &slug, const QString &displayName,
                            const QString &description, const QString &execPath) {
    auto clean = [](QString s) {
        return s.replace('\n', ' ').replace('\r', ' ').trimmed();
    };
    const QString name = clean(displayName.isEmpty() ? slug : displayName);
    const QString comment = clean(description.isEmpty() ? ("Installed by Parcel") : description);
    return QString(
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=%1\n"
               "Comment=%2\n"
               "Exec=\"%3\" %%U\n"
               "TryExec=%3\n"
               "Icon=parcel\n"
               "Terminal=false\n"
               "Categories=Utility;\n"
               "StartupWMClass=%4\n"
               "X-Parcel-Managed=true\n")
        .arg(name, comment, execPath, slug);
}

} // namespace Parsers
