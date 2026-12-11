#include "menu_manager.h"

#include "parsers.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <utility>

namespace MenuManager {

namespace {

QString defaultUserAppsDir() {
    return QDir::homePath() + "/.local/share/applications";
}

QStringList defaultSearchDirs() {
    const QString home = QDir::homePath();
    return {
        home + "/.local/share/applications",
        QStringLiteral("/usr/share/applications"),
        home + "/.local/share/flatpak/exports/share/applications",
        QStringLiteral("/var/lib/flatpak/exports/share/applications"),
        QStringLiteral("/var/lib/snapd/desktop/applications"),
    };
}

QString normalizeMenuBaseSlug(QString raw) {
    QString s = raw.trimmed().toLower();
    if (s.endsWith(".desktop"))
        s.chop(8);
    if (s.startsWith("parcel-"))
        s = s.mid(7);
    // Strip reverse-DNS prefix like "ai.storyteller.artcraft-launcher" -> "artcraft-launcher".
    if (s.count('.') >= 2)
        s = s.section('.', -1);
    s = Parsers::sanitizeSlug(s);
    for (const QString &suf : {QStringLiteral("-bin"), QStringLiteral("-git"), QStringLiteral("-appimage")}) {
        if (s.endsWith(suf) && s.size() > suf.size()) {
            s.chop(suf.size());
            break;
        }
    }
    return s;
}

QString extractExecBinary(const QString &execLine) {
    QStringList tokens;
    QString cur;
    bool inSingle = false;
    bool inDouble = false;
    bool escape = false;
    for (const QChar c : execLine) {
        if (escape) {
            cur.append(c);
            escape = false;
        } else if (c == '\\' && !inSingle) {
            escape = true;
        } else if (c == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (c == '"' && !inSingle) {
            inDouble = !inDouble;
        } else if (c.isSpace() && !inSingle && !inDouble) {
            if (!cur.isEmpty()) {
                tokens.append(cur);
                cur.clear();
            }
        } else {
            cur.append(c);
        }
    }
    if (!cur.isEmpty())
        tokens.append(cur);

    int idx = 0;
    if (idx < tokens.size() && (tokens[idx] == "env" || tokens[idx] == "/usr/bin/env")) {
        ++idx;
        while (idx < tokens.size() && (tokens[idx].startsWith('-') || tokens[idx].contains('=')))
            ++idx;
    }
    return idx < tokens.size() ? tokens[idx] : QString();
}

} // namespace

QVariantMap DuplicateMenuEntry::toVariantMap() const {
    return {
        {"path", path},
        {"fileName", fileName},
        {"name", name},
        {"exec", exec},
        {"reason", reason},
        {"broken", broken},
    };
}

QStringList mainCategories() {
    return {
        QStringLiteral("Office"),
        QStringLiteral("Development"),
        QStringLiteral("Utility"),
        QStringLiteral("Network"),
        QStringLiteral("AudioVideo"),
        QStringLiteral("Graphics"),
        QStringLiteral("Game"),
        QStringLiteral("Education"),
        QStringLiteral("Science"),
        QStringLiteral("System"),
        QStringLiteral("Settings"),
    };
}

QStringList categoryChoices() {
    QStringList list;
    list.append(QStringLiteral("Auto (Recommended)"));
    list.append(mainCategories());
    return list;
}

QString inferMenuCategory(const QString &name,
                          const QString &summary,
                          const QString &existingCategories,
                          const QString &requested) {
    const QStringList mainCats = mainCategories();
    if (!requested.isEmpty() && mainCats.contains(requested))
        return requested;

    // 1. Preserve an existing valid FreeDesktop Main Category.
    if (!existingCategories.isEmpty()) {
        const QStringList parts = existingCategories.split(';', Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            const QString trimmed = part.trimmed();
            if (mainCats.contains(trimmed))
                return trimmed;
        }
    }

    // 2. Infer from app name, summary, and existing subcategories.
    const QString haystack = (name + " " + summary + " " + existingCategories).toLower();
    static const QVector<QPair<QString, QStringList>> kRules = {
        {QStringLiteral("Office"),
         {"upnote", "note", "notes", "notebook", "obsidian", "notion", "joplin", "logseq",
          "evernote", "markdown", "writer", "document", "office", "spreadsheet", "calendar",
          "pdf", "todo", "task", "journal", "wordprocessor"}},
        {QStringLiteral("Development"),
         {"antigravity", "ide", "vscode", "code", "cursor", "zed", "jetbrains", "pycharm",
          "intellij", "compiler", "debugger", "git", "github", "postman", "insomnia",
          "docker", "developer", "programming", "agentic"}},
        {QStringLiteral("Network"),
         {"browser", "firefox", "chrome", "chromium", "brave", "vivaldi", "discord", "slack",
          "telegram", "signal", "whatsapp", "teams", "zoom", "mail", "mailcraft",
          "thunderbird", "vpn", "torrent", "chat", "messenger"}},
        {QStringLiteral("AudioVideo"),
         {"spotify", "vlc", "mpv", "music", "audio", "video", "media", "player", "obs",
          "kdenlive", "audacity", "podcast", "stream", "youtube"}},
        {QStringLiteral("Graphics"),
         {"blender", "gimp", "inkscape", "krita", "darktable", "figma", "photo", "image",
          "drawing", "vector", "paint", "3d", "cad", "design"}},
        {QStringLiteral("Game"),
         {"steam", "lutris", "heroic", "minecraft", "game", "gaming", "emulator",
          "retroarch", "chess"}},
        {QStringLiteral("Education"),
         {"anki", "flashcard", "study", "learn", "education", "language", "quiz"}},
        {QStringLiteral("Science"),
         {"math", "matlab", "octave", "rstudio", "science", "chemistry", "physics", "astronomy"}},
        {QStringLiteral("System"),
         {"monitor", "backup", "disk", "partition", "terminal", "package", "system",
          "virtualbox", "vmware"}},
    };

    for (const auto &rule : kRules) {
        for (const QString &kw : rule.second) {
            if (haystack.contains(kw))
                return rule.first;
        }
    }

    return QStringLiteral("Utility");
}

QString normalizeCategoriesLine(const QString &existingCategories, const QString &mainCategory) {
    const QStringList mainCats = mainCategories();
    const QStringList existing = existingCategories.split(';', Qt::SkipEmptyParts);
    QStringList ordered;
    ordered.append(mainCategory);
    for (const QString &raw : existing) {
        const QString c = raw.trimmed();
        if (c.isEmpty() || mainCats.contains(c) || ordered.contains(c))
            continue;
        ordered.append(c);
    }
    return ordered.join(';') + ';';
}

QHash<QString, QString> parseDesktopFile(const QString &path) {
    QHash<QString, QString> data;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return data;

    bool inEntry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[')) {
            inEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (inEntry) {
            const int eq = line.indexOf('=');
            if (eq > 0)
                data.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
        }
    }
    return data;
}

QString findExistingDesktopFile(const QString &slug,
                                const QString &packageId,
                                const QString &kind,
                                const QStringList &extraDirs) {
    const QStringList dirs = extraDirs.isEmpty() ? defaultSearchDirs() : extraDirs;
    QStringList exactCandidates;
    if (!packageId.isEmpty())
        exactCandidates << (packageId + ".desktop");
    if (!slug.isEmpty()) {
        exactCandidates << ("parcel-" + slug + ".desktop");
        exactCandidates << (slug + ".desktop");
    }

    QStringList orderedDirs = dirs;
    if (kind == "flatpak") {
        const QString userFp = QDir::homePath() + "/.local/share/flatpak/exports/share/applications";
        const QString sysFp = QStringLiteral("/var/lib/flatpak/exports/share/applications");
        for (const QString &fp : {sysFp, userFp}) {
            if (orderedDirs.contains(fp)) {
                orderedDirs.removeAll(fp);
                orderedDirs.prepend(fp);
            }
        }
    }

    // Pass 1: exact matches.
    for (const QString &dirPath : orderedDirs) {
        QDir dir(dirPath);
        if (!dir.exists())
            continue;
        for (const QString &fname : exactCandidates) {
            const QString full = dir.filePath(fname);
            if (QFileInfo::exists(full) && QFileInfo(full).isFile())
                return full;
        }
    }

    // Pass 2: fuzzy prefix/suffix match on stem.
    QStringList tokens;
    for (const QString &t : {packageId, slug}) {
        const QString low = t.trimmed().toLower();
        if (low.size() >= 3 && !tokens.contains(low))
            tokens.append(low);
    }
    if (tokens.isEmpty())
        return {};

    for (const QString &dirPath : orderedDirs) {
        QDir dir(dirPath);
        if (!dir.exists())
            continue;
        const QFileInfoList files = dir.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name);
        for (const QFileInfo &fi : files) {
            const QString stem = fi.completeBaseName().toLower();
            for (const QString &tok : tokens) {
                if (stem == tok || stem.startsWith(tok + "_") || stem.startsWith(tok + "-") ||
                    stem.endsWith("." + tok) || stem == ("parcel-" + tok)) {
                    return fi.absoluteFilePath();
                }
            }
        }
    }

    return {};
}

MenuStatus checkMenuVisibility(const QString &desktopPath) {
    MenuStatus st;
    if (desktopPath.isEmpty())
        return st;
    const QFileInfo fi(desktopPath);
    if (!fi.exists() || !fi.isFile())
        return st;

    const auto fields = parseDesktopFile(desktopPath);
    if (fields.value("NoDisplay").compare("true", Qt::CaseInsensitive) == 0 ||
        fields.value("Hidden").compare("true", Qt::CaseInsensitive) == 0) {
        return st;
    }

    const QString parent = QFileInfo(fi.absolutePath()).canonicalFilePath();
    QSet<QString> visibleDirs;
    auto addDir = [&visibleDirs](const QString &p) {
        const QString canon = QFileInfo(p).canonicalFilePath();
        if (!canon.isEmpty())
            visibleDirs.insert(canon);
    };
    addDir(defaultUserAppsDir());
    addDir(QStringLiteral("/usr/share/applications"));
    addDir(QDir::homePath() + "/.local/share/flatpak/exports/share/applications");
    addDir(QStringLiteral("/var/lib/flatpak/exports/share/applications"));

    const QString xdgEnv = qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share");
    for (const QString &p : xdgEnv.split(':', Qt::SkipEmptyParts))
        addDir(p + "/applications");

    if (!parent.isEmpty() && !visibleDirs.contains(parent))
        return st;

    const QStringList mainCats = mainCategories();
    const QStringList cats = fields.value("Categories").split(';', Qt::SkipEmptyParts);
    for (const QString &c : cats) {
        const QString trimmed = c.trimmed();
        if (mainCats.contains(trimmed)) {
            st.visible = true;
            st.mainCategory = trimmed;
            return st;
        }
    }

    // Even if Categories is missing, Omarchy/Walker shows .desktop entries in user/sys apps dirs;
    // mark visible with Utility fallback only if it has a valid Main Category so users can fix missing ones.
    return st;
}

bool isUserDesktopEntry(const QString &desktopPath, const QString &userAppsDir) {
    if (desktopPath.isEmpty())
        return false;
    const QFileInfo fi(desktopPath);
    if (!fi.exists() || !fi.isFile())
        return false;
    const QString targetDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    const QString canonTarget = QFileInfo(targetDir).canonicalFilePath();
    const QString canonParent = QFileInfo(fi.absolutePath()).canonicalFilePath();
    if (!canonTarget.isEmpty() && !canonParent.isEmpty())
        return canonTarget == canonParent;
    return QDir::cleanPath(fi.absolutePath()) == QDir::cleanPath(targetDir);
}

MenuEntryResult ensureMenuEntry(const QString &appName,
                                const QString &slug,
                                const QString &requestedCategory,
                                const QString &kind,
                                const QString &packageId,
                                const QString &summary,
                                const QString &execCmd,
                                const QString &iconName,
                                const QString &sourceDesktop,
                                const QString &userAppsDir,
                                bool refreshCache) {
    MenuEntryResult res;
    const QString appsDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    if (!QDir().mkpath(appsDir)) {
        res.error = QString("Could not create %1").arg(appsDir);
        return res;
    }

    QString upstream = sourceDesktop;
    if (upstream.isEmpty() || !QFileInfo::exists(upstream))
        upstream = findExistingDesktopFile(slug, packageId, kind);

    const QHash<QString, QString> fields =
        (!upstream.isEmpty() && QFileInfo::exists(upstream)) ? parseDesktopFile(upstream) : QHash<QString, QString>{};

    const QString existingCats = fields.value("Categories");
    const QString resolvedCat = inferMenuCategory(
        fields.value("Name").isEmpty() ? appName : fields.value("Name"),
        fields.value("Comment").isEmpty() ? summary : fields.value("Comment"),
        existingCats,
        requestedCategory);
    const QString normalizedCats = normalizeCategoriesLine(existingCats, resolvedCat);

    QString finalExec = !execCmd.isEmpty() ? execCmd : fields.value("Exec");
    if (finalExec.isEmpty()) {
        if (kind == "flatpak" && !packageId.isEmpty())
            finalExec = QString("flatpak run %1").arg(packageId);
        else
            finalExec = QString("%1 %U").arg(slug.isEmpty() ? Parsers::sanitizeSlug(appName) : slug);
    }

    auto cleanLine = [](QString s) {
        return s.replace('\n', ' ').replace('\r', ' ').trimmed();
    };
    const QString finalName = cleanLine(fields.value("Name").isEmpty() ? appName : fields.value("Name"));
    const QString finalComment = cleanLine(
        !fields.value("Comment").isEmpty()
            ? fields.value("Comment")
            : (!summary.isEmpty() ? summary : (finalName + " application")));
    const QString finalIcon = !iconName.isEmpty()
                                  ? iconName
                                  : (!fields.value("Icon").isEmpty() ? fields.value("Icon") : QStringLiteral("parcel"));
    const QString wmClass = !fields.value("StartupWMClass").isEmpty()
                                ? fields.value("StartupWMClass")
                                : (slug.isEmpty() ? Parsers::sanitizeSlug(appName) : slug);
    const QString mimeType = fields.value("MimeType");
    const QString terminal = fields.value("Terminal", "false");

    QString dest;
    if (!upstream.isEmpty() && isUserDesktopEntry(upstream, appsDir)) {
        dest = upstream;
    } else if (!upstream.isEmpty()) {
        dest = QDir(appsDir).filePath(QFileInfo(upstream).fileName());
    } else {
        const QString safeSlug = Parsers::sanitizeSlug(slug.isEmpty() ? appName : slug);
        dest = QDir(appsDir).filePath("parcel-" + safeSlug + ".desktop");
    }

    QStringList lines;
    lines << "[Desktop Entry]"
          << "Name=" + finalName
          << "Comment=" + finalComment
          << "Exec=" + finalExec
          << "Icon=" + finalIcon
          << "Type=Application"
          << "Terminal=" + terminal
          << "StartupNotify=true"
          << "StartupWMClass=" + wmClass
          << "Categories=" + normalizedCats;
    if (!mimeType.isEmpty())
        lines << "MimeType=" + mimeType;
    if (!fields.value("Keywords").isEmpty())
        lines << "Keywords=" + fields.value("Keywords");
    lines << "X-Parcel-Managed=true";

    QSaveFile file(dest);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        res.error = QString("Could not write %1: %2").arg(dest, file.errorString());
        return res;
    }
    const QByteArray payload = (lines.join('\n') + '\n').toUtf8();
    if (file.write(payload) != payload.size() || !file.commit()) {
        res.error = QString("Could not commit %1: %2").arg(dest, file.errorString());
        return res;
    }
    QFile::setPermissions(dest,
                          QFile::ReadOwner | QFile::WriteOwner |
                          QFile::ReadGroup | QFile::ReadOther);

    // Automatically remove any duplicate user .desktop entries for this same app so the launcher stays clean.
    res.removedDuplicates = deduplicateUserEntries(dest, finalName, slug, wmClass, appsDir, false);

    if (refreshCache)
        refreshDesktopCaches();

    res.ok = true;
    res.desktopPath = dest;
    res.category = resolvedCat;
    return res;
}

bool removeMenuEntry(const QString &desktopPath,
                     const QString &userAppsDir,
                     bool refreshCache) {
    if (!isUserDesktopEntry(desktopPath, userAppsDir))
        return false;
    if (!QFile::remove(desktopPath))
        return false;
    if (refreshCache)
        refreshDesktopCaches();
    return true;
}

bool isDesktopExecValid(const QString &execLine) {
    const QString bin = extractExecBinary(execLine.trimmed());
    if (bin.isEmpty())
        return false;
    if (bin.startsWith('/'))
        return QFileInfo::exists(bin);
    return !QStandardPaths::findExecutable(bin).isEmpty();
}

QStringList findDuplicateUserEntries(const QString &keepDesktopPath,
                                     const QString &appName,
                                     const QString &slug,
                                     const QString &wmClass,
                                     const QString &userAppsDir) {
    QStringList duplicates;
    const QString appsDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    QDir dir(appsDir);
    if (!dir.exists())
        return duplicates;

    const QString keepNorm = keepDesktopPath.isEmpty() ? QString() : QDir::cleanPath(keepDesktopPath);
    const QString keepCanon = keepDesktopPath.isEmpty() ? QString() : QFileInfo(keepDesktopPath).canonicalFilePath();
    const QString keepFileName = keepDesktopPath.isEmpty() ? QString() : QFileInfo(keepDesktopPath).fileName();

    const QString targetBase = normalizeMenuBaseSlug(!slug.isEmpty() ? slug : appName);
    const QString targetNameLow = appName.trimmed().toLower();
    const QString targetWmLow = wmClass.trimmed().toLower();

    for (const QFileInfo &fi : dir.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
        const QString full = fi.absoluteFilePath();
        if (!keepNorm.isEmpty() && (QDir::cleanPath(full) == keepNorm ||
                                    (!keepCanon.isEmpty() && fi.canonicalFilePath() == keepCanon))) {
            continue;
        }
        // If keepDesktopPath is a system file with the exact same filename, this user file is an intentional XDG override.
        if (!keepDesktopPath.isEmpty() && !isUserDesktopEntry(keepDesktopPath, appsDir) && fi.fileName() == keepFileName)
            continue;

        const auto fields = parseDesktopFile(full);
        if (fields.value("NoDisplay").compare("true", Qt::CaseInsensitive) == 0 ||
            fields.value("Hidden").compare("true", Qt::CaseInsensitive) == 0) {
            continue;
        }

        const QString stemBase = normalizeMenuBaseSlug(fi.completeBaseName());
        const QString entryNameLow = fields.value("Name").trimmed().toLower();
        const QString entryWmLow = fields.value("StartupWMClass").trimmed().toLower();

        const bool slugMatch = !targetBase.isEmpty() && targetBase.size() >= 3 && stemBase == targetBase;
        const bool nameMatch = !targetNameLow.isEmpty() && targetNameLow.size() >= 3 && entryNameLow == targetNameLow;
        const bool wmMatch = !targetWmLow.isEmpty() && targetWmLow.size() >= 3 && entryWmLow == targetWmLow;

        if (slugMatch || nameMatch || wmMatch)
            duplicates.append(full);
    }

    return duplicates;
}

QStringList deduplicateUserEntries(const QString &keepDesktopPath,
                                   const QString &appName,
                                   const QString &slug,
                                   const QString &wmClass,
                                   const QString &userAppsDir,
                                   bool refreshCache) {
    QStringList removed;
    const QStringList dupes = findDuplicateUserEntries(keepDesktopPath, appName, slug, wmClass, userAppsDir);
    for (const QString &path : dupes) {
        if (removeMenuEntry(path, userAppsDir, false))
            removed.append(path);
    }
    if (!removed.isEmpty() && refreshCache)
        refreshDesktopCaches();
    return removed;
}

QVector<DuplicateMenuEntry> scanDuplicateAndBrokenEntries(const QString &userAppsDir,
                                                          const QStringList &systemAppsDirs) {
    QVector<DuplicateMenuEntry> results;
    const QString appsDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    QDir uDir(appsDir);
    if (!uDir.exists())
        return results;

    const QStringList sysDirs = systemAppsDirs.isEmpty()
                                    ? QStringList{QStringLiteral("/usr/share/applications"),
                                                  QDir::homePath() + "/.local/share/flatpak/exports/share/applications",
                                                  QStringLiteral("/var/lib/flatpak/exports/share/applications")}
                                    : systemAppsDirs;

    struct ParsedEntry {
        QString path;
        QString fileName;
        QString baseSlug;
        QString name;
        QString nameLow;
        QString wmLow;
        QString exec;
        bool validExec = false;
        bool isUser = false;
        bool shadowsSystem = false;
        qint64 mtime = 0;
    };

    QVector<ParsedEntry> sysEntries;
    QSet<QString> sysFileNames;
    for (const QString &sd : sysDirs) {
        QDir dir(sd);
        if (!dir.exists())
            continue;
        for (const QFileInfo &fi : dir.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            const auto fields = parseDesktopFile(fi.absoluteFilePath());
            if (fields.value("NoDisplay").compare("true", Qt::CaseInsensitive) == 0 ||
                fields.value("Hidden").compare("true", Qt::CaseInsensitive) == 0) {
                continue;
            }
            if (fields.value("Type") != "Application" && !fields.value("Type").isEmpty())
                continue;
            ParsedEntry pe;
            pe.path = fi.absoluteFilePath();
            pe.fileName = fi.fileName();
            pe.baseSlug = normalizeMenuBaseSlug(fi.completeBaseName());
            pe.name = fields.value("Name", fi.completeBaseName());
            pe.nameLow = pe.name.trimmed().toLower();
            pe.wmLow = fields.value("StartupWMClass").trimmed().toLower();
            pe.exec = fields.value("Exec");
            pe.validExec = isDesktopExecValid(pe.exec);
            sysEntries.append(pe);
            sysFileNames.insert(pe.fileName);
        }
    }

    QVector<ParsedEntry> userEntries;
    for (const QFileInfo &fi : uDir.entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
        const auto fields = parseDesktopFile(fi.absoluteFilePath());
        if (fields.value("NoDisplay").compare("true", Qt::CaseInsensitive) == 0 ||
            fields.value("Hidden").compare("true", Qt::CaseInsensitive) == 0) {
            continue;
        }
        if (fields.value("Type") != "Application" && !fields.value("Type").isEmpty())
            continue;
        ParsedEntry pe;
        pe.path = fi.absoluteFilePath();
        pe.fileName = fi.fileName();
        pe.baseSlug = normalizeMenuBaseSlug(fi.completeBaseName());
        pe.name = fields.value("Name", fi.completeBaseName());
        pe.nameLow = pe.name.trimmed().toLower();
        pe.wmLow = fields.value("StartupWMClass").trimmed().toLower();
        pe.exec = fields.value("Exec");
        pe.validExec = isDesktopExecValid(pe.exec);
        pe.isUser = true;
        pe.shadowsSystem = sysFileNames.contains(pe.fileName);
        pe.mtime = fi.lastModified().toMSecsSinceEpoch();
        userEntries.append(pe);
    }

    QSet<QString> flaggedPaths;

    // 1. Flag any user .desktop entry whose Exec= binary no longer exists.
    for (const auto &ue : userEntries) {
        if (!ue.validExec) {
            DuplicateMenuEntry d;
            d.path = ue.path;
            d.fileName = ue.fileName;
            d.name = ue.name;
            d.exec = ue.exec;
            d.broken = true;
            d.reason = QString("Broken launcher (target '%1' no longer exists)").arg(extractExecBinary(ue.exec));
            results.append(d);
            flaggedPaths.insert(ue.path);
        }
    }

    // 2. Flag valid user .desktop entries that duplicate a system .desktop entry under a DIFFERENT filename.
    for (const auto &ue : userEntries) {
        if (flaggedPaths.contains(ue.path) || ue.shadowsSystem)
            continue;
        for (const auto &se : sysEntries) {
            if (!se.validExec || se.fileName == ue.fileName)
                continue;
            const bool nameMatch = ue.nameLow.size() >= 3 && ue.nameLow == se.nameLow;
            const bool wmMatch = ue.wmLow.size() >= 3 && ue.wmLow == se.wmLow;
            const bool slugMatch = ue.baseSlug.size() >= 3 && ue.baseSlug == se.baseSlug;
            if (nameMatch || wmMatch || slugMatch) {
                DuplicateMenuEntry d;
                d.path = ue.path;
                d.fileName = ue.fileName;
                d.name = ue.name;
                d.exec = ue.exec;
                d.broken = false;
                d.reason = QString("Duplicate of system launcher (%1)").arg(se.fileName);
                results.append(d);
                flaggedPaths.insert(ue.path);
                break;
            }
        }
    }

    // 3. Group remaining valid user .desktop entries by normalized app identity; keep the best one and flag extras.
    QVector<ParsedEntry> surviving;
    for (const auto &ue : userEntries) {
        if (!flaggedPaths.contains(ue.path))
            surviving.append(ue);
    }

    // Rank best candidate to keep: shadowsSystem > non-parcel-prefixed exact slug > newest mtime.
    auto keepRank = [](const ParsedEntry &e) {
        int score = 0;
        if (e.shadowsSystem) score += 100;
        if (!e.fileName.startsWith("parcel-")) score += 20;
        if (!e.fileName.contains("-bin") && !e.fileName.contains("-git")) score += 10;
        return score;
    };

    QVector<bool> visited(surviving.size(), false);
    for (int i = 0; i < surviving.size(); ++i) {
        if (visited[i])
            continue;
        QVector<int> group = {i};
        visited[i] = true;
        for (int j = i + 1; j < surviving.size(); ++j) {
            if (visited[j])
                continue;
            const auto &a = surviving[i];
            const auto &b = surviving[j];
            const bool sameName = a.nameLow.size() >= 3 && a.nameLow == b.nameLow;
            const bool sameWm = a.wmLow.size() >= 3 && a.wmLow == b.wmLow;
            const bool sameSlug = a.baseSlug.size() >= 3 && a.baseSlug == b.baseSlug;
            if (sameName || sameWm || sameSlug) {
                group.append(j);
                visited[j] = true;
            }
        }
        if (group.size() <= 1)
            continue;

        int bestIdx = group.first();
        for (int idx : group) {
            if (keepRank(surviving[idx]) > keepRank(surviving[bestIdx]) ||
                (keepRank(surviving[idx]) == keepRank(surviving[bestIdx]) && surviving[idx].mtime > surviving[bestIdx].mtime)) {
                bestIdx = idx;
            }
        }
        const auto &keeper = surviving[bestIdx];
        for (int idx : group) {
            if (idx == bestIdx)
                continue;
            const auto &dup = surviving[idx];
            DuplicateMenuEntry d;
            d.path = dup.path;
            d.fileName = dup.fileName;
            d.name = dup.name;
            d.exec = dup.exec;
            d.broken = false;
            d.reason = QString("Duplicate of %1 (%2)").arg(keeper.name, keeper.fileName);
            results.append(d);
            flaggedPaths.insert(dup.path);
        }
    }

    return results;
}

bool isWaylandFlagEnabled(const QString &desktopPath) {
    if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath))
        return false;
    const QString exec = parseDesktopFile(desktopPath).value("Exec");
    return exec.contains("--ozone-platform-hint=auto") || exec.contains("--ozone-platform=wayland");
}

MenuEntryResult setWaylandFlag(const QString &desktopPath,
                               bool enabled,
                               const QString &userAppsDir,
                               bool refreshCache) {
    MenuEntryResult res;
    if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath)) {
        res.error = QStringLiteral("Launcher entry not found");
        return res;
    }

    QFile in(desktopPath);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.error = QString("Could not read %1").arg(desktopPath);
        return res;
    }
    const QString raw = QString::fromUtf8(in.readAll());
    in.close();

    const QString appsDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    if (!QDir().mkpath(appsDir)) {
        res.error = QString("Could not create %1").arg(appsDir);
        return res;
    }

    const QString dest = isUserDesktopEntry(desktopPath, appsDir)
                             ? desktopPath
                             : QDir(appsDir).filePath(QFileInfo(desktopPath).fileName());

    QStringList outLines;
    bool inDesktopSection = false;
    for (const QString &line : raw.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('['))
            inDesktopSection = (trimmed == QLatin1String("[Desktop Entry]"));

        if (inDesktopSection && line.startsWith("Exec=")) {
            QString val = line.mid(5).trimmed();
            val.remove(" --ozone-platform-hint=auto");
            val.remove("--ozone-platform-hint=auto ");
            val.remove(" --enable-features=WaylandWindowDecorations");
            val.remove("--enable-features=WaylandWindowDecorations ");
            if (enabled) {
                // Insert cleanly before %U / %u / %F / %f field codes if present.
                static const QRegularExpression fieldRe(R"(\s+%[UuFf]\b)");
                const auto m = fieldRe.match(val);
                if (m.hasMatch())
                    val.insert(m.capturedStart(), " --ozone-platform-hint=auto");
                else
                    val += " --ozone-platform-hint=auto";
            }
            outLines.append("Exec=" + val.trimmed());
        } else {
            outLines.append(line);
        }
    }

    QString payload = outLines.join('\n');
    if (!payload.endsWith('\n'))
        payload.append('\n');

    QSaveFile f(dest);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        f.write(payload.toUtf8()) < 0 || !f.commit()) {
        res.error = QString("Could not write %1").arg(dest);
        return res;
    }
    QFile::setPermissions(dest, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    if (refreshCache)
        refreshDesktopCaches();

    res.ok = true;
    res.desktopPath = dest;
    res.category = checkMenuVisibility(dest).mainCategory;
    return res;
}

MenuEntryResult setLaunchOptions(const QString &desktopPath,
                                 const QString &envVars,
                                 const QString &extraArgs,
                                 const QString &userAppsDir,
                                 bool refreshCache) {
    MenuEntryResult res;
    if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath)) {
        res.error = QStringLiteral("Launcher entry not found");
        return res;
    }

    QFile in(desktopPath);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.error = QString("Could not read %1").arg(desktopPath);
        return res;
    }
    const QString raw = QString::fromUtf8(in.readAll());
    in.close();

    const QString appsDir = userAppsDir.isEmpty() ? defaultUserAppsDir() : userAppsDir;
    if (!QDir().mkpath(appsDir)) {
        res.error = QString("Could not create %1").arg(appsDir);
        return res;
    }
    const QString dest = isUserDesktopEntry(desktopPath, appsDir)
                             ? desktopPath
                             : QDir(appsDir).filePath(QFileInfo(desktopPath).fileName());

    // Sanitize envVars to valid KEY=VAL tokens (no newlines or shell injections).
    QStringList envTokens;
    static const QRegularExpression envTokRe(R"(^[A-Za-z_][A-Za-z0-9_]*=[^\s;&|`$<>]+$)");
    for (const QString &tok : envVars.trimmed().split(QRegularExpression(R"(\s+)"), Qt::SkipEmptyParts)) {
        if (envTokRe.match(tok).hasMatch())
            envTokens.append(tok);
    }
    QString cleanArgs = extraArgs;
    cleanArgs.replace('\n', ' ').replace('\r', ' ');
    cleanArgs = cleanArgs.trimmed();

    QStringList outLines;
    bool inDesktopSection = false;
    bool wroteBaseKey = false;
    QString baseExec;
    for (const QString &line : raw.split('\n')) {
        if (line.startsWith("X-Parcel-BaseExec=")) {
            baseExec = line.mid(18).trimmed();
            break;
        }
    }

    for (const QString &line : raw.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('['))
            inDesktopSection = (trimmed == QLatin1String("[Desktop Entry]"));

        if (inDesktopSection && line.startsWith("X-Parcel-BaseExec=")) {
            outLines.append("X-Parcel-BaseExec=" + baseExec);
            wroteBaseKey = true;
            continue;
        }

        if (inDesktopSection && line.startsWith("Exec=")) {
            QString cur = line.mid(5).trimmed();
            if (baseExec.isEmpty())
                baseExec = cur;
            QString built = baseExec;
            if (!cleanArgs.isEmpty()) {
                static const QRegularExpression fieldRe(R"(\s+%[UuFf]\b)");
                const auto m = fieldRe.match(built);
                if (m.hasMatch())
                    built.insert(m.capturedStart(), " " + cleanArgs);
                else
                    built += " " + cleanArgs;
            }
            if (!envTokens.isEmpty()) {
                built = QString("env %1 %2").arg(envTokens.join(' '), built);
            }
            outLines.append("Exec=" + built.trimmed());
            continue;
        }
        outLines.append(line);
    }

    if (!wroteBaseKey && !baseExec.isEmpty())
        outLines.append("X-Parcel-BaseExec=" + baseExec);

    QString payload = outLines.join('\n');
    if (!payload.endsWith('\n'))
        payload.append('\n');

    QSaveFile f(dest);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        f.write(payload.toUtf8()) < 0 || !f.commit()) {
        res.error = QString("Could not write %1").arg(dest);
        return res;
    }
    QFile::setPermissions(dest, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    if (refreshCache)
        refreshDesktopCaches();

    res.ok = true;
    res.desktopPath = dest;
    res.category = checkMenuVisibility(dest).mainCategory;
    return res;
}

void refreshDesktopCaches() {
    const QString userApps = defaultUserAppsDir();
    const QString userIcons = QDir::homePath() + "/.local/share/icons/hicolor";

    const QString updateDb = QStandardPaths::findExecutable("update-desktop-database");
    if (!updateDb.isEmpty() && QDir(userApps).exists())
        QProcess::startDetached(updateDb, {userApps});

    const QString iconCache = QStandardPaths::findExecutable("gtk-update-icon-cache");
    if (!iconCache.isEmpty() && QDir(userIcons).exists())
        QProcess::startDetached(iconCache, {"-f", "-t", userIcons});
}

bool sendDesktopToast(const QString &title, const QString &body, const QString &urgency) {
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen")
        return false;
    const QString notifySend = QStandardPaths::findExecutable("notify-send");
    if (notifySend.isEmpty())
        return false;
    return QProcess::startDetached(
        notifySend,
        {"--app-name=Parcel", "--icon=parcel", "--urgency=" + urgency, title, body});
}

} // namespace MenuManager
