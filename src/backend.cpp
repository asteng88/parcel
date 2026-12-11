#include "backend.h"
#include "fedora_tools.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <memory>
#include <signal.h>
#include <unistd.h>
#include <utility>

namespace {

constexpr auto kUserAgent = "Parcel/0.3.0 (Fedora; Linux)";
constexpr auto kBrowserUserAgent = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36";

QNetworkRequest makeRequest(const QUrl &url, bool github = false, bool browserUa = false) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QString::fromLatin1(browserUa ? kBrowserUserAgent : kUserAgent));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(20000);
    if (github) {
        req.setRawHeader("Accept", "application/vnd.github+json");
        req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    }
    return req;
}

bool matchesQueryTokens(const QString &haystack, const QString &query) {
    const QString q = query.trimmed().toLower();
    if (q.isEmpty())
        return true;
    const QString hay = haystack.toLower();
    static const QRegularExpression sepRe(R"([\s_\-]+)");
    const QStringList tokens = q.split(sepRe, Qt::SkipEmptyParts);
    for (const QString &tok : tokens) {
        if (!hay.contains(tok))
            return false;
    }
    return true;
}

QStringList splitDesktopExec(const QString &rawExec) {
    QStringList args;
    QString cur;
    bool inSingle = false;
    bool inDouble = false;
    bool escape = false;
    for (const QChar c : rawExec) {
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
                args.append(cur);
                cur.clear();
            }
        } else {
            cur.append(c);
        }
    }
    if (!cur.isEmpty())
        args.append(cur);

    QStringList cleaned;
    for (const QString &a : args) {
        if (a.startsWith('%'))
            continue;
        cleaned.append(a);
    }
    return cleaned;
}

QString preferredKindForApp(const ParcelApp &app) {
    if (app.kind == "archive" || app.installMode.startsWith("archive_"))
        return QStringLiteral("archive");
    if (app.kind == "deb" || app.installMode.startsWith("deb_"))
        return QStringLiteral("deb");
    if (app.kind == "pkg")
        return QStringLiteral("pkg");
    if (app.kind == "appimage")
        return QStringLiteral("appimage");
    return {};
}

QString cleanShortVersion(QString v) {
    v = v.trimmed();
    if ((v.startsWith('v') || v.startsWith('V')) && v.size() > 1 && v[1].isDigit())
        v = v.mid(1);
    const int colon = v.indexOf(':');
    if (colon >= 0)
        v = v.mid(colon + 1);
    return v;
}

} // namespace

Backend::Backend(const QString &dataDir, bool autoReconcile, QObject *parent, const QString &downloadsDir)
    : QObject(parent), m_manifest(dataDir) {
    m_asyncQueries = autoReconcile && qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen";
    m_cachedFlatpakAvailable = !QStandardPaths::findExecutable("flatpak").isEmpty();
    m_cachedFwupdAvailable = FedoraTools::isFwupdAvailable();
    m_cachedFedoraVersion = FedoraTools::fedoraReleaseVersion();

    if (!downloadsDir.isEmpty()) {
        m_downloadsDir = downloadsDir;
        m_customDownloadsDir = true;
    } else if (!qEnvironmentVariableIsEmpty("PARCEL_DOWNLOADS_DIR")) {
        m_downloadsDir = qEnvironmentVariable("PARCEL_DOWNLOADS_DIR");
        m_customDownloadsDir = true;
    } else {
        m_downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (m_downloadsDir.isEmpty())
            m_downloadsDir = QDir::homePath() + "/Downloads";
    }

    QString loadError;
    if (!m_manifest.load(&loadError))
        setError(loadError);
    loadSettings();
    m_aurProfile = AurPublisher::loadProfile(m_manifest.dataDir());

    m_downloadsDebounce.setSingleShot(true);
    m_downloadsDebounce.setInterval(250);
    connect(&m_downloadsDebounce, &QTimer::timeout, this, &Backend::refreshDownloads);
    connect(&m_downloadsWatcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        m_downloadsDebounce.start();
    });
    if (QDir(m_downloadsDir).exists())
        m_downloadsWatcher.addPath(m_downloadsDir);

    if (autoReconcile) {
        if (m_asyncQueries) {
            // Defer system reconciliation so the GUI window renders immediately without blocking startup.
            refreshDownloads();
            QTimer::singleShot(50, this, &Backend::reconcileSystemState);
        } else {
            reconcileSystemState();
        }
    } else {
        refreshDownloads();
    }

    // Background silent update check on startup in GUI mode (delayed so initial UI & reconcile stay snappy).
    if (m_asyncQueries && m_autoCheckUpdates && !m_manifest.apps().isEmpty()) {
        QTimer::singleShot(2500, this, [this]() {
            if (!m_checkingUpdates && !m_busy)
                checkUpdates(true);
        });
    }
}

Backend::~Backend() {
    cancelOperation();
    m_askpass.stop();
}

bool Backend::flatpakAvailable() const {
    return m_cachedFlatpakAvailable;
}

bool Backend::fwupdAvailable() const {
    return m_cachedFwupdAvailable;
}

int Backend::firmwareUpdateCount() const {
    int count = 0;
    for (const auto &v : m_firmwareDevices) {
        if (v.toMap().value("updateAvailable").toBool())
            ++count;
    }
    return count;
}

QString Backend::fedoraVersion() const {
    return m_cachedFedoraVersion;
}

QStringList Backend::versionLockedPackages() const {
    QStringList list(m_versionLockedSet.cbegin(), m_versionLockedSet.cend());
    list.sort();
    return list;
}

int Backend::selectedUpdateCount() const {
    int count = 0;
    for (const auto &app : m_manifest.apps()) {
        if (app.updateAvailable && !app.missingFromSystem && app.selectedForUpdate)
            ++count;
    }
    return count;
}

void Backend::notifyInstalledAppsChanged() {
    m_installedAppsCacheDirty = true;
    emit installedAppsChanged();
}

QVariantList Backend::installedApps() const {
    if (!m_installedAppsCacheDirty)
        return m_installedAppsCache;
    QVector<ParcelApp> sorted = m_manifest.apps();
    std::sort(sorted.begin(), sorted.end(), [](const ParcelApp &a, const ParcelApp &b) {
        if (a.updateAvailable != b.updateAvailable)
            return a.updateAvailable;
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });
    QVariantList list;
    list.reserve(sorted.size());
    for (const auto &app : sorted) {
        if (m_explicitOnlyFilter && !app.explicitInstall)
            continue;
        list.append(app.toVariantMap());
    }
    m_installedAppsCache = list;
    m_installedAppsCacheDirty = false;
    return m_installedAppsCache;
}

QVariantList Backend::searchResults() const {
    return m_searchResultsCache;
}

QString Backend::settingsFilePath() const {
    return m_manifest.dataDir() + "/settings.json";
}

void Backend::loadSettings() {
    QFile file(settingsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return;

    const QJsonObject root = doc.object();
    m_aurCleanBuild = root.value("aurCleanBuild").toBool(false);
    m_aurSkipDiff = root.value("aurSkipDiff").toBool(true);
    m_aurSkipEdit = root.value("aurSkipEdit").toBool(true);
    m_aurSkipUpgradeMenu = root.value("aurSkipUpgradeMenu").toBool(true);
    m_aurKeepMakeDeps = root.value("aurKeepMakeDeps").toBool(true);
    m_plainTextLog = root.value("plainTextLog").toBool(true);
    m_autoCheckUpdates = root.value("autoCheckUpdates").toBool(true);
    m_desktopNotifications = root.value("desktopNotifications").toBool(true);
    m_defaultAddToMenu = root.value("defaultAddToMenu").toBool(true);
    m_skipFlatpakUpdates = root.value("skipFlatpakUpdates").toBool(false);
    m_skipAppImageUpdates = root.value("skipAppImageUpdates").toBool(false);
    m_dnfBestAvailable = root.value("dnfBestAvailable").toBool(true);
    m_dnfSkipBroken = root.value("dnfSkipBroken").toBool(false);

    if (!m_customDownloadsDir) {
        const QString savedDl = root.value("downloadsDir").toString().trimmed();
        if (!savedDl.isEmpty() && QDir(savedDl).exists())
            m_downloadsDir = savedDl;
    }

    if (root.contains("enabledSources") && root.value("enabledSources").isArray()) {
        QStringList loaded;
        for (const auto &v : root.value("enabledSources").toArray()) {
            QString s = v.toString();
            if (s == "aur")
                s = QStringLiteral("copr");
            if (!s.isEmpty() && !loaded.contains(s))
                loaded.append(s);
        }
        if (!loaded.isEmpty())
            m_enabledSources = loaded;
    }
}

void Backend::saveSettings() const {
    QDir dir(m_manifest.dataDir());
    if (!dir.exists() && !dir.mkpath("."))
        return;

    QJsonObject root;
    root["version"] = 3;
    root["aurCleanBuild"] = m_aurCleanBuild;
    root["aurSkipDiff"] = m_aurSkipDiff;
    root["aurSkipEdit"] = m_aurSkipEdit;
    root["aurSkipUpgradeMenu"] = m_aurSkipUpgradeMenu;
    root["aurKeepMakeDeps"] = m_aurKeepMakeDeps;
    root["plainTextLog"] = m_plainTextLog;
    root["autoCheckUpdates"] = m_autoCheckUpdates;
    root["desktopNotifications"] = m_desktopNotifications;
    root["defaultAddToMenu"] = m_defaultAddToMenu;
    root["skipFlatpakUpdates"] = m_skipFlatpakUpdates;
    root["skipAppImageUpdates"] = m_skipAppImageUpdates;
    root["dnfBestAvailable"] = m_dnfBestAvailable;
    root["dnfSkipBroken"] = m_dnfSkipBroken;
    if (!m_downloadsDir.isEmpty())
        root["downloadsDir"] = m_downloadsDir;
    QJsonArray srcArr;
    for (const QString &s : m_enabledSources)
        srcArr.append(s);
    root["enabledSources"] = srcArr;

    QSaveFile file(settingsFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) == payload.size())
        file.commit();
}

QStringList Backend::buildDnfArgs(const QString &action, const QStringList &targets) const {
    QStringList args;
    args << action << "-y";
    if (action == "install" || action == "upgrade" || action == "downgrade") {
        if (m_dnfBestAvailable)
            args << "--best";
        if (m_dnfSkipBroken)
            args << "--skip-broken";
    }
    if (m_plainTextLog)
        args << "--setopt=color=never";
    args << targets;
    return args;
}

QStringList Backend::buildYayArgs(const QString &pkgName, bool isInstall, bool useAskpass) const {
    QStringList args;
    if (useAskpass)
        args << "--sudoflags" << "-A";
    args << "-S" << "--noconfirm";
    if (isInstall)
        args << "--needed";
    args << "--answerclean" << (m_aurCleanBuild ? "All" : "None");
    if (m_aurSkipDiff)
        args << "--answerdiff" << "None";
    if (m_aurSkipEdit)
        args << "--answeredit" << "None";
    if (m_aurSkipUpgradeMenu)
        args << "--answerupgrade" << "None";
    args << (m_aurKeepMakeDeps ? "--noremovemake" : "--removemake");
    if (m_plainTextLog)
        args << "--color" << "never";
    args << "--" << ("aur/" + pkgName);
    return args;
}

void Backend::setAurCleanBuild(bool enabled) {
    if (m_aurCleanBuild == enabled) return;
    m_aurCleanBuild = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setAurSkipDiff(bool enabled) {
    if (m_aurSkipDiff == enabled) return;
    m_aurSkipDiff = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setAurSkipEdit(bool enabled) {
    if (m_aurSkipEdit == enabled) return;
    m_aurSkipEdit = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setAurSkipUpgradeMenu(bool enabled) {
    if (m_aurSkipUpgradeMenu == enabled) return;
    m_aurSkipUpgradeMenu = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setAurKeepMakeDeps(bool enabled) {
    if (m_aurKeepMakeDeps == enabled) return;
    m_aurKeepMakeDeps = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setPlainTextLog(bool enabled) {
    if (m_plainTextLog == enabled) return;
    m_plainTextLog = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setAutoCheckUpdates(bool enabled) {
    if (m_autoCheckUpdates == enabled) return;
    m_autoCheckUpdates = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setDesktopNotifications(bool enabled) {
    if (m_desktopNotifications == enabled) return;
    m_desktopNotifications = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setDefaultAddToMenu(bool enabled) {
    if (m_defaultAddToMenu == enabled) return;
    m_defaultAddToMenu = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setSkipFlatpakUpdates(bool enabled) {
    if (m_skipFlatpakUpdates == enabled) return;
    m_skipFlatpakUpdates = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setSkipAppImageUpdates(bool enabled) {
    if (m_skipAppImageUpdates == enabled) return;
    m_skipAppImageUpdates = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setDnfBestAvailable(bool enabled) {
    if (m_dnfBestAvailable == enabled) return;
    m_dnfBestAvailable = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setDnfSkipBroken(bool enabled) {
    if (m_dnfSkipBroken == enabled) return;
    m_dnfSkipBroken = enabled;
    saveSettings();
    emit aurOptionsChanged();
}

void Backend::setExplicitOnlyFilter(bool enabled) {
    if (m_explicitOnlyFilter == enabled) return;
    m_explicitOnlyFilter = enabled;
    notifyInstalledAppsChanged();
}

void Backend::resetAurOptions() {
    const bool changed = m_aurCleanBuild != false || !m_aurSkipDiff || !m_aurSkipEdit ||
                         !m_aurSkipUpgradeMenu || !m_aurKeepMakeDeps || !m_plainTextLog ||
                         !m_autoCheckUpdates || !m_desktopNotifications || !m_defaultAddToMenu ||
                         m_skipFlatpakUpdates || m_skipAppImageUpdates || !m_dnfBestAvailable || m_dnfSkipBroken;
    m_aurCleanBuild = false;
    m_aurSkipDiff = true;
    m_aurSkipEdit = true;
    m_aurSkipUpgradeMenu = true;
    m_aurKeepMakeDeps = true;
    m_plainTextLog = true;
    m_autoCheckUpdates = true;
    m_desktopNotifications = true;
    m_defaultAddToMenu = true;
    m_skipFlatpakUpdates = false;
    m_skipAppImageUpdates = false;
    m_dnfBestAvailable = true;
    m_dnfSkipBroken = false;
    saveSettings();
    if (changed)
        emit aurOptionsChanged();
}

void Backend::setSourceFilter(const QString &source) {
    static const QSet<QString> kValid = {"all", "repo", "copr", "flatpak", "github", "web", "downloads"};
    const QString normalized = kValid.contains(source) ? source : QStringLiteral("all");
    if (normalized == m_sourceFilter)
        return;
    m_sourceFilter = normalized;
    emit sourceFilterChanged();
    if (!m_searchQuery.isEmpty() || m_sourceFilter == "downloads")
        search(m_searchQuery, m_sourceFilter);
}

void Backend::toggleSearchSource(const QString &source) {
    static const QSet<QString> kToggleable = {"downloads", "repo", "copr", "flatpak", "github", "web"};
    if (!kToggleable.contains(source))
        return;
    if (m_enabledSources.contains(source)) {
        if (m_enabledSources.size() > 1)
            m_enabledSources.removeAll(source);
    } else {
        m_enabledSources.append(source);
    }
    saveSettings();
    emit enabledSourcesChanged();
    if (m_sourceFilter == "all" && !m_searchQuery.isEmpty())
        search(m_searchQuery, "all");
}

bool Backend::isSourceEnabled(const QString &source) const {
    return m_enabledSources.contains(source);
}

void Backend::setError(const QString &message) {
    if (m_errorMessage == message)
        return;
    m_errorMessage = message;
    emit errorMessageChanged();
}

void Backend::setStatus(const QString &message) {
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

void Backend::showToast(const QString &message, bool showUpdatesAction, bool alsoDesktop, const QString &desktopTitle) {
    m_toastMessage = message;
    m_toastShowUpdatesAction = showUpdatesAction;
    emit toastChanged();
    if (alsoDesktop && m_desktopNotifications && !message.isEmpty())
        MenuManager::sendDesktopToast(desktopTitle.isEmpty() ? QStringLiteral("Parcel") : desktopTitle, message);
}

void Backend::dismissToast() {
    if (m_toastMessage.isEmpty() && !m_toastShowUpdatesAction)
        return;
    m_toastMessage.clear();
    m_toastShowUpdatesAction = false;
    emit toastChanged();
}

void Backend::appendLog(const QString &text) {
    if (text.isEmpty())
        return;
    QString cleaned = text;
    if (m_plainTextLog) {
        static const QRegularExpression ansiRe(R"(\x1B\[[0-9;?]*[ -/]*[@-~])");
        cleaned.remove(ansiRe);
    }
    m_activityLog.append(cleaned);
    if (m_activityLog.size() > 200000)
        m_activityLog = m_activityLog.right(150000);
    emit activityLogChanged();
}

void Backend::setBusy(bool busy, const QString &action, double progress, const QString &detail) {
    m_busy = busy;
    m_busyAction = action;
    m_busyProgress = progress;
    m_busyDetail = detail;
    emit busyChanged();
}

void Backend::consumeProcessOutput(const QString &chunk, bool isAur) {
    if (chunk.isEmpty())
        return;
    appendLog(chunk);

    m_processLineBuffer.append(chunk);
    bool changed = false;
    while (true) {
        const int nl = m_processLineBuffer.indexOf('\n');
        const int cr = m_processLineBuffer.indexOf('\r');
        if (nl < 0 && cr < 0)
            break;
        const int splitAt = (nl < 0) ? cr : (cr < 0 ? nl : std::min(nl, cr));
        const QString line = m_processLineBuffer.left(splitAt);
        m_processLineBuffer.remove(0, splitAt + 1);

        const auto update = Parsers::parseOperationProgress(line, isAur, m_busyProgress);
        if (!update.matched)
            continue;
        if (update.progress >= 0.0) {
            const double clamped = std::clamp(update.progress, 0.0, 0.99);
            const double next = (m_busyProgress < 0.0) ? clamped : std::max(m_busyProgress, clamped);
            if (next != m_busyProgress) {
                m_busyProgress = next;
                changed = true;
            }
        }
        if (!update.detail.isEmpty() && update.detail != m_busyDetail) {
            m_busyDetail = update.detail;
            changed = true;
        }
    }
    if (m_processLineBuffer.size() > 4096)
        m_processLineBuffer = m_processLineBuffer.right(1024);
    if (changed)
        emit busyChanged();
}

void Backend::clearError() { setError({}); }
void Backend::clearStatus() { setStatus({}); }

void Backend::clearLog() {
    m_activityLog.clear();
    emit activityLogChanged();
}

void Backend::openExternalUrl(const QString &url) {
    if (!url.isEmpty())
        QDesktopServices::openUrl(QUrl(url));
}

void Backend::openLocalFolder(const QString &path) {
    if (path.isEmpty())
        return;
    const QFileInfo fi(path);
    const QString targetDir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    if (!targetDir.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(targetDir));
}

void Backend::launchApp(const QString &id) {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;

    // 1. Prefer Exec= from the .desktop file if present (handles --no-sandbox, wrapper flags, etc.).
    if (!app.desktopPath.isEmpty() && QFileInfo::exists(app.desktopPath)) {
        const auto fields = MenuManager::parseDesktopFile(app.desktopPath);
        const QString rawExec = fields.value("Exec");
        const QStringList parts = splitDesktopExec(rawExec);
        if (!parts.isEmpty()) {
            const QString prog = parts.first();
            const QStringList args = parts.mid(1);
            if (QProcess::startDetached(prog, args)) {
                appendLog("Launched " + app.displayName + ": " + parts.join(' ') + "\n");
                return;
            }
        }
    }

    // 2. Flatpak launch.
    if (app.source == "flatpak" || app.kind == "flatpak") {
        const QString flatpak = QStandardPaths::findExecutable("flatpak");
        const QString fpId = app.packageId.isEmpty() ? app.name : app.packageId;
        if (!flatpak.isEmpty() && !fpId.isEmpty() && QProcess::startDetached(flatpak, {"run", fpId})) {
            appendLog("Launched Flatpak " + fpId + "\n");
            return;
        }
    }

    // 3. Direct AppImage or local binaryPath.
    if (!app.binaryPath.isEmpty() && QFileInfo(app.binaryPath).isFile()) {
        if (QProcess::startDetached(app.binaryPath, {}))
            return;
        setError(tr("Could not launch %1").arg(app.displayName));
        return;
    }

    // 4. Symlink or executable on PATH.
    if (!app.symlinkPath.isEmpty() && QFileInfo::exists(app.symlinkPath)) {
        if (QProcess::startDetached(app.symlinkPath, {}))
            return;
    }
    const QString exe = QStandardPaths::findExecutable(app.name);
    if (exe.isEmpty()) {
        setError(tr("No executable named '%1' was found on PATH").arg(app.name));
        return;
    }
    QProcess::startDetached(exe, {});
}

void Backend::refreshInstalled() {
    reconcileSystemState();
}

void Backend::setDownloadsDir(const QString &dirPathOrUrl) {
    QString path = dirPathOrUrl.trimmed();
    if (path.startsWith("file://"))
        path = QUrl(path).toLocalFile();
    if (path.isEmpty() || !QDir(path).exists())
        return;
    if (path == m_downloadsDir)
        return;
    if (!m_downloadsWatcher.directories().isEmpty())
        m_downloadsWatcher.removePaths(m_downloadsWatcher.directories());
    m_downloadsDir = path;
    m_downloadsWatcher.addPath(m_downloadsDir);
    saveSettings();
    emit downloadsDirChanged();
    refreshDownloads();
}

void Backend::refreshDownloads() {
    if (QDir(m_downloadsDir).exists() && !m_downloadsWatcher.directories().contains(m_downloadsDir))
        m_downloadsWatcher.addPath(m_downloadsDir);

    QVariantList items;
    QDir dir(m_downloadsDir);
    if (dir.exists()) {
        QFileInfoList candidates;
        const QFileInfoList topEntries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
        for (const QFileInfo &entry : topEntries) {
            if (entry.fileName().startsWith('.'))
                continue;
            if (entry.isFile()) {
                candidates.append(entry);
            } else if (entry.isDir()) {
                QDir sub(entry.absoluteFilePath());
                for (const QFileInfo &subFi : sub.entryInfoList(QDir::Files | QDir::Readable)) {
                    if (!subFi.fileName().startsWith('.'))
                        candidates.append(subFi);
                }
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](const QFileInfo &a, const QFileInfo &b) {
            return a.lastModified() > b.lastModified();
        });

        const bool hasDnf = !FedoraTools::findDnfBinary().isEmpty();
        const bool hasBsdtar = !QStandardPaths::findExecutable("bsdtar").isEmpty();
        const bool hasRpmbuild = !QStandardPaths::findExecutable("rpmbuild").isEmpty();

        for (const QFileInfo &fi : candidates) {
            const auto info = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
            if (!info.valid)
                continue;

            auto tracked = m_manifest.find(info.id);
            if (!tracked.has_value() && (info.kind == "archive" || info.kind == "deb" || info.kind == "rpm" || info.kind == "appimage"))
                tracked = m_manifest.find("repo:" + info.name);

            const bool installedByParcel = tracked.has_value() && !tracked->missingFromSystem;
            const bool installedOnSystem = (info.kind == "rpm" || info.kind == "pkg")
                                               ? m_systemPackages.contains(info.name)
                                               : (installedByParcel || m_systemPackages.contains(info.name));
            const QString installedVer = tracked.has_value()
                                             ? tracked->installedVersion
                                             : (m_systemPackages.contains(info.name) ? m_systemPackages.value(info.name) : QString());
            const bool newer = installedByParcel && !info.version.isEmpty() && !installedVer.isEmpty()
                               && Parsers::compareVersions(installedVer, info.version) < 0;

            QString sourceTag = QStringLiteral("local");
            if (info.kind == "rpm" || info.kind == "pkg") sourceTag = QStringLiteral("local-pkg");
            else if (info.kind == "flatpakref") sourceTag = QStringLiteral("flatpak");

            QString desc = tr("Local %1 file in %2").arg(info.kind.toUpper(), fi.absolutePath());
            if (info.kind == "deb")
                desc = tr("Ubuntu/Debian .deb in %1 (extract locally or convert to native Fedora RPM)").arg(fi.absolutePath());
            else if (info.kind == "rpm")
                desc = tr("Native Fedora .rpm in %1 (install directly via DNF)").arg(fi.absolutePath());
            else if (info.kind == "archive")
                desc = tr("Linux archive in %1 (install locally or package as native Fedora RPM)").arg(fi.absolutePath());
            else if (info.kind == "appimage")
                desc = tr("AppImage in %1 (install locally or convert to native Fedora RPM)").arg(fi.absolutePath());

            SearchResult evalItem;
            evalItem.id = info.id;
            evalItem.name = info.name;
            evalItem.displayName = info.displayName;
            evalItem.source = QStringLiteral("local");
            evalItem.kind = info.kind;
            evalItem.localPath = info.filePath;
            evalItem.assetName = info.fileName;
            Parsers::evaluateAndRankSearchResult(evalItem, {}, hasDnf, hasBsdtar, hasRpmbuild);

            items.append(QVariantMap{
                {"id", info.id},
                {"name", info.name},
                {"displayName", info.displayName},
                {"kind", info.kind},
                {"source", sourceTag},
                {"repository", info.kind},
                {"packageId", info.name},
                {"version", info.version},
                {"description", desc},
                {"filePath", info.filePath},
                {"localPath", info.filePath},
                {"fileName", info.fileName},
                {"sizeBytes", fi.size()},
                {"sizeLabel", Parsers::formatByteSize(fi.size())},
                {"modifiedAt", fi.lastModified().toUTC().toString(Qt::ISODate)},
                {"installedByParcel", installedByParcel},
                {"installedOnSystem", installedOnSystem},
                {"installedVersion", installedVer},
                {"updateAvailable", newer},
                {"installable", evalItem.installable},
                {"unavailableReason", evalItem.unavailableReason},
                {"installScore", evalItem.installScore},
            });
        }

        // Always list installable best options first; non-installable files sort to the bottom.
        std::stable_sort(items.begin(), items.end(), [](const QVariant &va, const QVariant &vb) {
            const QVariantMap a = va.toMap();
            const QVariantMap b = vb.toMap();
            const bool instA = a.value("installable", true).toBool();
            const bool instB = b.value("installable", true).toBool();
            if (instA != instB)
                return instA;
            return a.value("installScore").toInt() > b.value("installScore").toInt();
        });
    }

    m_downloadPackages = items;
    emit downloadsChanged();
}

void Backend::inspectLocalPackage(const QString &filePath) {
    ++m_inspectGeneration;
    const int gen = m_inspectGeneration;
    m_inspectedLocalInfo.clear();

    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        m_inspectingLocal = false;
        emit inspectedLocalInfoChanged();
        return;
    }

    const auto localInfo = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
    if (!localInfo.valid) {
        m_inspectingLocal = false;
        emit inspectedLocalInfoChanged();
        return;
    }

    QVariantMap out;
    out["filePath"] = fi.absoluteFilePath();
    out["kind"] = localInfo.kind;
    out["appName"] = localInfo.displayName;
    out["slug"] = localInfo.name;
    out["version"] = localInfo.version;
    out["checkingOnline"] = false;

    QString homepageUrl;
    QString githubRepo;
    QString updateFeedUrl;

    if (localInfo.kind == "archive") {
        const auto meta = PackageInspector::inspectArchive(fi.absoluteFilePath());
        out = meta.toVariantMap();
        out["filePath"] = fi.absoluteFilePath();
        homepageUrl = meta.homepageUrl;
        githubRepo = meta.githubRepo;
        updateFeedUrl = meta.updateFeedUrl;
    } else if (localInfo.kind == "deb") {
        const auto meta = PackageInspector::inspectDeb(fi.absoluteFilePath());
        out = meta.toVariantMap();
        out["filePath"] = fi.absoluteFilePath();
        homepageUrl = meta.homepage;
        githubRepo = Parsers::parseGithubRepoReference(meta.homepage);
    } else if (localInfo.kind == "rpm") {
        const auto meta = PackageInspector::inspectRpm(fi.absoluteFilePath());
        out = meta.toVariantMap();
        out["filePath"] = fi.absoluteFilePath();
        homepageUrl = meta.homepage;
        githubRepo = Parsers::parseGithubRepoReference(meta.homepage);
    } else {
        out["valid"] = true;
    }

    const auto csum = PackageInspector::verifyFileSha256(fi.absoluteFilePath());
    out["checksum"] = csum.toVariantMap();
    out["sha256"] = csum.actualSha256;
    out["checksumVerified"] = csum.verified;
    out["checksumMismatch"] = csum.mismatch;
    out["checksumSummary"] = csum.summary;

    const bool canCheckOnline = m_autoCheckUpdates &&
                                (localInfo.kind == "archive" || localInfo.kind == "deb" || localInfo.kind == "rpm" || localInfo.kind == "appimage") &&
                                qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen";
    out["checkingOnline"] = canCheckOnline;
    m_inspectedLocalInfo = out;
    m_inspectingLocal = canCheckOnline;
    emit inspectedLocalInfoChanged();

    if (canCheckOnline) {
        checkLocalFileOnlineVersion(gen, fi.absoluteFilePath(),
                                    out.value("slug").toString(),
                                    out.value("version").toString(),
                                    localInfo.kind,
                                    homepageUrl, githubRepo, updateFeedUrl);
    }
}

void Backend::checkLocalFileOnlineVersion(int generation, const QString &filePath, const QString &slug,
                                          const QString &version, const QString &kind,
                                          const QString &homepageUrl, const QString &githubRepo,
                                          const QString &updateFeedUrl) {
    auto finishProbe = [this, generation, filePath](bool updateAvail, const QString &latest,
                                                    const QString &dlUrl, const QString &srcLabel,
                                                    const QString &note, const QString &ghRepo,
                                                    const QString &aurPkg, const QString &feed) {
        if (generation != m_inspectGeneration || m_inspectedLocalInfo.value("filePath").toString() != filePath)
            return;
        m_inspectedLocalInfo["checkingOnline"] = false;
        m_inspectedLocalInfo["onlineUpdateAvailable"] = updateAvail;
        m_inspectedLocalInfo["onlineLatestVersion"] = latest;
        m_inspectedLocalInfo["onlineUpdateUrl"] = dlUrl;
        m_inspectedLocalInfo["onlineSourceLabel"] = srcLabel;
        m_inspectedLocalInfo["onlineNote"] = note;
        if (!ghRepo.isEmpty()) m_inspectedLocalInfo["githubRepo"] = ghRepo;
        if (!aurPkg.isEmpty()) m_inspectedLocalInfo["aurPkgbase"] = aurPkg;
        if (!feed.isEmpty()) m_inspectedLocalInfo["updateFeedUrl"] = feed;
        m_inspectingLocal = false;
        emit inspectedLocalInfoChanged();
    };

    const QString preferKind = (kind == "archive" || kind == "deb" || kind == "appimage") ? kind : QString();

    // 1. Update feed (electron-updater latest-linux.yml)
    if (!updateFeedUrl.isEmpty()) {
        const QUrl feedBase(updateFeedUrl);
        QString cand = updateFeedUrl;
        if (!feedBase.path().endsWith(".yml", Qt::CaseInsensitive) &&
            !feedBase.path().endsWith(".yaml", Qt::CaseInsensitive) &&
            !feedBase.path().endsWith(".json", Qt::CaseInsensitive)) {
            const QString baseStr = updateFeedUrl.endsWith('/') ? updateFeedUrl : (updateFeedUrl + "/");
            cand = baseStr + (Parsers::hostArch() == "aarch64" ? "latest-linux-arm64.yml" : "latest-linux.yml");
        }
        QNetworkReply *reply = m_network.get(makeRequest(QUrl(cand)));
        connect(reply, &QNetworkReply::finished, this, [=]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const auto parsed = Parsers::parseElectronUpdateManifest(
                    QString::fromUtf8(reply->readAll()), reply->url().toString(), Parsers::hostArch(), preferKind);
                if (parsed.valid) {
                    const bool newer = !version.isEmpty() && Parsers::compareVersions(version, parsed.version) < 0;
                    const QString lbl = QString("Update feed (%1)").arg(QUrl(updateFeedUrl).host());
                    finishProbe(newer, parsed.version, parsed.downloadUrl, lbl,
                                newer ? tr("Newer version %1 available via %2").arg(parsed.version, lbl)
                                      : tr("Local file (%1) is up to date (%2)").arg(version, lbl),
                                githubRepo, {}, updateFeedUrl);
                    return;
                }
            }
            // Fall through to GitHub if known.
            if (!githubRepo.isEmpty()) {
                QNetworkReply *ghReply = m_network.get(makeRequest(QUrl("https://api.github.com/repos/" + githubRepo + "/releases/latest"), true));
                connect(ghReply, &QNetworkReply::finished, this, [=]() {
                    ghReply->deleteLater();
                    if (ghReply->error() == QNetworkReply::NoError) {
                        const auto rel = Parsers::parseGithubReleaseJson(ghReply->readAll(), Parsers::hostArch(), preferKind);
                        if (rel.valid) {
                            const bool newer = !version.isEmpty() && Parsers::compareVersions(version, rel.tagName) < 0;
                            const QString lbl = QString("GitHub (%1)").arg(githubRepo);
                            finishProbe(newer, cleanShortVersion(rel.tagName), rel.downloadUrl, lbl,
                                        newer ? tr("Newer version %1 available via %2").arg(rel.tagName, lbl)
                                              : tr("Local file is up to date (%1)").arg(lbl),
                                        githubRepo, {}, updateFeedUrl);
                            return;
                        }
                    }
                    finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), githubRepo, {}, updateFeedUrl);
                });
            } else {
                finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), {}, {}, updateFeedUrl);
            }
        });
        return;
    }

    // 2. Direct GitHub repo if embedded
    if (!githubRepo.isEmpty()) {
        QNetworkReply *ghReply = m_network.get(makeRequest(QUrl("https://api.github.com/repos/" + githubRepo + "/releases/latest"), true));
        connect(ghReply, &QNetworkReply::finished, this, [=]() {
            ghReply->deleteLater();
            if (ghReply->error() == QNetworkReply::NoError) {
                const auto rel = Parsers::parseGithubReleaseJson(ghReply->readAll(), Parsers::hostArch(), preferKind);
                if (rel.valid) {
                    const bool newer = !version.isEmpty() && Parsers::compareVersions(version, rel.tagName) < 0;
                    const QString lbl = QString("GitHub (%1)").arg(githubRepo);
                    finishProbe(newer, cleanShortVersion(rel.tagName), rel.downloadUrl, lbl,
                                newer ? tr("Newer version %1 available via %2").arg(rel.tagName, lbl)
                                      : tr("Local file is up to date (%1)").arg(lbl),
                                githubRepo, {}, {});
                    return;
                }
            }
            finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), githubRepo, {}, {});
        });
        return;
    }

    // 3. Auto-discover via GitHub repository name search
    if (slug.size() < 3) {
        finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), {}, {}, {});
        return;
    }
    QUrl ghSearch("https://api.github.com/search/repositories");
    QUrlQuery q;
    q.addQueryItem("q", slug + " in:name");
    q.addQueryItem("sort", "stars");
    q.addQueryItem("per_page", "5");
    ghSearch.setQuery(q);
    QNetworkReply *reply = m_network.get(makeRequest(ghSearch, true));
    connect(reply, &QNetworkReply::finished, this, [=]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const auto repos = Parsers::parseGithubSearchJson(reply->readAll());
            QString compact = slug;
            compact.remove('-');
            for (const auto &r : repos) {
                const QString rn = r.name.toLower();
                if (rn == slug || rn == compact) {
                    QNetworkReply *relReply = m_network.get(
                        makeRequest(QUrl("https://api.github.com/repos/" + r.repository + "/releases/latest"), true));
                    connect(relReply, &QNetworkReply::finished, this, [=]() {
                        relReply->deleteLater();
                        if (relReply->error() == QNetworkReply::NoError) {
                            const auto rel = Parsers::parseGithubReleaseJson(relReply->readAll(), Parsers::hostArch(), preferKind);
                            if (rel.valid) {
                                const bool newer = !version.isEmpty() && Parsers::compareVersions(version, rel.tagName) < 0;
                                const QString lbl = QString("GitHub (%1)").arg(r.repository);
                                finishProbe(newer, cleanShortVersion(rel.tagName), rel.downloadUrl, lbl,
                                            newer ? tr("Newer version %1 available via %2").arg(rel.tagName, lbl)
                                                  : tr("Local file is up to date (%1)").arg(lbl),
                                            r.repository, {}, {});
                                return;
                            }
                        }
                        finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), {}, {}, {});
                    });
                    return;
                }
            }
        }
        // Fallback: homepage scan if present
        if (!homepageUrl.isEmpty()) {
            QNetworkReply *pageReply = m_network.get(makeRequest(QUrl(homepageUrl), false, true));
            connect(pageReply, &QNetworkReply::finished, this, [=]() {
                pageReply->deleteLater();
                if (pageReply->error() == QNetworkReply::NoError) {
                    const auto links = Parsers::parseWebpageLinuxDownloads(
                        QString::fromUtf8(pageReply->readAll()), pageReply->url().toString(), Parsers::hostArch());
                    if (!links.isEmpty()) {
                        const auto &best = links.first();
                        const QString lbl = QString("Web (%1)").arg(QUrl(homepageUrl).host());
                        const bool newer = !best.version.isEmpty() && !version.isEmpty() &&
                                           Parsers::compareVersions(version, best.version) < 0;
                        finishProbe(newer, best.version, best.downloadUrl, lbl,
                                    newer ? tr("Newer version %1 available via %2").arg(best.version, lbl)
                                          : tr("Direct link found on %1").arg(lbl),
                                    {}, {}, {});
                        return;
                    }
                }
                finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), {}, {}, {});
            });
            return;
        }
        finishProbe(false, {}, {}, {}, tr("No automatic online source detected"), {}, {}, {});
    });
}

void Backend::downloadAndInstallLatestForLocal(const QString &installMode, bool addToMenu, const QString &menuCategory) {
    const QString url = m_inspectedLocalInfo.value("onlineUpdateUrl").toString();
    if (url.isEmpty())
        return;

    const QString fname = QUrl::fromPercentEncoding(QFileInfo(QUrl(url).path()).fileName().toUtf8());
    QString kind = Parsers::classifyFilename(fname);
    if (kind.isEmpty())
        kind = m_inspectedLocalInfo.value("kind", QStringLiteral("appimage")).toString();

    QVariantMap item;
    item["id"] = (kind == "archive" ? "archive:" : (kind == "deb" ? "deb:" : "local:")) +
                 m_inspectedLocalInfo.value("slug").toString();
    item["name"] = m_inspectedLocalInfo.value("slug").toString();
    item["displayName"] = m_inspectedLocalInfo.value("appName").toString();
    item["source"] = "local";
    item["kind"] = kind;
    item["repository"] = kind;
    item["version"] = m_inspectedLocalInfo.value("onlineLatestVersion").toString();
    item["downloadUrl"] = url;
    item["url"] = m_inspectedLocalInfo.value("homepageUrl").toString();
    item["githubRepo"] = m_inspectedLocalInfo.value("githubRepo").toString();
    item["aurPkgbase"] = m_inspectedLocalInfo.value("aurPkgbase").toString();
    item["updateFeedUrl"] = m_inspectedLocalInfo.value("updateFeedUrl").toString();
    item["updateSourceLabel"] = m_inspectedLocalInfo.value("onlineSourceLabel").toString();
    item["assetName"] = fname;

    QString mode = installMode;
    if (mode.isEmpty()) {
        if (kind == "archive") mode = QStringLiteral("archive_local");
        else if (kind == "deb") mode = QStringLiteral("deb_local");
        else mode = QStringLiteral("default");
    }
    installAppWithOptions(item, mode, addToMenu, menuCategory);
}

void Backend::installLocalFile(const QString &filePathOrUrl) {
    clearError();
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith("file://"))
        path = QUrl(path).toLocalFile();
    if (path.isEmpty())
        return;

    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        setError(tr("File not found: %1").arg(path));
        return;
    }

    const auto info = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
    if (!info.valid) {
        setError(tr("Unsupported package file: %1. Choose an .AppImage, .pkg.tar.*, .deb, Linux archive, or .flatpakref.")
                     .arg(fi.fileName()));
        return;
    }

    QVariantMap item;
    item["id"] = info.id;
    item["name"] = info.name;
    item["displayName"] = info.displayName;
    item["kind"] = info.kind;
    item["version"] = info.version;
    item["filePath"] = info.filePath;
    item["localPath"] = info.filePath;
    item["fileName"] = info.fileName;
    item["description"] = tr("Installed from %1").arg(info.fileName);

    QString defaultMode = QStringLiteral("default");
    if (info.kind == "archive") defaultMode = QStringLiteral("archive_local");
    else if (info.kind == "deb") defaultMode = QStringLiteral("deb_local");
    else if (info.kind == "flatpakref") defaultMode = QStringLiteral("flatpak_user");

    installAppWithOptions(item, defaultMode, m_defaultAddToMenu, QStringLiteral("Auto (Recommended)"));
}

void Backend::reconcileSystemState() {
    auto collect = []() {
        struct ReconcileSnapshot {
            QHash<QString, QString> systemPackages;
            QSet<QString> versionLocked;
            QSet<QString> userInstalled;
            QHash<QString, FlatpakInstalledEntry> flatpaks;
            bool hasRpm = false;
            bool hasFlatpak = false;
        };
        ReconcileSnapshot snap;
        const QString rpmBin = QStandardPaths::findExecutable("rpm");
        snap.hasRpm = !rpmBin.isEmpty();
        snap.systemPackages = FedoraTools::queryInstalledRpms();
        snap.versionLocked = FedoraTools::queryVersionLockedPackages();
        snap.userInstalled = FedoraTools::queryUserInstalledRpms();

        const QString flatpak = QStandardPaths::findExecutable("flatpak");
        snap.hasFlatpak = !flatpak.isEmpty();
        if (snap.hasFlatpak) {
            QProcess fp;
            fp.start(flatpak, {"list", "--app", "--columns=application,name,version,origin,installation"});
            if (fp.waitForFinished(4000) && fp.exitCode() == 0) {
                for (const auto &entry : Parsers::parseFlatpakListOutput(QString::fromUtf8(fp.readAllStandardOutput())))
                    snap.flatpaks.insert(entry.appId, entry);
            }
        }
        return snap;
    };

    if (m_asyncQueries) {
        if (m_reconciling)
            return;
        m_reconciling = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self, collect]() {
            const auto snap = collect();
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, snap]() {
                if (!self)
                    return;
                self->m_reconciling = false;
                self->applyReconciledState(snap.systemPackages, snap.versionLocked,
                                           snap.userInstalled, snap.flatpaks,
                                           snap.hasRpm, snap.hasFlatpak);
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    const auto snap = collect();
    applyReconciledState(snap.systemPackages, snap.versionLocked,
                         snap.userInstalled, snap.flatpaks,
                         snap.hasRpm, snap.hasFlatpak);
}

void Backend::applyReconciledState(const QHash<QString, QString> &systemPackages,
                                   const QSet<QString> &versionLocked,
                                   const QSet<QString> &userInstalled,
                                   const QHash<QString, FlatpakInstalledEntry> &flatpaks,
                                   bool hasRpm,
                                   bool hasFlatpak) {
    m_systemPackages = systemPackages;
    m_versionLockedSet = versionLocked;
    m_userInstalledPackages = userInstalled;
    m_systemFlatpaks = flatpaks;
    emit versionLockedChanged();

    bool manifestDirty = false;
    for (auto &app : m_manifest.apps()) {
        const QString pkgKey = app.packageId.isEmpty() ? app.name : app.packageId;
        if (app.source == "repo" || app.source == "copr" || app.source == "aur" ||
            app.installMode == "archive_pkg" || app.installMode == "deb_pkg" ||
            app.installMode == "rpm_pkg" || app.installMode == "appimage_pkg") {
            const bool locked = m_versionLockedSet.contains(pkgKey);
            if (app.versionLocked != locked) {
                app.versionLocked = locked;
                manifestDirty = true;
            }
            if (!m_userInstalledPackages.isEmpty()) {
                const bool explicitNow = m_userInstalledPackages.contains(pkgKey);
                if (app.explicitInstall != explicitNow) {
                    app.explicitInstall = explicitNow;
                    manifestDirty = true;
                }
            }
            if (m_systemPackages.contains(pkgKey)) {
                const QString actual = m_systemPackages.value(pkgKey);
                app.missingFromSystem = false;
                if (actual != app.installedVersion) {
                    app.installedVersion = actual;
                    manifestDirty = true;
                }
                if (!app.latestVersion.isEmpty() && Parsers::compareVersions(app.installedVersion, app.latestVersion) >= 0) {
                    if (app.updateAvailable) {
                        app.updateAvailable = false;
                        manifestDirty = true;
                    }
                }
            } else if (hasRpm) {
                app.missingFromSystem = true;
                app.updateAvailable = false;
            }
        } else if (app.source == "flatpak" || app.kind == "flatpak") {
            if (m_systemFlatpaks.contains(pkgKey)) {
                const auto &fp = m_systemFlatpaks.value(pkgKey);
                app.missingFromSystem = false;
                if (!fp.version.isEmpty() && fp.version != app.installedVersion) {
                    app.installedVersion = fp.version;
                    manifestDirty = true;
                }
            } else if (hasFlatpak) {
                app.missingFromSystem = true;
                app.updateAvailable = false;
            }
        } else if (app.source == "github" || app.source == "local" || app.source == "web") {
            const QString target = !app.binaryPath.isEmpty() ? app.binaryPath : app.localPath;
            app.missingFromSystem = target.isEmpty() || !QFileInfo::exists(target);
            if (app.missingFromSystem)
                app.updateAvailable = false;
        }
    }

    refreshMenuStatuses();

    if (manifestDirty)
        m_manifest.save();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
}

void Backend::refreshMenuStatuses() {
    bool changed = false;
    for (auto &app : m_manifest.apps()) {
        QString desktopPath = app.desktopPath;
        if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath)) {
            desktopPath = MenuManager::findExistingDesktopFile(
                Parsers::sanitizeSlug(app.name), app.packageId.isEmpty() ? app.name : app.packageId, app.kind);
        }
        const auto st = MenuManager::checkMenuVisibility(desktopPath);
        const QString validPath = (!desktopPath.isEmpty() && QFileInfo::exists(desktopPath)) ? desktopPath : QString();
        const bool waylandOn = !validPath.isEmpty() && MenuManager::isWaylandFlagEnabled(validPath);
        if (app.inMenu != st.visible ||
            app.waylandForced != waylandOn ||
            (!st.mainCategory.isEmpty() && app.menuCategory != st.mainCategory) ||
            (!validPath.isEmpty() && app.desktopPath != validPath)) {
            app.inMenu = st.visible;
            app.waylandForced = waylandOn;
            if (!st.mainCategory.isEmpty())
                app.menuCategory = st.mainCategory;
            if (!validPath.isEmpty())
                app.desktopPath = validPath;
            changed = true;
        }
    }
    if (changed)
        m_manifest.save();
    scanDuplicateMenuEntries();
}

int Backend::discoverInstalledApps() {
    int added = 0;
    const QString home = QDir::homePath();

    // 1. Discover Flatpaks
    const QString flatpak = QStandardPaths::findExecutable("flatpak");
    if (!flatpak.isEmpty()) {
        QProcess fp;
        fp.start(flatpak, {"list", "--app", "--columns=application,name,version,origin,installation"});
        if (fp.waitForFinished(5000) && fp.exitCode() == 0) {
            for (const auto &entry : Parsers::parseFlatpakListOutput(QString::fromUtf8(fp.readAllStandardOutput()))) {
                const QString id = "flatpak:" + entry.appId;
                if (m_manifest.contains(id))
                    continue;
                ParcelApp app;
                app.id = id;
                app.name = entry.appId;
                app.displayName = entry.name.isEmpty() ? entry.appId : entry.name;
                app.source = "flatpak";
                app.kind = "flatpak";
                app.installMode = entry.systemScope ? QStringLiteral("flatpak_system") : QStringLiteral("flatpak_user");
                app.packageId = entry.appId;
                app.repository = entry.origin.isEmpty() ? QStringLiteral("flathub") : entry.origin;
                app.url = "https://flathub.org/apps/" + entry.appId;
                app.installedVersion = entry.version;
                app.latestVersion = entry.version;
                app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                m_manifest.upsert(app);
                ++added;
            }
        }
    }

    // 2. Discover local AppImages in ~/Applications and ~/.local/share/AppImages
    const QStringList appImageDirs = {
        home + "/Applications",
        home + "/.local/share/AppImages",
    };
    for (const QString &dirPath : appImageDirs) {
        QDir dir(dirPath);
        if (!dir.exists())
            continue;
        for (const QFileInfo &fi : dir.entryInfoList({"*.AppImage", "*.appimage"}, QDir::Files)) {
            const auto info = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
            if (!info.valid)
                continue;
            if (m_manifest.contains(info.id))
                continue;
            ParcelApp app;
            app.id = info.id;
            app.name = info.name;
            app.displayName = info.displayName;
            app.source = "local";
            app.kind = "appimage";
            app.repository = "appimage";
            app.description = tr("Discovered AppImage in %1").arg(dirPath);
            app.installedVersion = info.version;
            app.latestVersion = info.version;
            app.binaryPath = fi.absoluteFilePath();
            app.localPath = fi.absoluteFilePath();
            app.assetName = fi.fileName();
            app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            m_manifest.upsert(app);
            ++added;
        }
    }

    // 3. Discover ~/.local/opt/* installs
    QDir localOpt(home + "/.local/opt");
    if (localOpt.exists()) {
        for (const QFileInfo &d : localOpt.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString slug = Parsers::sanitizeSlug(d.fileName());
            bool already = false;
            for (const auto &existing : m_manifest.apps()) {
                if (existing.name == slug || existing.binaryPath == d.absoluteFilePath()) {
                    already = true;
                    break;
                }
            }
            if (already)
                continue;
            const auto hints = PackageInspector::inspectInstalledDirMetadata(d.absoluteFilePath());
            ParcelApp app;
            app.id = "archive:" + slug;
            app.name = slug;
            app.displayName = d.fileName();
            app.source = "local";
            app.kind = "archive";
            app.installMode = "archive_local";
            app.repository = "archive";
            app.description = tr("Local user install in %1").arg(d.absoluteFilePath());
            app.binaryPath = d.absoluteFilePath();
            app.localPath = d.absoluteFilePath();
            app.url = hints.homepageUrl;
            app.githubRepo = hints.githubRepo;
            app.updateFeedUrl = hints.updateFeedUrl;
            app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            m_manifest.upsert(app);
            ++added;
        }
    }

    reconcileSystemState();
    if (added > 0) {
        m_manifest.save();
        notifyInstalledAppsChanged();
    }
    setStatus(added > 0 ? tr("Discovered %1 installed app(s)").arg(added)
                        : tr("No additional installed apps discovered"));
    appendLog(QString("Discovered %1 additional installed app(s).\n").arg(added));
    return added;
}

void Backend::search(const QString &query, const QString &source) {
    const QString trimmed = query.trimmed();
    if (!source.isEmpty() && source != m_sourceFilter) {
        static const QSet<QString> kValid = {"all", "repo", "copr", "flatpak", "github", "web", "downloads"};
        m_sourceFilter = kValid.contains(source) ? source : QStringLiteral("all");
        emit sourceFilterChanged();
    }
    m_searchQuery = trimmed;
    emit searchQueryChanged();
    clearError();

    ++m_searchGeneration;
    const int gen = m_searchGeneration;
    m_downloadSearchResults.clear();
    m_repoResults.clear();
    m_aurResults.clear();
    m_coprResults.clear();
    m_flatpakResults.clear();
    m_githubResults.clear();
    m_webResults.clear();
    m_scannedPageResults.clear();
    m_mergedResults.clear();
    emit searchResultsChanged();

    if (trimmed.isEmpty() && m_sourceFilter != "downloads") {
        m_searching = false;
        m_pendingSearchLegs = 0;
        emit searchingChanged();
        emit searchFinished();
        return;
    }

    const QString directGithubRepo = Parsers::parseGithubRepoReference(trimmed);
    const bool useAll = (m_sourceFilter == "all");
    const bool wantDownloads = directGithubRepo.isEmpty() && (m_sourceFilter == "downloads" || (useAll && isSourceEnabled("downloads")));
    const bool wantRepo = directGithubRepo.isEmpty() && !trimmed.isEmpty() && (m_sourceFilter == "repo" || (useAll && isSourceEnabled("repo")));
    const bool wantCopr = directGithubRepo.isEmpty() && !trimmed.isEmpty() && (m_sourceFilter == "copr" || (useAll && isSourceEnabled("copr")));
    const bool wantFlatpak = directGithubRepo.isEmpty() && !trimmed.isEmpty() && (m_sourceFilter == "flatpak" || (useAll && isSourceEnabled("flatpak")));
    const bool wantGithub = !directGithubRepo.isEmpty() || (!trimmed.isEmpty() && (m_sourceFilter == "github" || (useAll && isSourceEnabled("github"))));
    const bool wantWeb = directGithubRepo.isEmpty() && !trimmed.isEmpty() && (m_sourceFilter == "web" || (useAll && isSourceEnabled("web")));

    // Downloads search is local & synchronous.
    if (wantDownloads) {
        refreshDownloads();
        for (const QVariant &v : m_downloadPackages) {
            const QVariantMap m = v.toMap();
            const QString hay = m.value("fileName").toString() + " " + m.value("displayName").toString();
            if (!matchesQueryTokens(hay, trimmed))
                continue;
            SearchResult item;
            item.id = m.value("id").toString();
            item.name = m.value("name").toString();
            item.displayName = m.value("displayName").toString();
            item.source = "local";
            item.kind = m.value("kind").toString();
            item.repository = "downloads";
            item.packageId = item.name;
            item.version = m.value("version").toString();
            item.description = m.value("description").toString();
            item.localPath = m.value("filePath").toString();
            item.assetName = m.value("fileName").toString();
            item.sizeBytes = m.value("sizeBytes").toLongLong();
            item.arch = Parsers::hostArch();
            m_downloadSearchResults.append(item);
        }
    }

    m_pendingSearchLegs = (wantRepo ? 1 : 0) + (wantCopr ? 1 : 0) + (wantFlatpak ? 1 : 0) +
                          (wantGithub ? 1 : 0) + (wantWeb ? 1 : 0);
    if (m_pendingSearchLegs == 0) {
        rebuildSearchResults();
        m_searching = false;
        emit searchingChanged();
        emit searchFinished();
        return;
    }

    m_searching = true;
    emit searchingChanged();
    if (!m_downloadSearchResults.isEmpty())
        rebuildSearchResults();

    if (wantRepo) {
        const QString dnf = FedoraTools::findDnfBinary();
        if (dnf.isEmpty()) {
            if (m_sourceFilter == "repo")
                setError(tr("dnf was not found on this system"));
            finishSearchLeg(gen);
        } else {
            auto capRepoResults = [trimmed](QVector<SearchResult> results) {
                constexpr int kMaxRepoResults = 120;
                if (results.size() <= kMaxRepoResults)
                    return results;
                const QString qLow = trimmed.toLower();
                std::stable_sort(results.begin(), results.end(), [&qLow](const SearchResult &a, const SearchResult &b) {
                    const QString an = a.name.toLower();
                    const QString bn = b.name.toLower();
                    const int aRank = (an == qLow) ? 0 : (an.startsWith(qLow) ? 1 : 2);
                    const int bRank = (bn == qLow) ? 0 : (bn.startsWith(qLow) ? 1 : 2);
                    if (aRank != bRank)
                        return aRank < bRank;
                    return an.size() < bn.size();
                });
                results.resize(kMaxRepoResults);
                return results;
            };

            auto runFallbackSearch = [this, gen, dnf, trimmed, capRepoResults](bool cacheOnly) {
                auto *fb = new QProcess(this);
                connect(fb, &QProcess::finished, this, [this, fb, gen, capRepoResults](int fbCode, QProcess::ExitStatus fbStatus) {
                    fb->deleteLater();
                    if (gen != m_searchGeneration)
                        return;
                    if (fbStatus == QProcess::NormalExit && fbCode == 0)
                        m_repoResults = capRepoResults(Parsers::parseDnfSearch(QString::fromUtf8(fb->readAllStandardOutput())));
                    finishSearchLeg(gen);
                });
                connect(fb, &QProcess::errorOccurred, this, [this, fb, gen](QProcess::ProcessError) {
                    if (fb->state() == QProcess::NotRunning) {
                        fb->deleteLater();
                        if (gen == m_searchGeneration)
                            finishSearchLeg(gen);
                    }
                });
                QStringList fbArgs = {"search", "-q"};
                if (cacheOnly)
                    fbArgs.prepend("-C");
                fbArgs << trimmed;
                fb->start(dnf, fbArgs);
            };

            // Try local DNF cache (-C) first: ~1s instead of 14s+ downloading remote repo metadata!
            auto *proc = new QProcess(this);
            connect(proc, &QProcess::finished, this, [this, proc, gen, dnf, trimmed, capRepoResults, runFallbackSearch](int code, QProcess::ExitStatus status) {
                proc->deleteLater();
                if (gen != m_searchGeneration)
                    return;
                if (status == QProcess::NormalExit && code == 0) {
                    m_repoResults = capRepoResults(Parsers::parseDnfRepoquery(QString::fromUtf8(proc->readAllStandardOutput())));
                    if (m_repoResults.isEmpty()) {
                        runFallbackSearch(true);
                        return;
                    }
                    finishSearchLeg(gen);
                    return;
                }
                // Cache not populated yet: retry once without -C so fresh systems still work.
                auto *liveProc = new QProcess(this);
                connect(liveProc, &QProcess::finished, this, [this, liveProc, gen, capRepoResults, runFallbackSearch](int lCode, QProcess::ExitStatus lStatus) {
                    liveProc->deleteLater();
                    if (gen != m_searchGeneration)
                        return;
                    if (lStatus == QProcess::NormalExit && lCode == 0)
                        m_repoResults = capRepoResults(Parsers::parseDnfRepoquery(QString::fromUtf8(liveProc->readAllStandardOutput())));
                    if (m_repoResults.isEmpty()) {
                        runFallbackSearch(false);
                        return;
                    }
                    finishSearchLeg(gen);
                });
                connect(liveProc, &QProcess::errorOccurred, this, [this, liveProc, gen](QProcess::ProcessError) {
                    if (liveProc->state() == QProcess::NotRunning) {
                        liveProc->deleteLater();
                        if (gen == m_searchGeneration)
                            finishSearchLeg(gen);
                    }
                });
                liveProc->start(dnf, {"repoquery", "-q", "--available", "--latest-limit=1", "--qf",
                                      "%{name}\t%{evr}\t%{arch}\t%{repoid}\t%{summary}\t%{url}\n",
                                      "*" + trimmed + "*"});
            });
            connect(proc, &QProcess::errorOccurred, this, [this, proc, gen](QProcess::ProcessError) {
                if (proc->state() == QProcess::NotRunning) {
                    proc->deleteLater();
                    if (gen == m_searchGeneration)
                        finishSearchLeg(gen);
                }
            });
            proc->start(dnf, {"repoquery", "-C", "-q", "--available", "--latest-limit=1", "--qf",
                              "%{name}\t%{evr}\t%{arch}\t%{repoid}\t%{summary}\t%{url}\n",
                              "*" + trimmed + "*"});
        }
    }

    if (wantCopr) {
        QUrl url("https://copr.fedorainfracloud.org/api_3/project/search");
        QUrlQuery q;
        q.addQueryItem("query", trimmed);
        q.addQueryItem("limit", "20");
        url.setQuery(q);
        QNetworkReply *reply = m_network.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
            reply->deleteLater();
            if (gen != m_searchGeneration)
                return;
            if (reply->error() == QNetworkReply::NoError) {
                QString parseErr;
                m_coprResults = Parsers::parseCoprSearchJson(reply->readAll(), &parseErr);
                if (!parseErr.isEmpty() && m_sourceFilter == "copr")
                    setError(parseErr);
            } else if (m_sourceFilter == "copr") {
                setError(tr("COPR search failed: %1").arg(reply->errorString()));
            }
            finishSearchLeg(gen);
        });
    }

    if (wantFlatpak) {
        QNetworkRequest req = makeRequest(QUrl("https://flathub.org/api/v2/search"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const QByteArray body = QJsonDocument(QJsonObject{{"query", trimmed}, {"filters", QJsonArray{}}}).toJson(QJsonDocument::Compact);
        QNetworkReply *reply = m_network.post(req, body);
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen, trimmed]() {
            reply->deleteLater();
            if (gen != m_searchGeneration)
                return;
            if (reply->error() == QNetworkReply::NoError) {
                QString parseErr;
                m_flatpakResults = Parsers::parseFlathubSearchJson(reply->readAll(), Parsers::hostArch(), &parseErr);
                finishSearchLeg(gen);
                return;
            }
            // Fallback to local `flatpak search` CLI if available.
            const QString fpBin = QStandardPaths::findExecutable("flatpak");
            if (!fpBin.isEmpty()) {
                auto *proc = new QProcess(this);
                connect(proc, &QProcess::finished, this, [this, proc, gen](int code, QProcess::ExitStatus status) {
                    proc->deleteLater();
                    if (gen != m_searchGeneration)
                        return;
                    if (status == QProcess::NormalExit && code == 0)
                        m_flatpakResults = Parsers::parseFlatpakSearchOutput(QString::fromUtf8(proc->readAllStandardOutput()));
                    finishSearchLeg(gen);
                });
                proc->start(fpBin, {"search", "--columns=name,description,application,version,remotes", trimmed});
                return;
            }
            if (m_sourceFilter == "flatpak")
                setError(tr("Flathub search failed: %1").arg(reply->errorString()));
            finishSearchLeg(gen);
        });
    }

    if (wantGithub) {
        if (!directGithubRepo.isEmpty()) {
            const QUrl url("https://api.github.com/repos/" + directGithubRepo);
            QNetworkReply *reply = m_network.get(makeRequest(url, true));
            connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
                reply->deleteLater();
                if (gen != m_searchGeneration)
                    return;
                const QByteArray payload = reply->readAll();
                if (reply->error() == QNetworkReply::NoError) {
                    const QJsonObject obj = QJsonDocument::fromJson(payload).object();
                    const QString fullName = obj.value("full_name").toString();
                    if (!fullName.isEmpty()) {
                        const QString repoName = obj.value("name").toString();
                        const QString desc = obj.value("description").toString();
                        const int stars = obj.value("stargazers_count").toInt();
                        // Also fetch latest release assets so direct GitHub lookup shows installable Linux assets!
                        QNetworkReply *relReply = m_network.get(
                            makeRequest(QUrl("https://api.github.com/repos/" + fullName + "/releases/latest"), true));
                        connect(relReply, &QNetworkReply::finished, this, [=]() {
                            relReply->deleteLater();
                            if (gen != m_searchGeneration)
                                return;
                            if (relReply->error() == QNetworkReply::NoError) {
                                const auto assets = Parsers::parseGithubReleaseAssets(
                                    relReply->readAll(), fullName, repoName, desc, stars, Parsers::hostArch());
                                if (!assets.isEmpty()) {
                                    m_githubResults = assets;
                                    finishSearchLeg(gen);
                                    return;
                                }
                            }
                            SearchResult item;
                            item.source = "github";
                            item.kind = "appimage";
                            item.repository = fullName;
                            item.name = repoName;
                            item.displayName = repoName;
                            item.packageId = fullName;
                            item.id = "github:" + fullName.toLower();
                            item.description = desc;
                            item.url = obj.value("html_url").toString();
                            item.votesOrStars = stars;
                            item.maintainer = obj.value("owner").toObject().value("login").toString();
                            item.arch = Parsers::hostArch();
                            const int httpStatus = relReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                            if (relReply->error() == QNetworkReply::NoError || httpStatus == 404) {
                                item.installable = false;
                                item.unavailableReason = tr("No compatible %1 Linux release asset found on GitHub")
                                                             .arg(Parsers::hostArch());
                            }
                            m_githubResults = {item};
                            finishSearchLeg(gen);
                        });
                        return;
                    }
                } else {
                    setError(tr("GitHub lookup failed: %1").arg(reply->errorString()));
                }
                finishSearchLeg(gen);
            });
        } else {
            QUrl url("https://api.github.com/search/repositories");
            QUrlQuery q;
            q.addQueryItem("q", trimmed + " in:name,description");
            q.addQueryItem("sort", "stars");
            q.addQueryItem("per_page", "12");
            url.setQuery(q);
            QNetworkReply *reply = m_network.get(makeRequest(url, true));
            connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
                reply->deleteLater();
                if (gen != m_searchGeneration)
                    return;
                const QByteArray payload = reply->readAll();
                if (reply->error() == QNetworkReply::NoError) {
                    QString parseErr;
                    m_githubResults = Parsers::parseGithubSearchJson(payload, &parseErr);
                    if (!parseErr.isEmpty() && m_sourceFilter == "github")
                        setError(parseErr);

                    // Probe latest release for top GitHub results so we know which ones actually have Linux assets
                    // and grey out repos with no installable Linux release.
                    const int probeCount = std::min<int>(5, m_githubResults.size());
                    if (probeCount > 0) {
                        auto remaining = std::make_shared<int>(probeCount);
                        const QString arch = Parsers::hostArch();
                        for (int idx = 0; idx < probeCount; ++idx) {
                            const QString repoFull = m_githubResults[idx].repository;
                            QNetworkReply *relReply = m_network.get(
                                makeRequest(QUrl("https://api.github.com/repos/" + repoFull + "/releases/latest"), true));
                            connect(relReply, &QNetworkReply::finished, this, [this, relReply, gen, idx, arch, remaining]() {
                                relReply->deleteLater();
                                if (gen != m_searchGeneration)
                                    return;
                                if (idx < m_githubResults.size()) {
                                    const int httpStatus = relReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                                    if (relReply->error() == QNetworkReply::NoError) {
                                        const auto rel = Parsers::parseGithubReleaseJson(relReply->readAll(), arch);
                                        if (rel.valid && !rel.downloadUrl.isEmpty()) {
                                            auto &it = m_githubResults[idx];
                                            it.kind = rel.assetKind.isEmpty() ? QStringLiteral("appimage") : rel.assetKind;
                                            it.version = rel.tagName;
                                            it.downloadUrl = rel.downloadUrl;
                                            it.assetName = rel.assetName;
                                            it.sizeBytes = rel.assetSize;
                                            if (!rel.htmlUrl.isEmpty())
                                                it.url = rel.htmlUrl;
                                            it.installable = true;
                                            it.unavailableReason.clear();
                                        } else {
                                            m_githubResults[idx].installable = false;
                                            m_githubResults[idx].unavailableReason =
                                                tr("Latest GitHub release has no compatible %1 Linux package").arg(arch);
                                        }
                                    } else if (httpStatus == 404) {
                                        m_githubResults[idx].installable = false;
                                        m_githubResults[idx].unavailableReason =
                                            tr("Repository has no published GitHub Releases");
                                    }
                                    // Note: 403/429 rate-limit or network error leaves installable=true to avoid false negatives.
                                }
                                if (--(*remaining) <= 0)
                                    finishSearchLeg(gen);
                            });
                        }
                        return;
                    }
                } else if (m_sourceFilter == "github") {
                    const QJsonObject errObj = QJsonDocument::fromJson(payload).object();
                    const QString apiMsg = errObj.value("message").toString();
                    setError(tr("GitHub search failed: %1").arg(apiMsg.isEmpty() ? reply->errorString() : apiMsg));
                }
                finishSearchLeg(gen);
            });
        }
    }

    if (wantWeb) {
        QNetworkRequest req = makeRequest(QUrl("https://html.duckduckgo.com/html/"), false, true);
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        QUrlQuery form;
        form.addQueryItem("q", trimmed + " linux download appimage OR tar.gz OR deb");
        QNetworkReply *reply = m_network.post(req, form.toString(QUrl::FullyEncoded).toUtf8());
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
            reply->deleteLater();
            if (gen != m_searchGeneration)
                return;
            if (reply->error() == QNetworkReply::NoError) {
                m_webResults = Parsers::parseDuckDuckGoHtml(QString::fromUtf8(reply->readAll()), Parsers::hostArch(), 10);
            } else if (m_sourceFilter == "web") {
                setError(tr("Web search failed: %1").arg(reply->errorString()));
            }
            finishSearchLeg(gen);
        });
    }
}

void Backend::scanWebpage(const QString &url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        return;
    clearError();
    m_searching = true;
    emit searchingChanged();
    appendLog("Scanning webpage for Linux downloads: " + trimmed + "\n");
    setStatus(tr("Scanning %1 for Linux download links…").arg(QUrl(trimmed).host()));

    const int gen = m_searchGeneration;
    QNetworkReply *reply = m_network.get(makeRequest(QUrl(trimmed), false, true));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, trimmed]() {
        reply->deleteLater();
        m_searching = false;
        emit searchingChanged();
        if (gen != m_searchGeneration)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            setError(tr("Could not scan %1: %2").arg(trimmed, reply->errorString()));
            return;
        }
        const auto links = Parsers::parseWebpageLinuxDownloads(
            QString::fromUtf8(reply->readAll()), reply->url().toString(), Parsers::hostArch(), 20);
        if (links.isEmpty()) {
            setStatus(tr("No direct Linux download links found on %1. Open in browser to download manually.").arg(QUrl(trimmed).host()));
            appendLog("No direct Linux links found on " + trimmed + "\n");
            return;
        }
        m_scannedPageResults = links + m_scannedPageResults;
        rebuildSearchResults();
        setStatus(tr("Found %1 direct Linux download(s) on %2").arg(links.size()).arg(QUrl(trimmed).host()));
        appendLog(QString("Found %1 direct Linux download(s) on %2\n").arg(links.size()).arg(trimmed));
    });
}

void Backend::finishSearchLeg(int generation) {
    if (generation != m_searchGeneration)
        return;
    rebuildSearchResults();
    if (--m_pendingSearchLegs <= 0) {
        m_pendingSearchLegs = 0;
        m_searching = false;
        emit searchingChanged();
        emit searchFinished();
    }
}

void Backend::rebuildSearchResults() {
    QVector<SearchResult> combined;
    combined.reserve(m_scannedPageResults.size() + m_downloadSearchResults.size() +
                     m_repoResults.size() + m_coprResults.size() + m_aurResults.size() +
                     m_flatpakResults.size() + m_githubResults.size() + m_webResults.size());

    const bool hasDnf = !FedoraTools::findDnfBinary().isEmpty();
    const bool hasBsdtar = !QStandardPaths::findExecutable("bsdtar").isEmpty();
    const bool hasRpmbuild = !QStandardPaths::findExecutable("rpmbuild").isEmpty();

    auto annotate = [this, hasDnf, hasBsdtar, hasRpmbuild](SearchResult item) {
        item.installedByParcel = m_manifest.contains(item.id);
        if (item.source == "repo" || item.source == "copr")
            item.installedOnSystem = item.installedOnSystem || m_systemPackages.contains(item.name);
        else if (item.source == "flatpak")
            item.installedOnSystem = m_systemFlatpaks.contains(item.packageId.isEmpty() ? item.name : item.packageId);
        else
            item.installedOnSystem = item.installedByParcel;

        Parsers::evaluateAndRankSearchResult(item, m_searchQuery, hasDnf, hasBsdtar, hasRpmbuild);
        return item;
    };

    for (const auto &r : m_scannedPageResults) combined.append(annotate(r));
    for (const auto &r : m_downloadSearchResults) combined.append(annotate(r));
    for (const auto &r : m_repoResults) combined.append(annotate(r));
    for (const auto &r : m_coprResults) combined.append(annotate(r));
    for (const auto &r : m_aurResults) combined.append(annotate(r));
    for (const auto &r : m_flatpakResults) combined.append(annotate(r));
    for (const auto &r : m_githubResults) combined.append(annotate(r));
    for (const auto &r : m_webResults) combined.append(annotate(r));

    // Always list the best installable options first; non-installable options sort to the bottom.
    std::stable_sort(combined.begin(), combined.end(), [](const SearchResult &a, const SearchResult &b) {
        if (a.installable != b.installable)
            return a.installable;
        if (a.installScore != b.installScore)
            return a.installScore > b.installScore;
        return false;
    });

    m_mergedResults = combined;
    m_searchResultsCache.clear();
    m_searchResultsCache.reserve(m_mergedResults.size());
    for (const auto &item : m_mergedResults)
        m_searchResultsCache.append(item.toVariantMap());
    emit searchResultsChanged();
}

void Backend::checkUpdates(bool silent) {
    if (m_checkingUpdates)
        return;

    m_silentUpdateCheck = silent;
    if (!silent)
        clearError();
    reconcileSystemState();

    QStringList repoNames;
    QStringList flatpakIds;
    QVector<ParcelApp> githubApps;
    QVector<ParcelApp> localApps;

    for (const auto &app : m_manifest.apps()) {
        if (app.missingFromSystem)
            continue;
        if ((app.source == "repo" || app.source == "copr") &&
            app.installMode != "archive_pkg" && app.installMode != "deb_pkg" && app.installMode != "appimage_pkg") {
            repoNames.append(app.packageId.isEmpty() ? app.name : app.packageId);
        } else if (app.source == "flatpak" || app.kind == "flatpak") {
            if (!m_skipFlatpakUpdates)
                flatpakIds.append(app.packageId.isEmpty() ? app.name : app.packageId);
        } else if (app.source == "github") {
            if (!(m_skipAppImageUpdates && app.kind == "appimage"))
                githubApps.append(app);
        } else {
            if (!(m_skipAppImageUpdates && app.kind == "appimage"))
                localApps.append(app);
        }
    }

    m_pendingUpdateLegs = (repoNames.isEmpty() ? 0 : 1) +
                          (flatpakIds.isEmpty() ? 0 : 1) + githubApps.size() + localApps.size();
    if (m_pendingUpdateLegs == 0) {
        m_manifest.setLastCheckedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        m_manifest.save();
        notifyInstalledAppsChanged();
        if (!silent) {
            setStatus(m_manifest.apps().isEmpty()
                          ? tr("No Parcel-installed apps to check yet")
                          : tr("All apps are up to date"));
        }
        emit updateCheckFinished();
        return;
    }

    m_checkingUpdates = true;
    emit checkingUpdatesChanged();

    if (!repoNames.isEmpty()) {
        const QString dnf = FedoraTools::findDnfBinary();
        if (dnf.isEmpty()) {
            if (!silent)
                setError(tr("dnf is not installed; cannot check Fedora repo updates"));
            finishUpdateLeg();
        } else {
            auto *proc = new QProcess(this);
            connect(proc, &QProcess::finished, this, [this, proc, silent](int code, QProcess::ExitStatus status) {
                proc->deleteLater();
                // dnf check-upgrade returns 0 (no updates) or 100 (updates available).
                if (status == QProcess::NormalExit && (code == 0 || code == 100)) {
                    const auto updates = Parsers::parseDnfCheckUpgrade(QString::fromUtf8(proc->readAllStandardOutput()));
                    for (auto &app : m_manifest.apps()) {
                        if ((app.source != "repo" && app.source != "copr") || app.missingFromSystem ||
                            app.installMode == "archive_pkg" || app.installMode == "deb_pkg" || app.installMode == "appimage_pkg") {
                            continue;
                        }
                        const QString pkgKey = app.packageId.isEmpty() ? app.name : app.packageId;
                        if (updates.contains(pkgKey)) {
                            app.latestVersion = updates.value(pkgKey);
                            app.updateAvailable = !app.versionLocked &&
                                                  Parsers::compareVersions(app.installedVersion, app.latestVersion) < 0;
                            app.updateNote = app.versionLocked
                                                 ? tr("Version locked (%1 available)").arg(app.latestVersion)
                                                 : (app.updateAvailable ? tr("Update available: %1").arg(app.latestVersion) : tr("Up to date"));
                        } else {
                            app.latestVersion = app.installedVersion;
                            app.updateAvailable = false;
                            app.updateNote = app.versionLocked ? tr("Version locked") : tr("Up to date");
                        }
                    }
                } else if (!silent) {
                    const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                    setError(err.isEmpty() ? tr("dnf check-upgrade failed with exit code %1").arg(code) : err);
                }
                finishUpdateLeg();
            });
            QStringList cuArgs = {"check-upgrade", "-q"};
            if (silent)
                cuArgs.prepend("-C");
            proc->start(dnf, cuArgs);
        }
    }

    if (!flatpakIds.isEmpty()) {
        const QString flatpak = QStandardPaths::findExecutable("flatpak");
        if (flatpak.isEmpty()) {
            finishUpdateLeg();
        } else {
            auto *proc = new QProcess(this);
            connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
                proc->deleteLater();
                if (status == QProcess::NormalExit && code == 0) {
                    const auto updates = Parsers::parseFlatpakUpdatesOutput(QString::fromUtf8(proc->readAllStandardOutput()));
                    for (auto &app : m_manifest.apps()) {
                        if (app.source != "flatpak" && app.kind != "flatpak")
                            continue;
                        const QString fpId = app.packageId.isEmpty() ? app.name : app.packageId;
                        if (updates.contains(fpId)) {
                            app.latestVersion = updates.value(fpId);
                            app.updateAvailable = true;
                            app.updateSourceLabel = QStringLiteral("Flathub");
                            app.updateNote = tr("Update available: %1").arg(app.latestVersion);
                        } else {
                            app.latestVersion = app.installedVersion;
                            app.updateAvailable = false;
                            app.updateSourceLabel = QStringLiteral("Flathub");
                            app.updateNote = tr("Up to date (Flathub)");
                        }
                    }
                }
                finishUpdateLeg();
            });
            proc->start(flatpak, {"remote-ls", "--updates", "--columns=application,version"});
        }
    }

    for (const auto &ghApp : githubApps) {
        const QString appId = ghApp.id;
        const QString repo = ghApp.githubRepo.isEmpty() ? ghApp.repository : ghApp.githubRepo;
        const QUrl url("https://api.github.com/repos/" + repo + "/releases/latest");
        QNetworkReply *reply = m_network.get(makeRequest(url, true));
        connect(reply, &QNetworkReply::finished, this, [this, reply, appId, repo, silent]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const auto info = Parsers::parseGithubReleaseJson(reply->readAll());
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId)
                        continue;
                    if (!info.tagName.isEmpty()) {
                        app.latestVersion = info.tagName;
                        app.updateAvailable = Parsers::compareVersions(app.installedVersion, app.latestVersion) < 0;
                        app.updateUrl = app.updateAvailable ? info.downloadUrl : QString();
                        app.updateSourceLabel = QString("GitHub (%1)").arg(repo);
                        app.updateNote = app.updateAvailable
                                             ? tr("Update available: %1 (GitHub)").arg(info.tagName)
                                             : tr("Up to date (GitHub)");
                    }
                }
            } else if (!silent) {
                setError(tr("GitHub update check failed: %1").arg(reply->errorString()));
            }
            finishUpdateLeg();
        });
    }

    for (const auto &locApp : localApps) {
        checkOnlineUpdateForApp(locApp.id, true);
    }
}

void Backend::checkSingleAppUpdate(const QString &id) {
    if (!m_manifest.contains(id))
        return;
    checkOnlineUpdateForApp(id, false);
}

bool Backend::setOnlineSource(const QString &id, const QString &rawInput) {
    const auto parsed = Parsers::parseManualOnlineSource(rawInput);
    if (!parsed.valid) {
        setError(parsed.error);
        return false;
    }

    bool updated = false;
    for (auto &app : m_manifest.apps()) {
        if (app.id != id)
            continue;
        app.githubRepo = parsed.githubRepo;
        app.aurPkgbase = parsed.aurPkgbase;
        app.updateFeedUrl = parsed.updateFeedUrl;
        app.updateSourceLabel = parsed.sourceLabel;
        app.updateUrl.clear();
        app.updateNote = parsed.cleared ? tr("Auto-detecting online source…") : tr("Checking online source…");
        updated = true;
        break;
    }
    if (!updated)
        return false;

    m_manifest.save();
    notifyInstalledAppsChanged();
    checkSingleAppUpdate(id);
    return true;
}

void Backend::checkOnlineUpdateForApp(const QString &appId, bool partOfBatch) {
    auto finish = [this, appId, partOfBatch]() {
        m_manifest.save();
        notifyInstalledAppsChanged();
        if (partOfBatch) {
            finishUpdateLeg();
        } else {
            const auto found = m_manifest.find(appId);
            if (found.has_value() && found->updateAvailable) {
                const QString msg = tr("Newer version of %1 available: %2 (installed: %3)")
                                        .arg(found->displayName, found->latestVersion, found->installedVersion);
                showToast(msg, true, true, tr("Parcel: Update Available"));
            }
        }
    };

    auto foundOpt = m_manifest.find(appId);
    if (!foundOpt.has_value()) {
        finish();
        return;
    }

    // Enrich metadata from installed directory (/opt/<slug> or ~/.local/opt/<slug>) if missing.
    for (auto &app : m_manifest.apps()) {
        if (app.id != appId)
            continue;
        if (!app.url.isEmpty() && app.githubRepo.isEmpty())
            app.githubRepo = Parsers::parseGithubRepoReference(app.url);

        if (app.updateFeedUrl.isEmpty() || app.githubRepo.isEmpty() || app.url.isEmpty()) {
            const QString slug = Parsers::sanitizeSlug(app.name);
            QStringList dirs;
            if (!app.binaryPath.isEmpty() && QFileInfo(app.binaryPath).isDir())
                dirs.append(app.binaryPath);
            dirs << (QDir::homePath() + "/.local/opt/" + slug) << ("/opt/" + slug);
            for (const QString &d : dirs) {
                if (!QDir(d).exists())
                    continue;
                const auto hints = PackageInspector::inspectInstalledDirMetadata(d);
                if (!hints.updateFeedUrl.isEmpty() && app.updateFeedUrl.isEmpty()) app.updateFeedUrl = hints.updateFeedUrl;
                if (!hints.githubRepo.isEmpty() && app.githubRepo.isEmpty()) app.githubRepo = hints.githubRepo;
                if (!hints.homepageUrl.isEmpty() && app.url.isEmpty()) app.url = hints.homepageUrl;
                break;
            }
        }
        break;
    }

    const ParcelApp app = m_manifest.find(appId).value();
    const QString pref = preferredKindForApp(app);

    if (!app.updateFeedUrl.isEmpty()) {
        checkUpdateFeedForApp(appId, app.updateFeedUrl, pref, [this, appId, finish](bool ok) {
            if (ok) {
                finish();
                return;
            }
            autoDiscoverOnlineSourceForApp(appId, finish);
        });
        return;
    }

    if (!app.githubRepo.isEmpty()) {
        checkGithubReleaseForApp(appId, app.githubRepo, pref, [this, appId, finish](bool ok) {
            if (ok) {
                finish();
                return;
            }
            autoDiscoverOnlineSourceForApp(appId, finish);
        });
        return;
    }

    if (!app.aurPkgbase.isEmpty()) {
        checkAurForLocalApp(appId, app.aurPkgbase, [this, appId, finish](bool ok) {
            if (ok) {
                finish();
                return;
            }
            autoDiscoverOnlineSourceForApp(appId, finish);
        });
        return;
    }

    autoDiscoverOnlineSourceForApp(appId, finish);
}

void Backend::checkUpdateFeedForApp(const QString &appId, const QString &feedUrl, const QString &preferKind,
                                    const std::function<void(bool)> &onDone) {
    const QUrl parsed(feedUrl);
    QString targetUrl = feedUrl;
    if (!parsed.path().endsWith(".yml", Qt::CaseInsensitive) &&
        !parsed.path().endsWith(".yaml", Qt::CaseInsensitive) &&
        !parsed.path().endsWith(".json", Qt::CaseInsensitive)) {
        const QString fname = QFileInfo(parsed.path()).fileName();
        if (Parsers::classifyFilename(fname).isEmpty()) {
            const QString base = feedUrl.endsWith('/') ? feedUrl : (feedUrl + "/");
            targetUrl = base + (Parsers::hostArch() == "aarch64" ? "latest-linux-arm64.yml" : "latest-linux.yml");
        }
    }

    QNetworkReply *reply = m_network.get(makeRequest(QUrl(targetUrl)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, feedUrl, preferKind, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QString ctype = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
            const QString body = QString::fromUtf8(reply->readAll());
            if (ctype.contains("text/html") || body.trimmed().startsWith("<!doctype html", Qt::CaseInsensitive) ||
                body.trimmed().startsWith("<html", Qt::CaseInsensitive)) {
                checkWebpageForApp(appId, feedUrl, preferKind, onDone);
                return;
            }
            const auto info = Parsers::parseElectronUpdateManifest(body, reply->url().toString(), Parsers::hostArch(), preferKind);
            if (info.valid) {
                const QString lbl = QString("Update feed (%1)").arg(QUrl(feedUrl).host());
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId) continue;
                    app.latestVersion = info.version;
                    app.updateAvailable = !app.installedVersion.isEmpty() && Parsers::compareVersions(app.installedVersion, info.version) < 0;
                    app.updateUrl = app.updateAvailable ? info.downloadUrl : QString();
                    app.updateSourceLabel = lbl;
                    app.updateNote = app.updateAvailable
                                         ? tr("Update available: %1 (%2)").arg(info.version, lbl)
                                         : tr("Up to date (%1)").arg(lbl);
                }
                onDone(true);
                return;
            }
        }
        onDone(false);
    });
}

void Backend::checkGithubReleaseForApp(const QString &appId, const QString &repo, const QString &preferKind,
                                       const std::function<void(bool)> &onDone) {
    QNetworkReply *reply = m_network.get(makeRequest(QUrl("https://api.github.com/repos/" + repo + "/releases/latest"), true));
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, repo, preferKind, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const auto rel = Parsers::parseGithubReleaseJson(reply->readAll(), Parsers::hostArch(), preferKind);
            if (!rel.tagName.isEmpty()) {
                const QString latest = cleanShortVersion(rel.tagName);
                const QString lbl = QString("GitHub (%1)").arg(repo);
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId) continue;
                    app.githubRepo = repo;
                    app.latestVersion = latest;
                    app.updateAvailable = !app.installedVersion.isEmpty() && Parsers::compareVersions(app.installedVersion, latest) < 0;
                    app.updateUrl = app.updateAvailable ? rel.downloadUrl : QString();
                    app.updateSourceLabel = lbl;
                    app.updateNote = app.updateAvailable
                                         ? tr("Update available: %1 (%2)").arg(latest, lbl)
                                         : tr("Up to date (%1)").arg(lbl);
                }
                onDone(true);
                return;
            }
        }
        onDone(false);
    });
}

void Backend::checkAurForLocalApp(const QString &appId, const QString &pkgbase, const std::function<void(bool)> &onDone) {
    QNetworkReply *reply = m_network.get(makeRequest(QUrl("https://aur.archlinux.org/rpc/v5/info/" + QString::fromUtf8(QUrl::toPercentEncoding(pkgbase)))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, pkgbase, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const auto versions = Parsers::parseAurInfoVersions(reply->readAll());
            if (versions.contains(pkgbase)) {
                const QString latest = cleanShortVersion(versions.value(pkgbase));
                const QString lbl = QString("AUR (%1)").arg(pkgbase);
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId) continue;
                    app.aurPkgbase = pkgbase;
                    app.latestVersion = latest;
                    app.updateAvailable = !app.installedVersion.isEmpty() && Parsers::compareVersions(app.installedVersion, latest) < 0;
                    app.updateSourceLabel = lbl;
                    app.updateNote = app.updateAvailable
                                         ? tr("Update available: %1 (%2)").arg(latest, lbl)
                                         : tr("Up to date (%1)").arg(lbl);
                }
                onDone(true);
                return;
            }
        }
        onDone(false);
    });
}

void Backend::checkWebpageForApp(const QString &appId, const QString &pageUrl, const QString &preferKind,
                                 const std::function<void(bool)> &onDone) {
    QNetworkReply *reply = m_network.get(makeRequest(QUrl(pageUrl), false, true));
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, pageUrl, preferKind, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const auto links = Parsers::parseWebpageLinuxDownloads(
                QString::fromUtf8(reply->readAll()), reply->url().toString(), Parsers::hostArch());
            if (!links.isEmpty()) {
                const SearchResult *best = &links.first();
                if (!preferKind.isEmpty()) {
                    for (const auto &l : links) {
                        if (l.kind == preferKind) {
                            best = &l;
                            break;
                        }
                    }
                }
                const QString lbl = QString("Web (%1)").arg(QUrl(pageUrl).host());
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId) continue;
                    if (!best->version.isEmpty()) {
                        app.latestVersion = best->version;
                        app.updateAvailable = !app.installedVersion.isEmpty() && Parsers::compareVersions(app.installedVersion, best->version) < 0;
                        app.updateUrl = app.updateAvailable ? best->downloadUrl : QString();
                        app.updateSourceLabel = lbl;
                        app.updateNote = app.updateAvailable
                                             ? tr("Update available: %1 (%2)").arg(best->version, lbl)
                                             : tr("Up to date (%1)").arg(lbl);
                    } else {
                        app.updateUrl = best->downloadUrl;
                        app.updateSourceLabel = lbl;
                        app.updateNote = tr("Direct link found (%1)").arg(lbl);
                    }
                }
                onDone(true);
                return;
            }
        }
        onDone(false);
    });
}

void Backend::autoDiscoverOnlineSourceForApp(const QString &appId, const std::function<void()> &onDone) {
    const auto foundOpt = m_manifest.find(appId);
    if (!foundOpt.has_value()) {
        onDone();
        return;
    }
    const ParcelApp app = *foundOpt;
    const QString slug = Parsers::sanitizeSlug(app.name);
    const QString pref = preferredKindForApp(app);

    auto markNone = [this, appId, onDone]() {
        for (auto &a : m_manifest.apps()) {
            if (a.id != appId) continue;
            a.updateAvailable = false;
            a.updateNote = tr("No online source found (set source URL to track)");
        }
        onDone();
    };

    if (slug.size() < 3) {
        if (!app.url.isEmpty())
            checkWebpageForApp(appId, app.url, pref, [markNone, onDone](bool ok) { ok ? onDone() : markNone(); });
        else
            markNone();
        return;
    }

    QUrl ghSearch("https://api.github.com/search/repositories");
    QUrlQuery q;
    q.addQueryItem("q", slug + " in:name");
    q.addQueryItem("sort", "stars");
    q.addQueryItem("per_page", "5");
    ghSearch.setQuery(q);

    QNetworkReply *reply = m_network.get(makeRequest(ghSearch, true));
    connect(reply, &QNetworkReply::finished, this, [this, reply, appId, slug, pref, url = app.url, markNone, onDone]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const auto repos = Parsers::parseGithubSearchJson(reply->readAll());
            QString compact = slug;
            compact.remove('-');
            for (const auto &r : repos) {
                const QString rn = r.name.toLower();
                if (rn == slug || rn == compact) {
                    checkGithubReleaseForApp(appId, r.repository, pref, [this, appId, url, pref, markNone, onDone](bool ok) {
                        if (ok) {
                            onDone();
                        } else if (!url.isEmpty()) {
                            checkWebpageForApp(appId, url, pref, [markNone, onDone](bool pageOk) { pageOk ? onDone() : markNone(); });
                        } else {
                            markNone();
                        }
                    });
                    return;
                }
            }
        }
        if (!url.isEmpty()) {
            checkWebpageForApp(appId, url, pref, [markNone, onDone](bool pageOk) { pageOk ? onDone() : markNone(); });
        } else {
            markNone();
        }
    });
}

void Backend::finishUpdateLeg() {
    if (--m_pendingUpdateLegs > 0)
        return;

    m_pendingUpdateLegs = 0;
    m_checkingUpdates = false;
    m_manifest.setLastCheckedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_manifest.save();
    emit checkingUpdatesChanged();
    notifyInstalledAppsChanged();

    const int updates = m_manifest.updateCount();
    if (updates > 0) {
        QStringList names;
        for (const auto &a : m_manifest.apps()) {
            if (a.updateAvailable && !a.missingFromSystem) {
                names.append(QString("%1 (%2)").arg(a.displayName, a.latestVersion));
                if (names.size() >= 4)
                    break;
            }
        }
        const QString extra = updates > 4 ? tr(" +%1 more").arg(updates - 4) : QString();
        const QString msg = tr("%n updates available", "", updates) + ": " + names.join(", ") + extra;
        setStatus(tr("%n updates available", "", updates));
        showToast(msg, true, true, tr("Parcel: %1 App Update(s) Available").arg(updates));
    } else if (!m_silentUpdateCheck) {
        setStatus(tr("All apps are up to date"));
    }
    emit updateCheckFinished();
}

void Backend::installApp(const QVariantMap &item) {
    QString kind = item.value("kind").toString();
    const QString localFile = item.value("filePath", item.value("localPath")).toString();
    if (kind.isEmpty() && !localFile.isEmpty())
        kind = Parsers::parseLocalPackageFile(localFile).kind;

    QString defaultMode = QStringLiteral("default");
    if (kind == "archive") defaultMode = QStringLiteral("archive_local");
    else if (kind == "deb") defaultMode = QStringLiteral("deb_local");
    else if (kind == "rpm") defaultMode = QStringLiteral("rpm_local");
    else if (kind == "appimage") defaultMode = QStringLiteral("appimage_local");
    else if (kind == "flatpak" || kind == "flatpakref") defaultMode = QStringLiteral("flatpak_user");

    installAppWithOptions(item, defaultMode, m_defaultAddToMenu, QStringLiteral("Auto (Recommended)"));
}

void Backend::installAppWithOptions(const QVariantMap &item,
                                    const QString &installMode,
                                    bool addToMenu,
                                    const QString &menuCategory) {
    clearError();
    if (!item.value("installable", true).toBool()) {
        const QString reason = item.value("unavailableReason").toString();
        setError(reason.isEmpty() ? tr("This option cannot be installed on this system.") : reason);
        return;
    }
    const QString localFile = item.value("filePath", item.value("localPath")).toString();
    PendingOp op;
    op.type = PendingOp::Install;
    op.id = item.value("id").toString();
    op.name = item.value("name").toString();
    op.displayName = item.value("displayName", op.name).toString();
    if (op.displayName.isEmpty())
        op.displayName = op.name;
    op.source = item.value("source").toString();
    op.kind = item.value("kind").toString();
    op.installMode = installMode.isEmpty() ? QStringLiteral("default") : installMode;
    op.packageId = item.value("packageId", op.name).toString();
    op.repository = item.value("repository").toString();
    op.description = item.value("description").toString();
    op.url = item.value("url").toString();
    op.downloadUrl = item.value("downloadUrl").toString();
    op.githubRepo = item.value("githubRepo").toString();
    if (op.githubRepo.isEmpty() && op.source == "github" && op.repository.contains('/'))
        op.githubRepo = op.repository;
    op.aurPkgbase = item.value("aurPkgbase").toString();
    op.updateFeedUrl = item.value("updateFeedUrl").toString();
    op.updateSourceLabel = item.value("updateSourceLabel").toString();
    op.version = item.value("version").toString();
    op.localPath = localFile;
    op.origLocalPath = localFile;
    op.addToMenu = addToMenu;
    op.menuCategory = menuCategory.isEmpty() ? QStringLiteral("Auto (Recommended)") : menuCategory;

    if (!localFile.isEmpty()) {
        const auto parsed = Parsers::parseLocalPackageFile(localFile);
        if (!parsed.valid) {
            setError(tr("Unsupported package file: %1").arg(QFileInfo(localFile).fileName()));
            return;
        }
        const auto csum = PackageInspector::verifyFileSha256(localFile);
        if (csum.mismatch) {
            setError(tr("Aborted: %1").arg(csum.summary));
            appendLog("ERROR: " + csum.summary + "\n");
            return;
        }
        if (csum.verified)
            appendLog(csum.summary + " (" + csum.actualSha256.left(16) + "…)\n");
        if (op.id.isEmpty()) op.id = parsed.id;
        if (op.name.isEmpty()) op.name = parsed.name;
        if (op.displayName.isEmpty()) op.displayName = parsed.displayName;
        if (op.kind.isEmpty()) op.kind = parsed.kind;
        if (op.version.isEmpty()) op.version = parsed.version;
        if (op.description.isEmpty()) op.description = tr("Installed from %1").arg(parsed.fileName);
        if (op.kind == "rpm" && op.installMode != "rpm_local") {
            op.source = "local-pkg";
            op.repository = "local-rpm";
        } else if (op.kind == "pkg") {
            op.source = "local-pkg";
            op.repository = "local";
        } else if (op.kind == "flatpakref") {
            op.source = "flatpak";
            op.repository = "flathub";
        } else {
            op.source = "local";
            op.repository = op.kind;
        }
        if (m_manifest.contains(op.id))
            op.type = PendingOp::Update;
    }

    if (op.kind.isEmpty())
        op.kind = op.source;

    if (op.source == "copr") {
        op.coprProject = item.value("repository").toString();
        if (op.coprProject.startsWith("copr:"))
            op.coprProject = op.coprProject.mid(5);
    }

    if (op.kind == "webpage") {
        if (!op.url.isEmpty())
            scanWebpage(op.url);
        return;
    }

    if (op.id.isEmpty() || op.name.isEmpty()) {
        setError(tr("Invalid package selection"));
        return;
    }

    if ((op.source == "repo" || op.source == "copr" || op.source == "local-pkg") &&
        FedoraTools::findDnfBinary().isEmpty()) {
        setError(tr("dnf is not installed on this system"));
        return;
    }

    op.needsSudo = (op.source == "repo" || op.source == "copr" || op.source == "local-pkg" ||
                    op.installMode == "archive_pkg" || op.installMode == "deb_pkg" ||
                    op.installMode == "rpm_pkg" || op.installMode == "appimage_pkg" ||
                    op.installMode == "flatpak_system" ||
                    ((op.source == "flatpak" || op.kind == "flatpak" || op.kind == "flatpakref") && !flatpakAvailable()));

    enqueueOperation(op);
}

void Backend::updateApp(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;

    PendingOp op;
    op.type = PendingOp::Update;
    op.id = app.id;
    op.name = app.name;
    op.displayName = app.displayName;
    op.source = app.source;
    op.kind = app.kind;
    op.installMode = app.installMode.isEmpty() ? QStringLiteral("default") : app.installMode;
    op.packageId = app.packageId.isEmpty() ? app.name : app.packageId;
    op.repository = app.repository;
    op.description = app.description;
    op.url = app.url;
    op.downloadUrl = app.updateUrl;
    op.githubRepo = app.githubRepo;
    op.aurPkgbase = app.aurPkgbase;
    op.coprProject = app.coprProject;
    op.updateFeedUrl = app.updateFeedUrl;
    op.updateSourceLabel = app.updateSourceLabel;
    op.version = app.latestVersion;
    op.addToMenu = app.inMenu;
    op.menuCategory = app.menuCategory.isEmpty() ? QStringLiteral("Auto (Recommended)") : app.menuCategory;

    if ((op.source == "local" || op.source == "web") && op.downloadUrl.isEmpty() && op.githubRepo.isEmpty()) {
        setError(tr("No automatic download URL for %1. Click 'Set Online Source…' first.").arg(app.displayName));
        return;
    }

    op.needsSudo = (op.source == "repo" || op.source == "copr" ||
                    op.installMode == "archive_pkg" || op.installMode == "deb_pkg" ||
                    op.installMode == "appimage_pkg" || op.installMode == "flatpak_system");
    enqueueOperation(op);
}

void Backend::updateAll() {
    clearError();
    int queued = 0;
    for (const auto &app : m_manifest.apps()) {
        if (!app.updateAvailable || app.missingFromSystem || app.versionLocked)
            continue;
        if (m_skipFlatpakUpdates && (app.source == "flatpak" || app.kind == "flatpak"))
            continue;
        if (m_skipAppImageUpdates && app.kind == "appimage")
            continue;
        updateApp(app.id);
        ++queued;
    }
    if (queued == 0)
        setStatus(tr("All apps are up to date"));
}

QString Backend::describeUninstall(const QString &id) const {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return {};
    const ParcelApp &app = *found;
    if (app.missingFromSystem)
        return tr("Remove %1 from Parcel's list? It is no longer installed on the system.").arg(app.displayName);

    if (app.source == "flatpak" || app.kind == "flatpak" || app.kind == "flatpakref") {
        const QString fpId = app.packageId.isEmpty() ? app.name : app.packageId;
        return app.installMode == "flatpak_system"
                   ? tr("Uninstall system-wide Flatpak '%1' via flatpak uninstall --system.").arg(fpId)
                   : tr("Uninstall user Flatpak '%1' via flatpak uninstall --user.").arg(fpId);
    }
    if (app.installMode == "archive_pkg" || app.installMode == "deb_pkg" ||
        app.installMode == "rpm_pkg" || app.installMode == "appimage_pkg") {
        return tr("Remove native Fedora RPM package '%1' and unused dependencies via dnf remove.").arg(app.packageId.isEmpty() ? app.name : app.packageId);
    }
    if (app.installMode == "archive_local" || app.installMode == "deb_local" || app.installMode == "rpm_local" ||
        (app.binaryPath.contains("/.local/opt/"))) {
        return tr("Delete local installation directory (%1), CLI symlinks in ~/.local/bin, user icons, and launcher entry.")
            .arg(app.binaryPath.isEmpty() ? (QDir::homePath() + "/.local/opt/" + app.name) : app.binaryPath);
    }
    if (app.kind == "appimage" || app.source == "github" || app.source == "local") {
        return tr("Remove the installed AppImage, command symlink in ~/.local/bin, extracted icon, and launcher entry for %1.")
            .arg(app.displayName);
    }
    return tr("Remove Fedora RPM package '%1' and unused dependencies via dnf remove.").arg(app.packageId.isEmpty() ? app.name : app.packageId);
}

void Backend::forgetApp(const QString &id) {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const QString name = found->displayName;
    m_manifest.remove(id);
    m_manifest.save();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    setStatus(tr("Removed %1 from Parcel's list").arg(name));
}

void Backend::addOrUpdateMenuEntry(const QString &id, const QString &category) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    ParcelApp app = *found;

    QString execCmd;
    if (!app.binaryPath.isEmpty() && QFileInfo(app.binaryPath).isFile())
        execCmd = QString("\"%1\" %U").arg(app.binaryPath);
    else if (!app.symlinkPath.isEmpty() && QFileInfo::exists(app.symlinkPath))
        execCmd = QString("\"%1\" %U").arg(app.symlinkPath);

    const auto res = MenuManager::ensureMenuEntry(
        app.displayName,
        Parsers::sanitizeSlug(app.name),
        category.isEmpty() ? QStringLiteral("Auto (Recommended)") : category,
        app.kind,
        app.packageId.isEmpty() ? app.name : app.packageId,
        app.description,
        execCmd,
        {},
        app.desktopPath);

    if (!res.ok) {
        setError(tr("Could not update launcher entry: %1").arg(res.error));
        return;
    }

    for (const QString &dup : res.removedDuplicates)
        appendLog("Auto-removed duplicate launcher entry: " + dup + "\n");

    app.inMenu = true;
    app.menuCategory = res.category;
    app.desktopPath = res.desktopPath;
    m_manifest.upsert(app);
    m_manifest.save();
    scanDuplicateMenuEntries();
    notifyInstalledAppsChanged();
    const QString msg = res.removedDuplicates.isEmpty()
                            ? tr("Added %1 to app launcher under %2").arg(app.displayName, res.category)
                            : tr("Updated %1 launcher (%2) and removed %n duplicate(s)", "", res.removedDuplicates.size())
                                  .arg(app.displayName, res.category);
    setStatus(msg);
    showToast(msg, false, true, tr("Parcel: Launcher Updated"));
}

void Backend::removeMenuEntry(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value() || found->desktopPath.isEmpty())
        return;
    if (MenuManager::removeMenuEntry(found->desktopPath)) {
        ParcelApp app = *found;
        app.inMenu = false;
        app.desktopPath.clear();
        m_manifest.upsert(app);
        m_manifest.save();
        scanDuplicateMenuEntries();
        notifyInstalledAppsChanged();
        setStatus(tr("Removed launcher entry for %1").arg(app.displayName));
    } else {
        setError(tr("Only user-level launcher entries in ~/.local/share/applications can be removed here."));
    }
}

bool Backend::canRemoveMenuEntry(const QString &id) const {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return false;
    return MenuManager::isUserDesktopEntry(found->desktopPath);
}

void Backend::scanDuplicateMenuEntries() {
    QVariantList list;
    for (const auto &entry : MenuManager::scanDuplicateAndBrokenEntries())
        list.append(entry.toVariantMap());
    m_duplicateMenuEntries = list;
    emit duplicateMenuEntriesChanged();
}

bool Backend::removeSingleMenuEntry(const QString &desktopPath) {
    clearError();
    if (!MenuManager::removeMenuEntry(desktopPath)) {
        setError(tr("Could not remove launcher entry %1").arg(QFileInfo(desktopPath).fileName()));
        return false;
    }
    appendLog("Removed duplicate/broken launcher entry: " + desktopPath + "\n");
    refreshMenuStatuses();
    notifyInstalledAppsChanged();
    const QString msg = tr("Removed launcher entry %1").arg(QFileInfo(desktopPath).fileName());
    setStatus(msg);
    showToast(msg, false, false);
    return true;
}

int Backend::removeAllDuplicateMenuEntries() {
    clearError();
    const auto entries = MenuManager::scanDuplicateAndBrokenEntries();
    int removed = 0;
    for (const auto &entry : entries) {
        if (MenuManager::removeMenuEntry(entry.path, {}, false)) {
            appendLog(QString("Removed launcher entry (%1): %2\n").arg(entry.reason, entry.path));
            ++removed;
        }
    }
    if (removed > 0)
        MenuManager::refreshDesktopCaches();
    refreshMenuStatuses();
    notifyInstalledAppsChanged();
    const QString msg = removed > 0
                            ? tr("Removed %n duplicate/broken launcher entries", "", removed)
                            : tr("No duplicate launcher entries found");
    setStatus(msg);
    showToast(msg, false, false);
    return removed;
}

int Backend::removeDuplicateMenuEntriesForApp(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return 0;
    const ParcelApp &app = *found;
    const auto fields = app.desktopPath.isEmpty() ? QHash<QString, QString>{} : MenuManager::parseDesktopFile(app.desktopPath);
    const QString wmClass = fields.value("StartupWMClass");
    const QStringList removed = MenuManager::deduplicateUserEntries(
        app.desktopPath, app.displayName, Parsers::sanitizeSlug(app.name), wmClass);
    for (const QString &p : removed)
        appendLog("Removed duplicate launcher entry: " + p + "\n");
    refreshMenuStatuses();
    notifyInstalledAppsChanged();
    const QString msg = removed.isEmpty()
                            ? tr("No duplicate launcher entries found for %1").arg(app.displayName)
                            : tr("Removed %n duplicate launcher entries for %1", "", removed.size()).arg(app.displayName);
    setStatus(msg);
    showToast(msg, false, false);
    return removed.size();
}

bool Backend::toggleWaylandFlags(const QString &id, bool enabled) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return false;
    ParcelApp app = *found;
    if (app.desktopPath.isEmpty() || !QFileInfo::exists(app.desktopPath)) {
        setError(tr("Add %1 to the app launcher first before toggling Wayland flags.").arg(app.displayName));
        return false;
    }

    const auto res = MenuManager::setWaylandFlag(app.desktopPath, enabled);
    if (!res.ok) {
        setError(res.error);
        return false;
    }
    app.desktopPath = res.desktopPath;
    app.waylandForced = enabled;
    app.inMenu = true;
    m_manifest.upsert(app);
    m_manifest.save();
    scanDuplicateMenuEntries();
    notifyInstalledAppsChanged();

    const QString msg = enabled
                            ? tr("Enabled native Wayland (--ozone-platform-hint=auto) for %1").arg(app.displayName)
                            : tr("Disabled forced Wayland flag for %1").arg(app.displayName);
    appendLog(msg + " (" + app.desktopPath + ")\n");
    setStatus(msg);
    showToast(msg, false, false);
    return true;
}

QString Backend::readAppPkgbuild(const QString &id) const {
    const auto found = m_manifest.find(id);
    if (!found.has_value() || found->pkgbuildPath.isEmpty())
        return {};
    QFile f(QDir(found->pkgbuildPath).filePath("PKGBUILD"));
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readAll());
}

bool Backend::saveAppPkgbuild(const QString &id, const QString &contents) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value() || found->pkgbuildPath.isEmpty()) {
        setError(tr("No PKGBUILD directory tracked for this app."));
        return false;
    }
    const QString pbPath = QDir(found->pkgbuildPath).filePath("PKGBUILD");
    QSaveFile f(pbPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        f.write(contents.toUtf8()) < 0 || !f.commit()) {
        setError(tr("Could not save %1").arg(pbPath));
        return false;
    }
    appendLog("Updated PKGBUILD: " + pbPath + "\n");
    setStatus(tr("Saved PKGBUILD changes"));
    return true;
}

QVariantMap Backend::lintAppPackage(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return {{"ok", false}, {"errors", QStringList{tr("App not found.")}}};

    if (!found->specPath.isEmpty()) {
        const QFileInfoList specs = QDir(found->specPath).entryInfoList({"*.spec"}, QDir::Files);
        const QString spPath = specs.isEmpty() ? QString() : specs.first().absoluteFilePath();
        const QFileInfoList built = QDir(found->specPath + "/RPMS").entryInfoList({"*.rpm"}, QDir::Files, QDir::Time);
        const QString rpmPath = built.isEmpty() ? QString() : built.first().absoluteFilePath();
        const auto rep = PackageInspector::lintRpmPackage(spPath, rpmPath);
        appendLog(QString("\n=== RPM Lint report for %1 (%2 errors, %3 warnings) ===\n")
                      .arg(found->displayName).arg(rep.errors.size()).arg(rep.warnings.size()));
        if (!rep.rawOutput.isEmpty())
            appendLog(rep.rawOutput + "\n");
        return rep.toVariantMap();
    }

    if (found->pkgbuildPath.isEmpty())
        return {{"ok", false}, {"errors", QStringList{tr("No RPM .spec directory tracked for this app.")}}};
    const QString pbPath = QDir(found->pkgbuildPath).filePath("PKGBUILD");
    const QFileInfoList built = QDir(found->pkgbuildPath).entryInfoList({"*.pkg.tar.*"}, QDir::Files, QDir::Time);
    const QString pkgPath = built.isEmpty() ? QString() : built.first().absoluteFilePath();
    const auto rep = PackageInspector::lintArchPackage(pbPath, pkgPath);
    appendLog(QString("\n=== Lint report for %1 (%2 errors, %3 warnings) ===\n")
                  .arg(found->displayName).arg(rep.errors.size()).arg(rep.warnings.size()));
    if (!rep.rawOutput.isEmpty())
        appendLog(rep.rawOutput + "\n");
    return rep.toVariantMap();
}

QString Backend::previewPkgbuildForItem(const QVariantMap &item,
                                        const QString &installMode,
                                        const QString &menuCategory) const {
    return previewSpecForItem(item, installMode, menuCategory);
}

void Backend::rollbackApp(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;
    if (app.previousPkgPath.isEmpty() || !QFileInfo::exists(app.previousPkgPath)) {
        setError(tr("No saved rollback package found for %1.").arg(app.displayName));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Update;
    op.id = app.id;
    op.name = app.packageId.isEmpty() ? app.name : app.packageId;
    op.displayName = app.displayName;
    op.packageId = op.name;
    op.source = QStringLiteral("local-pkg");
    op.kind = app.kind;
    op.installMode = app.installMode;
    op.repository = app.repository;
    op.description = app.description;
    op.url = app.url;
    op.downloadUrl = app.downloadUrl;
    op.githubRepo = app.githubRepo;
    op.updateFeedUrl = app.updateFeedUrl;
    op.version = app.previousVersion;
    op.localPath = app.previousPkgPath;
    op.pkgbuildPath = app.pkgbuildPath;
    op.specPath = app.specPath;
    op.needsSudo = true;

    appendLog(QString("Rolling back %1 to %2 (%3)\n").arg(app.displayName, app.previousVersion, app.previousPkgPath));
    enqueueOperation(op);
}

QVariantMap Backend::inspectDroppedFile(const QString &filePathOrUrl) {
    clearError();
    QString path = filePathOrUrl.trimmed();
    if (path.startsWith("file://"))
        path = QUrl(path).toLocalFile();
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        setError(tr("Dropped file not found: %1").arg(path));
        return {};
    }
    const auto info = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
    if (!info.valid) {
        setError(tr("Unsupported package file: %1").arg(fi.fileName()));
        return {};
    }

    QString sourceTag = QStringLiteral("local");
    if (info.kind == "rpm" || info.kind == "pkg") sourceTag = QStringLiteral("local-pkg");
    else if (info.kind == "flatpakref") sourceTag = QStringLiteral("flatpak");

    const bool hasDnf = !FedoraTools::findDnfBinary().isEmpty();
    const bool hasBsdtar = !QStandardPaths::findExecutable("bsdtar").isEmpty();
    const bool hasRpmbuild = !QStandardPaths::findExecutable("rpmbuild").isEmpty();
    SearchResult evalItem;
    evalItem.id = info.id;
    evalItem.name = info.name;
    evalItem.displayName = info.displayName;
    evalItem.source = QStringLiteral("local");
    evalItem.kind = info.kind;
    evalItem.localPath = info.filePath;
    evalItem.assetName = info.fileName;
    Parsers::evaluateAndRankSearchResult(evalItem, {}, hasDnf, hasBsdtar, hasRpmbuild);

    QVariantMap out{
        {"id", info.id},
        {"name", info.name},
        {"displayName", info.displayName},
        {"kind", info.kind},
        {"source", sourceTag},
        {"repository", info.kind},
        {"packageId", info.name},
        {"version", info.version},
        {"description", tr("Dropped %1 file from %2").arg(info.kind.toUpper(), fi.absolutePath())},
        {"filePath", info.filePath},
        {"localPath", info.filePath},
        {"fileName", info.fileName},
        {"sizeBytes", fi.size()},
        {"sizeLabel", Parsers::formatByteSize(fi.size())},
        {"modifiedAt", fi.lastModified().toUTC().toString(Qt::ISODate)},
        {"installedByParcel", m_manifest.contains(info.id)},
        {"installedOnSystem", m_systemPackages.contains(info.name)},
        {"installable", evalItem.installable},
        {"unavailableReason", evalItem.unavailableReason},
        {"installScore", evalItem.installScore},
    };

    int existingIdx = -1;
    for (int i = 0; i < m_downloadPackages.size(); ++i) {
        if (m_downloadPackages[i].toMap().value("filePath").toString() == info.filePath) {
            existingIdx = i;
            break;
        }
    }
    if (existingIdx >= 0) {
        m_downloadPackages[existingIdx] = out;
    } else {
        m_downloadPackages.prepend(out);
    }
    emit downloadsChanged();
    inspectLocalPackage(info.filePath);
    setStatus(tr("Loaded %1 — choose an install mode on the right").arg(info.fileName));
    return out;
}

void Backend::refreshMaintenanceInfo() {
    const QString dataDir = m_manifest.dataDir();
    auto collect = [dataDir]() -> QVariantMap {
        auto dirBytes = [](const QString &path) -> qint64 {
            if (!QDir(path).exists())
                return 0;
            qint64 total = 0;
            QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                total += it.fileInfo().size();
            }
            return total;
        };

        QStringList orphans;
        const QString dnf = FedoraTools::findDnfBinary();
        if (!dnf.isEmpty()) {
            QProcess proc;
            proc.start(dnf, {"repoquery", "-C", "-q", "--installed", "--unneeded", "--qf", "%{name}\n"});
            if (proc.waitForFinished(6000) && proc.exitCode() == 0) {
                orphans = QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
                for (QString &o : orphans)
                    o = o.trimmed();
                orphans.removeAll(QString());
                orphans.removeDuplicates();
            }
        }

        const qint64 dnfCacheBytes = dirBytes(QStringLiteral("/var/cache/libdnf5")) +
                                     dirBytes(QStringLiteral("/var/cache/dnf"));
        const qint64 parcelBuildCacheBytes = dirBytes(dataDir + "/rpmbuild");
        const bool snapperAvail = !QStandardPaths::findExecutable("snapper").isEmpty();
        const bool rpmlintAvail = !QStandardPaths::findExecutable("rpmlint").isEmpty();
        const bool rpmbuildAvail = !QStandardPaths::findExecutable("rpmbuild").isEmpty();
        const QStringList staleLocks = FedoraTools::detectStaleLocks();

        return {
            {"orphanCount", orphans.size()},
            {"orphanPackages", orphans},
            {"dnfCacheBytes", dnfCacheBytes},
            {"dnfCacheLabel", Parsers::formatByteSize(dnfCacheBytes)},
            {"pacmanCacheBytes", dnfCacheBytes},
            {"pacmanCacheLabel", Parsers::formatByteSize(dnfCacheBytes)},
            {"yayCacheBytes", parcelBuildCacheBytes},
            {"yayCacheLabel", Parsers::formatByteSize(parcelBuildCacheBytes)},
            {"snapperAvailable", snapperAvail},
            {"rpmlintAvailable", rpmlintAvail},
            {"rpmbuildAvailable", rpmbuildAvail},
            {"fwupdAvailable", FedoraTools::isFwupdAvailable()},
            {"staleLocks", staleLocks},
            {"staleLockCount", staleLocks.size()},
            {"fedoraVersion", FedoraTools::fedoraReleaseVersion()},
            {"dnfBinary", dnf.isEmpty() ? QStringLiteral("not found") : QFileInfo(dnf).fileName()},
        };
    };

    if (m_asyncQueries) {
        if (m_loadingMaintenance)
            return;
        m_loadingMaintenance = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self, collect]() {
            const QVariantMap info = collect();
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, info]() {
                if (!self)
                    return;
                self->m_loadingMaintenance = false;
                self->m_maintenanceInfo = info;
                emit self->maintenanceInfoChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    m_maintenanceInfo = collect();
    emit maintenanceInfoChanged();
}

void Backend::removeOrphanPackages() {
    clearError();
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:orphans");
    op.name = QStringLiteral("orphans");
    op.displayName = tr("Remove unused packages (dnf autoremove)");
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"autoremove", "-y"};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::cleanPackageCaches() {
    clearError();
    const QString buildCache = m_manifest.dataDir() + "/rpmbuild";
    if (QDir(buildCache).exists()) {
        appendLog("Cleared local RPM build staging cache: " + buildCache + "\n");
    }

    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:cache");
    op.name = QStringLiteral("cache");
    op.displayName = tr("Clean DNF package cache");
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"clean", "packages"};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::createSystemSnapshot(const QString &description) {
    clearError();
    const QString snapper = QStandardPaths::findExecutable("snapper");
    if (snapper.isEmpty()) {
        setError(tr("snapper is not installed on this system."));
        return;
    }
    const QString desc = description.trimmed().isEmpty()
                             ? QStringLiteral("Parcel pre-upgrade snapshot")
                             : description.trimmed();
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:snapshot");
    op.name = QStringLiteral("snapshot");
    op.displayName = tr("Create Snapper system snapshot");
    op.maintenanceCommand = snapper;
    op.maintenanceArgs = {"create", "--description", desc};
    op.needsSudo = true;
    enqueueOperation(op);
}

QVariantMap Backend::exportToAurPackage(const QString &id, const QString &overrideDownloadUrl) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value()) {
        setError(tr("App not found in Parcel manifest"));
        return {{"ok", false}, {"error", tr("App not found in Parcel manifest")}};
    }
    const ParcelApp &app = *found;
    if (app.missingFromSystem) {
        setError(tr("Reinstall and verify %1 before exporting for the AUR.").arg(app.displayName));
        return {{"ok", false}, {"error", tr("Package is not currently installed")}};
    }
    if (app.pkgbuildPath.isEmpty() || !QFileInfo::exists(QDir(app.pkgbuildPath).filePath("PKGBUILD"))) {
        setError(tr("%1 was not built from a Parcel PKGBUILD. Convert it to a native Arch package first.").arg(app.displayName));
        return {{"ok", false}, {"error", tr("No verified PKGBUILD found")}};
    }

    const QString exportRoot = m_manifest.dataDir() + "/aur-exports";
    const QString pkgName = app.packageId.isEmpty() ? app.name : app.packageId;
    const QString effectiveDlUrl = !overrideDownloadUrl.trimmed().isEmpty() ? overrideDownloadUrl.trimmed() : app.downloadUrl;
    const auto res = PackageInspector::exportAurPackage(
        app.pkgbuildPath, exportRoot, pkgName, effectiveDlUrl, app.url, m_aurProfile.maintainerHeader());
    if (!res.ok) {
        setError(res.error);
        return res.toVariantMap();
    }

    appendLog(QString("\n=== Exported AUR package '%1' ===\n").arg(res.aurPkgName));
    appendLog("Directory: " + res.exportDir + "\n");
    appendLog("PKGBUILD:  " + res.pkgbuildPath + "\n");
    if (!res.srcinfoPath.isEmpty())
        appendLog(".SRCINFO:  " + res.srcinfoPath + "\n");
    if (!res.readmePath.isEmpty())
        appendLog("Guide:     " + res.readmePath + "\n");

    const QString msg = tr("Exported AUR package '%1' to %2").arg(res.aurPkgName, res.exportDir);
    setStatus(msg);
    showToast(msg, false, false);
    return res.toVariantMap();
}

void Backend::saveAurAccount(const QString &username, const QString &maintainerName, const QString &email) {
    clearError();
    m_aurProfile.username = username.trimmed();
    m_aurProfile.maintainerName = maintainerName.trimmed();
    m_aurProfile.email = email.trimmed();
    if (m_aurProfile.sshKeyPath.isEmpty())
        m_aurProfile.sshKeyPath = AurPublisher::defaultSshKeyPath();

    QString err;
    if (!AurPublisher::saveProfile(m_manifest.dataDir(), m_aurProfile, &err)) {
        setError(err);
        return;
    }
    if (m_aurProfile.hasKey()) {
        const QString backupPath = m_aurProfile.backupPath.isEmpty()
                                       ? AurPublisher::defaultBackupFilePath(m_manifest.dataDir())
                                       : m_aurProfile.backupPath;
        if (AurPublisher::exportCredentialsBundle(m_aurProfile, backupPath)) {
            m_aurProfile.backupPath = backupPath;
            AurPublisher::saveProfile(m_manifest.dataDir(), m_aurProfile);
        }
    }
    emit aurAccountChanged();
    setStatus(tr("Saved AUR publishing profile"));
}

QVariantMap Backend::autoSetupAurAccount(const QString &username,
                                         const QString &maintainerName,
                                         const QString &email,
                                         bool openRegisterPage) {
    clearError();
    const auto res = AurPublisher::autoSetupNewAccount(
        m_manifest.dataDir(), username, maintainerName, email);
    if (!res.ok) {
        setError(res.error);
        return res.toVariantMap();
    }

    m_aurProfile = res.profile;
    m_aurTestStatus = tr("SSH key ready & copied to clipboard — paste it on aur.archlinux.org/register, then click Test Connection.");
    emit aurAccountChanged();

    copyAurPublicKey();
    appendLog("\n=== AUR Account Auto-Setup ===\n");
    appendLog(QString("SSH key:     %1 (%2)\n")
                  .arg(m_aurProfile.sshKeyPath, res.keyGenerated ? "generated new Ed25519 key" : "reused existing key"));
    appendLog("SSH config:  ~/.ssh/config updated for aur.archlinux.org\n");
    if (!res.backupFile.isEmpty())
        appendLog("Backup file: " + res.backupFile + " (mode 0600)\n");

    if (openRegisterPage && qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen")
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://aur.archlinux.org/register")));

    const QString msg = tr("AUR SSH key ready, backed up, and copied to clipboard");
    setStatus(msg);
    showToast(msg, false, false);
    return res.toVariantMap();
}

void Backend::copyAurPublicKey() {
    if (m_aurProfile.publicKey.trimmed().isEmpty()) {
        setError(tr("No AUR SSH public key available yet. Run Auto-Setup first."));
        return;
    }
    if (auto *cb = QGuiApplication::clipboard())
        cb->setText(m_aurProfile.publicKey.trimmed());
    setStatus(tr("Copied AUR SSH public key to clipboard"));
}

void Backend::testAurConnection() {
    clearError();
    if (m_aurTestingConnection)
        return;
    if (!m_aurProfile.hasKey()) {
        setError(tr("No AUR SSH key configured yet. Click Auto-Setup New AUR Account first."));
        return;
    }
    const QString ssh = QStandardPaths::findExecutable("ssh");
    if (ssh.isEmpty()) {
        setError(tr("ssh is not installed (install openssh)."));
        return;
    }

    m_aurTestingConnection = true;
    m_aurTestStatus = tr("Testing SSH connection to aur@aur.archlinux.org…");
    emit aurAccountChanged();

    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        m_aurTestingConnection = false;

        const bool ok = (status == QProcess::NormalExit && code == 0 &&
                         (out.contains("Commands:") || out.contains("setup-repo") || out.contains("list-repos")));
        if (ok) {
            m_aurProfile.verified = true;
            m_aurProfile.lastVerifiedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            AurPublisher::saveProfile(m_manifest.dataDir(), m_aurProfile);
            m_aurTestStatus = tr("Connected to aur.archlinux.org — ready to publish packages!");
            appendLog("AUR SSH test succeeded:\n" + out + "\n");
            showToast(tr("AUR SSH connection verified"), false, false);
        } else {
            m_aurProfile.verified = false;
            AurPublisher::saveProfile(m_manifest.dataDir(), m_aurProfile);
            if (out.contains("Permission denied", Qt::CaseInsensitive)) {
                m_aurTestStatus = tr("Key rejected by aur.archlinux.org — paste your SSH Public Key in your AUR account profile first.");
            } else {
                m_aurTestStatus = tr("SSH test failed: %1").arg(out.isEmpty() ? tr("could not reach aur.archlinux.org") : out.section('\n', 0, 1));
            }
            appendLog("AUR SSH test failed:\n" + out + "\n");
        }
        emit aurAccountChanged();
    });

    proc->start(ssh, {"-T",
                      "-o", "BatchMode=yes",
                      "-o", "StrictHostKeyChecking=accept-new",
                      "-o", "ConnectTimeout=10",
                      "-o", "IdentitiesOnly=yes",
                      "-i", m_aurProfile.sshKeyPath,
                      "aur@aur.archlinux.org",
                      "help"});
}

QVariantMap Backend::exportAurCredentials(const QString &filePathOrUrl) {
    clearError();
    QString dest = filePathOrUrl.trimmed();
    if (dest.startsWith("file://"))
        dest = QUrl(dest).toLocalFile();
    if (dest.isEmpty())
        dest = AurPublisher::defaultBackupFilePath(m_manifest.dataDir());

    QString err;
    if (!AurPublisher::exportCredentialsBundle(m_aurProfile, dest, &err)) {
        setError(err);
        return {{"ok", false}, {"error", err}};
    }

    m_aurProfile.backupPath = dest;
    AurPublisher::saveProfile(m_manifest.dataDir(), m_aurProfile);
    emit aurAccountChanged();
    appendLog("Exported AUR credentials backup (mode 0600): " + dest + "\n");
    const QString msg = tr("Saved AUR credentials backup to %1").arg(dest);
    setStatus(msg);
    showToast(msg, false, false);
    return {{"ok", true}, {"backupPath", dest}};
}

QVariantMap Backend::importAurCredentials(const QString &filePathOrUrl) {
    clearError();
    QString src = filePathOrUrl.trimmed();
    if (src.startsWith("file://"))
        src = QUrl(src).toLocalFile();
    const auto res = AurPublisher::importCredentialsBundle(src, m_manifest.dataDir());
    if (!res.ok) {
        setError(res.error);
        return res.toVariantMap();
    }

    m_aurProfile = res.profile;
    m_aurTestStatus = tr("Imported AUR credentials & SSH key — click Test Connection to verify.");
    emit aurAccountChanged();
    appendLog("Imported AUR credentials from: " + src + "\n");
    const QString msg = tr("Imported AUR account credentials (%1)").arg(
        m_aurProfile.username.isEmpty() ? m_aurProfile.maintainerName : m_aurProfile.username);
    setStatus(msg);
    showToast(msg, false, false);
    return res.toVariantMap();
}

void Backend::publishAppToAur(const QString &id, const QString &upstreamDownloadUrl, const QString &commitMessage) {
    clearError();
    if (m_busy || m_activeProcess) {
        setError(tr("Another operation is currently running. Wait for it to finish before publishing."));
        return;
    }
    const auto found = m_manifest.find(id);
    if (!found.has_value()) {
        setError(tr("App not found in Parcel manifest"));
        return;
    }
    const ParcelApp &app = *found;
    if (app.missingFromSystem) {
        setError(tr("Verify that %1 is installed before publishing to the AUR.").arg(app.displayName));
        return;
    }
    if (app.pkgbuildPath.isEmpty() || !QFileInfo::exists(QDir(app.pkgbuildPath).filePath("PKGBUILD"))) {
        setError(tr("%1 must be converted to a native Arch package first.").arg(app.displayName));
        return;
    }
    if (!m_aurProfile.hasKey()) {
        setError(tr("Set up your AUR publishing account in Options before publishing."));
        return;
    }

    const QString dlUrl = !upstreamDownloadUrl.trimmed().isEmpty() ? upstreamDownloadUrl.trimmed() : app.downloadUrl.trimmed();
    if (!dlUrl.startsWith("https://") && !dlUrl.startsWith("http://")) {
        setError(tr("The AUR requires a public http(s):// upstream download URL in source=(). Enter the release download URL and try again."));
        return;
    }

    const QString git = QStandardPaths::findExecutable("git");
    const QString ssh = QStandardPaths::findExecutable("ssh");
    if (git.isEmpty() || ssh.isEmpty()) {
        setError(tr("git and openssh are required to publish to the AUR."));
        return;
    }

    const QString exportRoot = m_manifest.dataDir() + "/aur-exports";
    const QString pkgName = app.packageId.isEmpty() ? app.name : app.packageId;
    const auto exp = PackageInspector::exportAurPackage(
        app.pkgbuildPath, exportRoot, pkgName, dlUrl, app.url, m_aurProfile.maintainerHeader());
    if (!exp.ok) {
        setError(exp.error);
        return;
    }
    if (exp.srcinfoPath.isEmpty() || !QFileInfo::exists(exp.srcinfoPath)) {
        setError(tr("Could not generate .SRCINFO (makepkg is required)."));
        return;
    }

    // Save the upstream URL back onto the manifest entry for future updates/re-publishes.
    if (app.downloadUrl != dlUrl) {
        ParcelApp updated = app;
        updated.downloadUrl = dlUrl;
        m_manifest.upsert(updated);
        m_manifest.save();
        notifyInstalledAppsChanged();
    }

    auto shQ = [](QString s) {
        s.replace('\'', "'\"'\"'");
        return "'" + s + "'";
    };

    const QString authorName = !m_aurProfile.maintainerName.isEmpty()
                                   ? m_aurProfile.maintainerName
                                   : (!m_aurProfile.username.isEmpty() ? m_aurProfile.username : QStringLiteral("Parcel User"));
    const QString authorEmail = !m_aurProfile.email.isEmpty() ? m_aurProfile.email : QStringLiteral("parcel@localhost");
    const QString msg = !commitMessage.trimmed().isEmpty()
                            ? commitMessage.trimmed()
                            : QString("Publish %1 %2 via Parcel").arg(exp.aurPkgName, app.installedVersion);

    const QString sshCmd = QString("ssh -i %1 -o IdentitiesOnly=yes -o StrictHostKeyChecking=accept-new -o BatchMode=yes")
                               .arg(shQ(m_aurProfile.sshKeyPath));
    const QString repoUrl = QString("ssh://aur@aur.archlinux.org/%1.git").arg(exp.aurPkgName);

    const QString script = QString(
                               "set -e\n"
                               "TMPDIR=$(mktemp -d)\n"
                               "trap 'rm -rf \"$TMPDIR\"' EXIT\n"
                               "export GIT_SSH_COMMAND=%1\n"
                               "git clone %2 \"$TMPDIR/repo\"\n"
                               "cd \"$TMPDIR/repo\"\n"
                               "cp %3 PKGBUILD\n"
                               "cp %4 .SRCINFO\n"
                               "git config user.name %5\n"
                               "git config user.email %6\n"
                               "git add PKGBUILD .SRCINFO\n"
                               "if git diff --cached --quiet; then\n"
                               "  echo 'AUR repository is already up to date.'\n"
                               "else\n"
                               "  git commit -m %7\n"
                               "  git push -u origin master\n"
                               "fi\n")
                               .arg(shQ(sshCmd),
                                    shQ(repoUrl),
                                    shQ(exp.pkgbuildPath),
                                    shQ(exp.srcinfoPath),
                                    shQ(authorName),
                                    shQ(authorEmail),
                                    shQ(msg));

    setBusy(true, tr("Publishing %1 to the AUR…").arg(exp.aurPkgName), -1.0, repoUrl);
    appendLog(QString("\n=== Publishing %1 to AUR (%2) ===\n").arg(exp.aurPkgName, repoUrl));

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
    });

    const QString aurPkg = exp.aurPkgName;
    const QString publishedAppId = app.id;
    const QString publishedVer = app.installedVersion;
    connect(m_activeProcess, &QProcess::finished, this, [this, aurPkg, publishedAppId, publishedVer](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        setBusy(false);
        if (status != QProcess::NormalExit || code != 0) {
            setError(tr("Failed to publish %1 to the AUR (exit %2). Check Activity Log and verify your AUR SSH key in Options.")
                         .arg(aurPkg)
                         .arg(code));
            emit operationFinished(false);
            return;
        }
        if (auto tracked = m_manifest.find(publishedAppId); tracked.has_value()) {
            ParcelApp updated = *tracked;
            updated.aurPublishedPkg = aurPkg;
            updated.aurPublishedVersion = publishedVer;
            m_manifest.upsert(updated);
            m_manifest.save();
            notifyInstalledAppsChanged();
        }
        const QString pageUrl = "https://aur.archlinux.org/packages/" + aurPkg;
        appendLog("Published to: " + pageUrl + "\n");
        const QString doneMsg = tr("Published %1 to the AUR!").arg(aurPkg);
        setStatus(doneMsg + " — " + pageUrl);
        showToast(doneMsg, false, true, tr("Parcel: Published to AUR"));
        emit operationFinished(true);
    });

    m_activeProcess->start("/bin/bash", {"-c", script});
}

void Backend::convertInstalledToPacman(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;
    const QString filePath = !app.localPath.isEmpty() && QFileInfo::exists(app.localPath) && QFileInfo(app.localPath).isFile()
                                 ? app.localPath
                                 : (!app.binaryPath.isEmpty() && QFileInfo::exists(app.binaryPath) && QFileInfo(app.binaryPath).isFile()
                                        ? app.binaryPath
                                        : QString());
    if (filePath.isEmpty()) {
        setError(tr("Original package file for %1 is no longer available on disk to convert.").arg(app.displayName));
        return;
    }

    QString targetMode;
    if (app.kind == "appimage") targetMode = QStringLiteral("appimage_pkg");
    else if (app.kind == "deb") targetMode = QStringLiteral("deb_pkg");
    else if (app.kind == "rpm") targetMode = QStringLiteral("rpm_pkg");
    else if (app.kind == "archive") targetMode = QStringLiteral("archive_pkg");
    else {
        setError(tr("%1 is already a native or unsupported format for pacman conversion.").arg(app.displayName));
        return;
    }

    QVariantMap item;
    item["id"] = app.id;
    item["name"] = app.name;
    item["displayName"] = app.displayName;
    item["source"] = app.source;
    item["kind"] = app.kind;
    item["packageId"] = app.packageId.isEmpty() ? app.name : app.packageId;
    item["repository"] = app.repository;
    item["description"] = app.description;
    item["url"] = app.url;
    item["downloadUrl"] = app.downloadUrl;
    item["githubRepo"] = app.githubRepo;
    item["aurPkgbase"] = app.aurPkgbase;
    item["updateFeedUrl"] = app.updateFeedUrl;
    item["updateSourceLabel"] = app.updateSourceLabel;
    item["version"] = app.installedVersion;
    item["filePath"] = filePath;
    item["localPath"] = filePath;
    installAppWithOptions(item, targetMode, true,
                          app.menuCategory.isEmpty() ? QStringLiteral("Auto (Recommended)") : app.menuCategory);
}

void Backend::uninstallApp(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;

    if (app.missingFromSystem) {
        m_manifest.remove(app.id);
        m_manifest.save();
        notifyInstalledAppsChanged();
        rebuildSearchResults();
        refreshDownloads();
        setStatus(tr("Removed %1 from Parcel").arg(app.displayName));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Uninstall;
    op.id = app.id;
    op.name = app.name;
    op.displayName = app.displayName;
    op.source = app.source;
    op.kind = app.kind;
    op.installMode = app.installMode;
    op.packageId = app.packageId.isEmpty() ? app.name : app.packageId;
    op.repository = app.repository;
    op.localPath = app.binaryPath.isEmpty() ? app.localPath : app.binaryPath;

    const bool isPacmanPkg = (app.source == "repo" || app.source == "aur" ||
                              app.installMode == "archive_pkg" || app.installMode == "deb_pkg" ||
                              app.installMode == "rpm_pkg" || app.installMode == "appimage_pkg");
    op.needsSudo = isPacmanPkg || (app.installMode == "flatpak_system");
    enqueueOperation(op);
}

void Backend::enqueueOperation(const PendingOp &op) {
    m_opQueue.enqueue(op);
    if (!m_hasCurrentOp && !m_authPromptPending)
        startNextOperation();
}

bool Backend::hasPasswordlessSudo() const {
    const QString sudo = QStandardPaths::findExecutable("sudo");
    if (sudo.isEmpty())
        return false;
    QProcess probe;
    probe.start(sudo, {"-n", "true"});
    return probe.waitForFinished(1500) && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
}

void Backend::startNextOperation() {
    if (m_opQueue.isEmpty()) {
        m_hasCurrentOp = false;
        m_askpass.stop();
        setBusy(false);
        return;
    }

    m_currentOp = m_opQueue.dequeue();
    m_hasCurrentOp = true;

    if (m_currentOp.needsSudo && !m_askpass.isActive() && !hasPasswordlessSudo()) {
        const QString action = m_currentOp.type == PendingOp::Uninstall
                                   ? tr("uninstall %1").arg(m_currentOp.displayName)
                                   : m_currentOp.type == PendingOp::Maintenance
                                         ? m_currentOp.displayName.toLower()
                                         : m_currentOp.type == PendingOp::Update
                                               ? tr("update %1").arg(m_currentOp.displayName)
                                               : tr("install %1").arg(m_currentOp.displayName);
        m_authPromptPending = true;
        m_authPromptMessage = tr("Administrator password required to %1.").arg(action);
        emit authPromptChanged();
        return;
    }

    executeOperation(m_currentOp);
}

void Backend::submitAuthPassword(const QString &password) {
    if (!m_authPromptPending)
        return;
    m_authPromptPending = false;
    m_authPromptMessage.clear();
    emit authPromptChanged();

    if (password.isEmpty()) {
        cancelAuthPrompt();
        return;
    }

    QString err;
    if (!m_askpass.start(password, &err)) {
        setError(tr("Could not start authentication helper: %1").arg(err));
        m_opQueue.clear();
        m_hasCurrentOp = false;
        setBusy(false);
        return;
    }

    executeOperation(m_currentOp);
}

void Backend::cancelAuthPrompt() {
    m_authPromptPending = false;
    m_authPromptMessage.clear();
    emit authPromptChanged();
    m_opQueue.clear();
    m_processLineBuffer.clear();
    m_hasCurrentOp = false;
    m_askpass.stop();
    setBusy(false);
    setStatus(tr("Authentication cancelled"));
}

void Backend::executeOperation(const PendingOp &op) {
    const QString label = op.type == PendingOp::Uninstall
                              ? tr("Uninstalling %1…").arg(op.displayName)
                              : op.type == PendingOp::Maintenance
                                    ? tr("%1…").arg(op.displayName)
                                    : op.type == PendingOp::Update
                                          ? tr("Updating %1…").arg(op.displayName)
                                          : tr("Installing %1…").arg(op.displayName);
    setBusy(true, label, -1.0);
    appendLog("\n=== " + label + " ===\n");

    if (op.type == PendingOp::Maintenance) {
        executeMaintenanceOperation(op);
        return;
    }

    if (op.type == PendingOp::Uninstall) {
        if (op.source == "flatpak" || op.kind == "flatpak" || op.kind == "flatpakref") {
            executeFlatpakOperation(op);
        } else if (op.source == "repo" || op.source == "copr" || op.source == "aur" ||
                   op.installMode == "archive_pkg" || op.installMode == "deb_pkg" ||
                   op.installMode == "rpm_pkg" || op.installMode == "appimage_pkg") {
            executePacmanOrYay(op);
        } else if (op.installMode == "archive_local" || op.installMode == "deb_local" || op.installMode == "rpm_local" ||
                   op.localPath.contains("/.local/opt/")) {
            executeLocalOptUninstall(op);
        } else {
            executeAppImageUninstall(op);
        }
        return;
    }

    // Install / Update dispatch
    if (op.source == "repo" || op.source == "copr" || op.source == "local-pkg") {
        executePacmanOrYay(op);
    } else if (op.source == "flatpak" || op.kind == "flatpak" || op.kind == "flatpakref") {
        executeFlatpakOperation(op);
    } else if (!op.downloadUrl.isEmpty() && op.localPath.isEmpty()) {
        const QString suggested = !op.name.isEmpty()
                                      ? QUrl::fromPercentEncoding(QFileInfo(QUrl(op.downloadUrl).path()).fileName().toUtf8())
                                      : QString();
        executeDownloadAndInstall(op, op.downloadUrl, suggested, op.version, op.url);
    } else if (op.source == "github" || (!op.githubRepo.isEmpty() && op.localPath.isEmpty())) {
        executeGithubInstallOrUpdate(op);
    } else if (!op.localPath.isEmpty()) {
        dispatchDownloadedOrLocalFile(op, op.localPath, op.version, op.url);
    } else {
        completeCurrentOperation(false, tr("Unsupported package source: %1").arg(op.source));
    }
}

void Backend::executePacmanOrYay(const PendingOp &op) {
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        completeCurrentOperation(false, tr("dnf was not found on this system"));
        return;
    }

    QString program = QStandardPaths::findExecutable("sudo");
    if (program.isEmpty()) {
        completeCurrentOperation(false, tr("sudo was not found on this system"));
        return;
    }

    QStringList args;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const bool useAskpass = m_askpass.isActive();
    if (useAskpass) {
        env.insert("SUDO_ASKPASS", QCoreApplication::applicationFilePath());
        env.insert("PARCEL_ASKPASS_SOCKET", m_askpass.socketPath());
        args << "-A";
    }
    if (m_plainTextLog)
        env.insert("NO_COLOR", "1");

    const QString targetPkg = op.packageId.isEmpty() ? op.name : op.packageId;

    if (op.type == PendingOp::Uninstall) {
        args << dnf << buildDnfArgs(QStringLiteral("remove"), {targetPkg});
    } else if (op.source == "local-pkg") {
        args << dnf << buildDnfArgs(op.type == PendingOp::Update ? QStringLiteral("install") : QStringLiteral("install"),
                                    {op.localPath});
    } else if (op.source == "copr" && !op.coprProject.isEmpty() && op.type == PendingOp::Install) {
        // Enable COPR repository then install package in a single authenticated shell step.
        const QString dnfFlags = buildDnfArgs(QStringLiteral("install"), {targetPkg}).join(' ');
        args << "/bin/bash" << "-ec"
             << QString("\"%1\" copr enable -y \"%2\" && \"%1\" %3")
                    .arg(dnf, op.coprProject, dnfFlags);
    } else if (op.type == PendingOp::Update) {
        args << dnf << buildDnfArgs(QStringLiteral("upgrade"), {targetPkg});
    } else {
        args << dnf << buildDnfArgs(QStringLiteral("install"), {targetPkg});
    }

    m_processLineBuffer.clear();
    const bool isBuild = false;

    m_activeProcess = new QProcess(this);
    m_activeProcess->setChildProcessModifier([]() {
        ::setpgid(0, 0);
    });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_activeProcess->setProcessEnvironment(env);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this, isBuild]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), isBuild);
    });

    connect(m_activeProcess, &QProcess::finished, this, [this, op, isBuild, targetPkg](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), isBuild);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        m_processLineBuffer.clear();

        if (status != QProcess::NormalExit || code != 0) {
            m_askpass.stop();
            completeCurrentOperation(false, tr("Command failed for %1 (exit %2). Check Activity Log for details.")
                                                .arg(op.displayName)
                                                .arg(code));
            return;
        }

        reconcileSystemState();

        if (op.type == PendingOp::Uninstall) {
            if (m_systemPackages.contains(targetPkg)) {
                completeCurrentOperation(false, tr("%1 is still installed after removal").arg(op.displayName));
                return;
            }
            const auto existing = m_manifest.find(op.id);
            if (existing.has_value() && !existing->desktopPath.isEmpty())
                MenuManager::removeMenuEntry(existing->desktopPath, {}, true);
            m_manifest.remove(op.id);
            QString saveErr;
            if (!m_manifest.save(&saveErr))
                setError(saveErr);
            notifyInstalledAppsChanged();
            rebuildSearchResults();
            refreshDownloads();
            const QString msg = tr("Uninstalled %1").arg(op.displayName);
            showToast(msg, false, true, tr("Parcel: Uninstalled"));
            completeCurrentOperation(true, msg);
        } else {
            QString pkgName = targetPkg;
            QString pkgDisplay = op.displayName;
            if (op.source == "local-pkg" && !op.localPath.isEmpty()) {
                const QString rpm = QStandardPaths::findExecutable("rpm");
                if (!rpm.isEmpty()) {
                    QProcess metaProc;
                    metaProc.start(rpm, {"-qp", "--qf", "%{NAME}\n", op.localPath});
                    if (metaProc.waitForFinished(3000) && metaProc.exitCode() == 0) {
                        const QString out = QString::fromUtf8(metaProc.readAllStandardOutput()).trimmed();
                        if (!out.isEmpty()) {
                            pkgName = out;
                            if (pkgDisplay.isEmpty()) pkgDisplay = pkgName;
                        }
                    }
                }
            }

            if (!m_systemPackages.contains(pkgName)) {
                completeCurrentOperation(false, tr("%1 did not appear in RPM database after installation").arg(pkgDisplay));
                return;
            }
            const QString installedVer = m_systemPackages.value(pkgName);
            const QString appId = (op.source == "local-pkg" && op.installMode == "default") ? ("repo:" + pkgName) : op.id;
            ParcelApp app = m_manifest.find(appId).value_or(ParcelApp{});
            app.id = appId;
            app.name = pkgName;
            app.displayName = pkgDisplay;
            app.packageId = pkgName;
            app.source = (op.source == "local-pkg" && op.installMode == "default") ? QString("repo") : op.source;
            app.kind = op.kind.isEmpty() ? app.source : op.kind;
            app.installMode = op.installMode;
            app.repository = op.repository;
            if (!op.coprProject.isEmpty()) app.coprProject = op.coprProject;
            if (!op.description.isEmpty()) app.description = op.description;
            if (!op.url.isEmpty()) app.url = op.url;
            if (!op.downloadUrl.isEmpty()) app.downloadUrl = op.downloadUrl;
            if (!op.githubRepo.isEmpty()) app.githubRepo = op.githubRepo;
            if (!op.updateFeedUrl.isEmpty()) app.updateFeedUrl = op.updateFeedUrl;
            if (!op.pkgbuildPath.isEmpty()) app.pkgbuildPath = op.pkgbuildPath;
            if (!op.specPath.isEmpty()) app.specPath = op.specPath;
            if (!op.previousPkgPath.isEmpty()) app.previousPkgPath = op.previousPkgPath;
            if (!op.previousVersion.isEmpty()) app.previousVersion = op.previousVersion;
            app.installedVersion = installedVer;
            app.latestVersion = installedVer;
            app.updateAvailable = false;
            app.updateNote = tr("Up to date");
            app.missingFromSystem = false;
            if (app.installedAt.isEmpty())
                app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

            // Check if the package ships a desktop entry; normalize category if user explicitly chose one.
            const QString existingDesktop = MenuManager::findExistingDesktopFile(Parsers::sanitizeSlug(pkgName), pkgName, app.kind);
            if (!existingDesktop.isEmpty()) {
                app.desktopPath = existingDesktop;
                const auto st = MenuManager::checkMenuVisibility(existingDesktop);
                app.inMenu = st.visible;
                app.menuCategory = st.mainCategory;
                if (op.addToMenu && op.menuCategory != "Auto (Recommended)") {
                    const auto mres = MenuManager::ensureMenuEntry(
                        app.displayName, Parsers::sanitizeSlug(pkgName), op.menuCategory,
                        app.kind, pkgName, app.description, {}, {}, existingDesktop);
                    if (mres.ok) {
                        app.desktopPath = mres.desktopPath;
                        app.inMenu = true;
                        app.menuCategory = mres.category;
                    }
                }
            }

            m_manifest.upsert(app);
            QString saveErr;
            if (!m_manifest.save(&saveErr))
                setError(saveErr);
            notifyInstalledAppsChanged();
            rebuildSearchResults();
            refreshDownloads();
            const QString msg = op.type == PendingOp::Update
                                    ? tr("Updated %1 to %2").arg(pkgDisplay, installedVer)
                                    : tr("Installed %1 %2").arg(pkgDisplay, installedVer);
            showToast(msg, false, true, tr("Parcel: %1").arg(op.type == PendingOp::Update ? tr("Updated") : tr("Installed")));
            completeCurrentOperation(true, msg);
            checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
        }
    });

    connect(m_activeProcess, &QProcess::errorOccurred, this, [this, op](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            if (m_activeProcess) {
                m_activeProcess->deleteLater();
                m_activeProcess = nullptr;
            }
            completeCurrentOperation(false, tr("Could not start package installer for %1").arg(op.displayName));
        }
    });

    appendLog("$ " + program + " " + args.join(' ') + "\n");
    m_activeProcess->start(program, args);
}

void Backend::executeFlatpakOperation(const PendingOp &op) {
    const bool systemScope = (op.installMode == "flatpak_system");
    const QString scopeFlag = systemScope ? QStringLiteral("--system") : QStringLiteral("--user");
    const QString fpId = op.packageId.isEmpty() ? op.name : op.packageId;
    const QString remote = op.repository.isEmpty() ? QStringLiteral("flathub") : op.repository;

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const bool useAskpass = m_askpass.isActive();
    if (useAskpass) {
        env.insert("SUDO_ASKPASS", QCoreApplication::applicationFilePath());
        env.insert("PARCEL_ASKPASS_SOCKET", m_askpass.socketPath());
    }
    const QString sudoCmd = useAskpass ? QStringLiteral("sudo -A") : QStringLiteral("sudo");

    QString script;
    if (op.type == PendingOp::Uninstall) {
        const QString prefix = systemScope ? (sudoCmd + " ") : QString();
        script = QString("set -e\n%1flatpak uninstall -y %2 -- %3\n").arg(prefix, scopeFlag, fpId);
    } else if (op.type == PendingOp::Update) {
        const QString prefix = systemScope ? (sudoCmd + " ") : QString();
        script = QString("set -e\n%1flatpak update -y %2 -- %3\n").arg(prefix, scopeFlag, fpId);
    } else {
        script = QStringLiteral("set -e\n");
        if (!flatpakAvailable()) {
            script += QString("echo 'Installing flatpak via pacman...'\n%1 pacman -S --noconfirm --needed flatpak\n").arg(sudoCmd);
        }
        const QString prefix = systemScope ? (sudoCmd + " ") : QString();
        if (op.kind == "flatpakref" && !op.localPath.isEmpty()) {
            QString escaped = op.localPath;
            escaped.replace('\'', "'\\''");
            script += QString("%1flatpak install -y %2 '%3'\n").arg(prefix, scopeFlag, escaped);
        } else {
            if (remote == "flathub") {
                script += QString("%1flatpak remote-add --if-not-exists %2 flathub https://dl.flathub.org/repo/flathub.flatpakrepo\n")
                              .arg(prefix, scopeFlag);
            }
            script += QString("%1flatpak install -y %2 %3 %4\n").arg(prefix, scopeFlag, remote, fpId);
        }
    }

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_activeProcess->setProcessEnvironment(env);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
    });

    connect(m_activeProcess, &QProcess::finished, this, [this, op, fpId, remote](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        if (status != QProcess::NormalExit || code != 0) {
            m_askpass.stop();
            completeCurrentOperation(false, tr("Flatpak command failed for %1 (exit %2). Check Activity Log.")
                                                .arg(op.displayName).arg(code));
            return;
        }

        reconcileSystemState();

        if (op.type == PendingOp::Uninstall) {
            const auto existing = m_manifest.find(op.id);
            if (existing.has_value() && !existing->desktopPath.isEmpty())
                MenuManager::removeMenuEntry(existing->desktopPath, {}, true);
            m_manifest.remove(op.id);
            m_manifest.save();
            notifyInstalledAppsChanged();
            rebuildSearchResults();
            const QString msg = tr("Uninstalled Flatpak %1").arg(op.displayName);
            showToast(msg, false, true, tr("Parcel: Uninstalled"));
            completeCurrentOperation(true, msg);
            return;
        }

        QString actualId = fpId;
        if (op.kind == "flatpakref" && !op.localPath.isEmpty()) {
            QFile f(op.localPath);
            if (f.open(QIODevice::ReadOnly)) {
                const QString parsed = Parsers::parseFlatpakRefAppId(QString::fromUtf8(f.readAll()));
                if (!parsed.isEmpty())
                    actualId = parsed;
            }
        }
        const QString appId = "flatpak:" + actualId;
        ParcelApp app = m_manifest.find(appId).value_or(ParcelApp{});
        app.id = appId;
        app.name = actualId;
        app.displayName = op.displayName;
        app.source = "flatpak";
        app.kind = "flatpak";
        app.installMode = op.installMode;
        app.packageId = actualId;
        app.repository = remote;
        app.description = op.description;
        app.url = op.url.isEmpty() ? ("https://flathub.org/apps/" + actualId) : op.url;
        if (m_systemFlatpaks.contains(actualId))
            app.installedVersion = m_systemFlatpaks.value(actualId).version;
        else if (!op.version.isEmpty())
            app.installedVersion = op.version;
        app.latestVersion = app.installedVersion;
        app.updateAvailable = false;
        app.updateSourceLabel = QStringLiteral("Flathub");
        app.updateNote = tr("Up to date (Flathub)");
        app.missingFromSystem = false;
        if (app.installedAt.isEmpty())
            app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

        if (op.addToMenu) {
            const auto mres = MenuManager::ensureMenuEntry(
                app.displayName, Parsers::sanitizeSlug(app.displayName), op.menuCategory,
                "flatpak", actualId, app.description);
            if (mres.ok) {
                app.inMenu = true;
                app.menuCategory = mres.category;
                app.desktopPath = mres.desktopPath;
            }
        }

        m_manifest.upsert(app);
        m_manifest.save();
        notifyInstalledAppsChanged();
        rebuildSearchResults();
        const QString msg = op.type == PendingOp::Update
                                ? tr("Updated Flatpak %1").arg(app.displayName)
                                : tr("Installed Flatpak %1").arg(app.displayName);
        showToast(msg, false, true, tr("Parcel: Flatpak"));
        completeCurrentOperation(true, msg);
        checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
    });

    appendLog("$ bash -c <flatpak-operation>\n");
    m_activeProcess->start("/bin/bash", {"-c", script});
}

void Backend::executeGithubInstallOrUpdate(const PendingOp &op) {
    const QString repo = !op.githubRepo.isEmpty() ? op.githubRepo : op.repository;
    setBusy(true, m_busyAction, -1.0, tr("Fetching latest release…"));
    const QUrl url("https://api.github.com/repos/" + repo + "/releases/latest");
    appendLog("GET " + url.toString() + "\n");
    m_activeReply = m_network.get(makeRequest(url, true));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, op, repo]() {
        QNetworkReply *reply = m_activeReply;
        m_activeReply = nullptr;
        if (!reply)
            return;
        reply->deleteLater();

        const QByteArray payload = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            if (reply->error() == QNetworkReply::OperationCanceledError) {
                completeCurrentOperation(false, tr("Cancelled %1").arg(op.displayName));
                return;
            }
            const QString apiMsg = QJsonDocument::fromJson(payload).object().value("message").toString();
            completeCurrentOperation(false, tr("Could not fetch latest release for %1: %2")
                                                .arg(repo, apiMsg.isEmpty() ? reply->errorString() : apiMsg));
            return;
        }

        const QString prefer = (op.kind == "archive" || op.kind == "deb" || op.kind == "appimage") ? op.kind : QString();
        const GithubReleaseInfo release = Parsers::parseGithubReleaseJson(payload, Parsers::hostArch(), prefer);
        if (!release.valid) {
            completeCurrentOperation(false, tr("%1: %2").arg(repo, release.error));
            return;
        }

        appendLog(QString("Selected release %1 asset %2 (%3)\n").arg(release.tagName, release.assetName, release.assetKind));
        PendingOp nextOp = op;
        nextOp.kind = release.assetKind;
        nextOp.githubRepo = repo;
        nextOp.downloadUrl = release.downloadUrl;
        executeDownloadAndInstall(nextOp, release.downloadUrl, release.assetName, release.tagName, release.htmlUrl, release.assetSize);
    });
}

void Backend::executeDownloadAndInstall(const PendingOp &op, const QString &url, const QString &suggestedName,
                                        const QString &version, const QString &htmlUrl, qint64 expectedSize) {
    QDir().mkpath(m_downloadsDir);
    QString fileName = suggestedName;
    if (fileName.isEmpty())
        fileName = QUrl::fromPercentEncoding(QFileInfo(QUrl(url).path()).fileName().toUtf8());
    if (fileName.isEmpty())
        fileName = Parsers::sanitizeSlug(op.name) + ".bin";
    fileName = QFileInfo(fileName).fileName();

    // AppImages from GitHub can still go directly into Parcel's apps/<slug>/ dir;
    // archives, .deb, .pkg.tar.*, .flatpakref download into Downloads dir first!
    const QString guessedKind = Parsers::classifyFilename(fileName);
    QString targetPath;
    if (guessedKind == "appimage" && op.source == "github") {
        const QString slug = Parsers::sanitizeSlug(op.name);
        const QString appDir = m_manifest.dataDir() + "/apps/" + slug;
        if (!QDir().mkpath(appDir)) {
            completeCurrentOperation(false, tr("Could not create directory %1").arg(appDir));
            return;
        }
        targetPath = appDir + "/" + fileName;
    } else {
        targetPath = QDir(m_downloadsDir).filePath(fileName);
    }

    m_downloadPartPath = targetPath + ".part";
    QFile::remove(m_downloadPartPath);

    m_downloadFile = new QFile(m_downloadPartPath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = m_downloadFile->errorString();
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
        completeCurrentOperation(false, tr("Could not write %1: %2").arg(m_downloadPartPath, err));
        return;
    }

    setBusy(true, tr("Downloading %1…").arg(fileName), 0.0,
            expectedSize > 0 ? tr("0 B / %1").arg(Parsers::formatByteSize(expectedSize)) : QString());
    appendLog("Downloading " + url + "\n");

    QNetworkRequest req = makeRequest(QUrl(url));
    req.setTransferTimeout(0);
    m_activeReply = m_network.get(req);

    connect(m_activeReply, &QNetworkReply::readyRead, this, [this]() {
        if (m_activeReply && m_downloadFile)
            m_downloadFile->write(m_activeReply->readAll());
    });

    connect(m_activeReply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0) {
            const double ratio = std::clamp(static_cast<double>(received) / static_cast<double>(total), 0.0, 1.0);
            const QString detail = Parsers::formatByteSize(received) + " / " + Parsers::formatByteSize(total);
            setBusy(true, m_busyAction, ratio, detail);
        } else if (received > 0) {
            setBusy(true, m_busyAction, -1.0, Parsers::formatByteSize(received));
        }
    });

    connect(m_activeReply, &QNetworkReply::finished, this, [this, op, url, fileName, version, htmlUrl, targetPath, guessedKind]() {
        QNetworkReply *reply = m_activeReply;
        m_activeReply = nullptr;
        QFile *file = m_downloadFile;
        m_downloadFile = nullptr;

        if (file) {
            if (reply)
                file->write(reply->readAll());
            file->flush();
            file->close();
            file->deleteLater();
        }
        const auto netErr = reply ? reply->error() : QNetworkReply::UnknownNetworkError;
        const QString errStr = reply ? reply->errorString() : tr("Download aborted");
        if (reply)
            reply->deleteLater();

        if (netErr != QNetworkReply::NoError) {
            QFile::remove(m_downloadPartPath);
            m_downloadPartPath.clear();
            completeCurrentOperation(false, netErr == QNetworkReply::OperationCanceledError
                                                ? tr("Cancelled download for %1").arg(op.displayName)
                                                : tr("Download failed for %1: %2").arg(op.displayName, errStr));
            return;
        }

        QFile::remove(targetPath);
        if (!QFile::rename(m_downloadPartPath, targetPath)) {
            QFile::remove(m_downloadPartPath);
            m_downloadPartPath.clear();
            completeCurrentOperation(false, tr("Could not finalize %1").arg(targetPath));
            return;
        }
        m_downloadPartPath.clear();
        refreshDownloads();

        PendingOp dlOp = op;
        if (dlOp.downloadUrl.isEmpty() && !url.isEmpty())
            dlOp.downloadUrl = url;

        if (guessedKind == "appimage" && dlOp.source == "github" && dlOp.installMode != "appimage_pkg") {
            finalizeAppImageInstall(dlOp, targetPath, fileName, version, htmlUrl);
            return;
        }

        dispatchDownloadedOrLocalFile(dlOp, targetPath, version, htmlUrl);
    });
}

void Backend::dispatchDownloadedOrLocalFile(const PendingOp &op, const QString &filePath,
                                            const QString &version, const QString &htmlUrl) {
    PendingOp nextOp = op;
    nextOp.localPath = filePath;
    if (!version.isEmpty()) nextOp.version = version;
    if (!htmlUrl.isEmpty()) nextOp.url = htmlUrl;

    const QString kind = Parsers::classifyFilename(QFileInfo(filePath).fileName());
    if (!kind.isEmpty())
        nextOp.kind = kind;

    if (nextOp.kind == "appimage") {
        executeLocalAppImageInstall(nextOp);
    } else if (nextOp.kind == "pkg") {
        nextOp.source = "local-pkg";
        nextOp.needsSudo = true;
        if (!m_askpass.isActive() && !hasPasswordlessSudo()) {
            m_opQueue.prepend(nextOp);
            m_hasCurrentOp = false;
            startNextOperation();
            return;
        }
        executePacmanOrYay(nextOp);
    } else if (nextOp.kind == "archive") {
        executeLocalArchiveInstall(nextOp);
    } else if (nextOp.kind == "deb") {
        executeLocalDebInstall(nextOp);
    } else if (nextOp.kind == "rpm") {
        executeLocalRpmInstall(nextOp);
    } else if (nextOp.kind == "flatpakref") {
        nextOp.source = "flatpak";
        executeFlatpakOperation(nextOp);
    } else if (nextOp.kind == "script") {
        executeShellScriptInstall(nextOp);
    } else {
        completeCurrentOperation(false, tr("Unsupported package file: %1").arg(QFileInfo(filePath).fileName()));
    }
}

void Backend::executeLocalArchiveInstall(const PendingOp &op) {
    setBusy(true, tr("Inspecting archive %1…").arg(QFileInfo(op.localPath).fileName()), 0.15);
    const auto meta = PackageInspector::inspectArchive(op.localPath);
    if (!meta.valid) {
        completeCurrentOperation(false, tr("Could not inspect archive: %1").arg(meta.error));
        return;
    }

    appendLog(QString("Detected archive app: %1 (slug=%2, version=%3, exec=%4)\n")
                  .arg(meta.appName, meta.slug, meta.version, meta.mainExecutable));

    if (op.installMode == "archive_pkg") {
        const QString spec = PackageInspector::generateRpmSpecFromArchive(
            QFileInfo(op.localPath).fileName(), meta, op.menuCategory);
        executeBuildRpmAndInstall(op, op.localPath, spec, meta.slug, meta.appName, meta.version,
                                  meta.summary, meta.homepageUrl, meta.githubRepo, meta.updateFeedUrl);
        return;
    }

    setBusy(true, tr("Installing %1 to ~/.local/opt…").arg(meta.appName), 0.55);
    const auto out = PackageInspector::installArchiveLocal(
        op.localPath, meta, op.addToMenu, op.menuCategory,
        [this](const QString &line) { appendLog(line); });
    if (!out.ok) {
        completeCurrentOperation(false, out.error);
        return;
    }

    const QString appId = op.type == PendingOp::Update && !op.id.isEmpty() ? op.id : ("archive:" + meta.slug);
    ParcelApp app = m_manifest.find(appId).value_or(ParcelApp{});
    app.id = appId;
    app.name = meta.slug;
    app.displayName = meta.appName;
    app.source = op.source.isEmpty() ? QStringLiteral("local") : op.source;
    app.kind = QStringLiteral("archive");
    app.installMode = QStringLiteral("archive_local");
    app.repository = QStringLiteral("archive");
    app.description = meta.summary;
    app.url = !meta.homepageUrl.isEmpty() ? meta.homepageUrl : op.url;
    app.downloadUrl = op.downloadUrl;
    app.githubRepo = !meta.githubRepo.isEmpty() ? meta.githubRepo : op.githubRepo;
    app.aurPkgbase = op.aurPkgbase;
    app.updateFeedUrl = !meta.updateFeedUrl.isEmpty() ? meta.updateFeedUrl : op.updateFeedUrl;
    app.updateSourceLabel = op.updateSourceLabel;
    app.installedVersion = !meta.version.isEmpty() ? meta.version : op.version;
    app.latestVersion = app.installedVersion;
    app.binaryPath = out.installPath;
    app.localPath = op.localPath;
    app.symlinkPath = out.symlinkPath;
    app.desktopPath = out.desktopPath;
    app.inMenu = !out.desktopPath.isEmpty();
    app.menuCategory = out.menuCategory;
    app.assetName = QFileInfo(op.localPath).fileName();
    app.updateAvailable = false;
    app.updateNote = tr("Up to date");
    app.missingFromSystem = false;
    if (app.installedAt.isEmpty())
        app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    m_manifest.upsert(app);
    m_manifest.save();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    const QString msg = op.type == PendingOp::Update
                            ? tr("Updated %1 to %2").arg(app.displayName, app.installedVersion)
                            : tr("Installed %1 %2").arg(app.displayName, app.installedVersion);
    showToast(msg, false, true, tr("Parcel: Installed"));
    completeCurrentOperation(true, msg);
    checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
}

void Backend::executeLocalDebInstall(const PendingOp &op) {
    setBusy(true, tr("Inspecting .deb %1…").arg(QFileInfo(op.localPath).fileName()), 0.15);
    const auto meta = PackageInspector::inspectDeb(op.localPath);
    if (!meta.valid) {
        completeCurrentOperation(false, tr("Could not inspect .deb: %1").arg(meta.error));
        return;
    }

    appendLog(QString("Detected .deb package: %1 (slug=%2, version=%3, arch=%4)\n")
                  .arg(meta.packageName, meta.slug, meta.version, meta.architecture));

    const QString gh = Parsers::parseGithubRepoReference(meta.homepage);

    if (op.installMode == "deb_pkg") {
        const QString spec = PackageInspector::generateRpmSpecFromDeb(QFileInfo(op.localPath).fileName(), meta);
        executeBuildRpmAndInstall(op, op.localPath, spec, meta.slug, meta.packageName, meta.version,
                                  meta.summary, meta.homepage, gh, {});
        return;
    }

    setBusy(true, tr("Extracting %1 to ~/.local/opt…").arg(meta.packageName), 0.55);
    const auto out = PackageInspector::installDebLocal(
        op.localPath, meta, op.addToMenu, op.menuCategory,
        [this](const QString &line) { appendLog(line); });
    if (!out.ok) {
        completeCurrentOperation(false, out.error);
        return;
    }

    const QString appId = op.type == PendingOp::Update && !op.id.isEmpty() ? op.id : ("deb:" + meta.slug);
    ParcelApp app = m_manifest.find(appId).value_or(ParcelApp{});
    app.id = appId;
    app.name = meta.slug;
    app.displayName = meta.packageName;
    app.source = op.source.isEmpty() ? QStringLiteral("local") : op.source;
    app.kind = QStringLiteral("deb");
    app.installMode = QStringLiteral("deb_local");
    app.repository = QStringLiteral("deb");
    app.description = meta.summary;
    app.url = !meta.homepage.isEmpty() ? meta.homepage : op.url;
    app.downloadUrl = op.downloadUrl;
    app.githubRepo = !gh.isEmpty() ? gh : op.githubRepo;
    app.aurPkgbase = op.aurPkgbase;
    app.updateFeedUrl = op.updateFeedUrl;
    app.updateSourceLabel = op.updateSourceLabel;
    app.installedVersion = !meta.version.isEmpty() ? meta.version : op.version;
    app.latestVersion = app.installedVersion;
    app.binaryPath = out.installPath;
    app.localPath = op.localPath;
    app.symlinkPath = out.symlinkPath;
    app.desktopPath = out.desktopPath;
    app.inMenu = !out.desktopPath.isEmpty();
    app.menuCategory = out.menuCategory;
    app.assetName = QFileInfo(op.localPath).fileName();
    app.updateAvailable = false;
    app.updateNote = tr("Up to date");
    app.missingFromSystem = false;
    if (app.installedAt.isEmpty())
        app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    m_manifest.upsert(app);
    m_manifest.save();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    const QString msg = op.type == PendingOp::Update
                            ? tr("Updated %1 to %2").arg(app.displayName, app.installedVersion)
                            : tr("Installed %1 %2").arg(app.displayName, app.installedVersion);
    showToast(msg, false, true, tr("Parcel: Installed"));
    completeCurrentOperation(true, msg);
    checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
}

void Backend::executeLocalRpmInstall(const PendingOp &op) {
    setBusy(true, tr("Inspecting .rpm %1…").arg(QFileInfo(op.localPath).fileName()), 0.15);
    const auto meta = PackageInspector::inspectRpm(op.localPath);
    if (!meta.valid) {
        completeCurrentOperation(false, tr("Could not inspect .rpm: %1").arg(meta.error));
        return;
    }

    appendLog(QString("Detected .rpm package: %1 (slug=%2, version=%3, arch=%4)\n")
                  .arg(meta.packageName, meta.slug, meta.version, meta.architecture));

    const QString gh = Parsers::parseGithubRepoReference(meta.homepage);

    if (op.installMode == "rpm_pkg") {
        const QString pkgbuild = PackageInspector::generatePkgbuildFromRpm(QFileInfo(op.localPath).fileName(), meta);
        executeBuildArchPkgAndInstall(op, op.localPath, pkgbuild, meta.slug, meta.packageName, meta.version,
                                      meta.summary, meta.homepage, gh, {});
        return;
    }

    setBusy(true, tr("Extracting %1 to ~/.local/opt…").arg(meta.packageName), 0.55);
    const auto out = PackageInspector::installRpmLocal(
        op.localPath, meta, op.addToMenu, op.menuCategory,
        [this](const QString &line) { appendLog(line); });
    if (!out.ok) {
        completeCurrentOperation(false, out.error);
        return;
    }

    const QString appId = op.type == PendingOp::Update && !op.id.isEmpty() ? op.id : ("rpm:" + meta.slug);
    ParcelApp app = m_manifest.find(appId).value_or(ParcelApp{});
    app.id = appId;
    app.name = meta.slug;
    app.displayName = meta.packageName;
    app.source = op.source.isEmpty() ? QStringLiteral("local") : op.source;
    app.kind = QStringLiteral("rpm");
    app.installMode = QStringLiteral("rpm_local");
    app.repository = QStringLiteral("rpm");
    app.description = meta.summary;
    app.url = !meta.homepage.isEmpty() ? meta.homepage : op.url;
    app.downloadUrl = op.downloadUrl;
    app.githubRepo = !gh.isEmpty() ? gh : op.githubRepo;
    app.aurPkgbase = op.aurPkgbase;
    app.updateFeedUrl = op.updateFeedUrl;
    app.updateSourceLabel = op.updateSourceLabel;
    app.installedVersion = !meta.version.isEmpty() ? meta.version : op.version;
    app.latestVersion = app.installedVersion;
    app.binaryPath = out.installPath;
    app.localPath = op.localPath;
    app.symlinkPath = out.symlinkPath;
    app.desktopPath = out.desktopPath;
    app.inMenu = !out.desktopPath.isEmpty();
    app.menuCategory = out.menuCategory;
    app.assetName = QFileInfo(op.localPath).fileName();
    app.updateAvailable = false;
    app.updateNote = tr("Up to date");
    app.missingFromSystem = false;
    if (app.installedAt.isEmpty())
        app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    m_manifest.upsert(app);
    m_manifest.save();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    const QString msg = op.type == PendingOp::Update
                            ? tr("Updated %1 to %2").arg(app.displayName, app.installedVersion)
                            : tr("Installed %1 %2").arg(app.displayName, app.installedVersion);
    showToast(msg, false, true, tr("Parcel: Installed"));
    completeCurrentOperation(true, msg);
    checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
}

void Backend::executeBuildArchPkgAndInstall(const PendingOp &op, const QString &sourcePath,
                                            const QString &pkgbuildText, const QString &pkgName,
                                            const QString &displayName, const QString &version,
                                            const QString &summary, const QString &homepage,
                                            const QString &githubRepo, const QString &updateFeedUrl) {
    const QString makepkg = QStandardPaths::findExecutable("makepkg");
    if (makepkg.isEmpty()) {
        completeCurrentOperation(false, tr("makepkg is not installed; use Local (~/.local/opt) install mode instead."));
        return;
    }

    const QString buildRoot = m_manifest.dataDir() + "/pkgbuild/" + pkgName;

    // Preserve previous built .pkg.tar.* for 1-click rollback before wiping buildRoot.
    QString rollbackPkgPath;
    QString rollbackVer;
    if (QDir(buildRoot).exists()) {
        const QFileInfoList prevBuilt = QDir(buildRoot).entryInfoList({"*.pkg.tar.*"}, QDir::Files, QDir::Time);
        if (!prevBuilt.isEmpty()) {
            const QString rbDir = m_manifest.dataDir() + "/rollback/" + pkgName;
            QDir(rbDir).removeRecursively();
            if (QDir().mkpath(rbDir)) {
                const QString dst = rbDir + "/" + prevBuilt.first().fileName();
                if (QFile::copy(prevBuilt.first().absoluteFilePath(), dst)) {
                    rollbackPkgPath = dst;
                    rollbackVer = m_systemPackages.value(pkgName);
                    if (rollbackVer.isEmpty()) {
                        const auto parsedPrev = Parsers::parseLocalPackageFile(dst);
                        rollbackVer = parsedPrev.version;
                    }
                    appendLog("Saved rollback package: " + dst + "\n");
                }
            }
        }
    }

    QDir(buildRoot).removeRecursively();
    if (!QDir().mkpath(buildRoot)) {
        completeCurrentOperation(false, tr("Could not create build directory %1").arg(buildRoot));
        return;
    }

    const QString stagedSrc = buildRoot + "/" + QFileInfo(sourcePath).fileName();
    QFile::remove(stagedSrc);
    if (!QFile::link(sourcePath, stagedSrc) && !QFile::copy(sourcePath, stagedSrc)) {
        completeCurrentOperation(false, tr("Could not stage %1 for makepkg").arg(sourcePath));
        return;
    }

    QSaveFile pbFile(buildRoot + "/PKGBUILD");
    if (!pbFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        pbFile.write(pkgbuildText.toUtf8()) < 0 || !pbFile.commit()) {
        completeCurrentOperation(false, tr("Could not write PKGBUILD in %1").arg(buildRoot));
        return;
    }

    setBusy(true, tr("Building native Arch package for %1…").arg(displayName), 0.35, tr("Running makepkg…"));
    appendLog("Generated PKGBUILD in " + buildRoot + "\n");

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setWorkingDirectory(buildRoot);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), true);
    });

    connect(m_activeProcess, &QProcess::finished, this, [=](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), true);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        if (status != QProcess::NormalExit || code != 0) {
            completeCurrentOperation(false, tr("makepkg failed for %1 (exit %2). Check Activity Log.").arg(displayName).arg(code));
            return;
        }

        // Automatically scan extracted ELF binaries to populate real Arch depends=() in PKGBUILD & .PKGINFO!
        const QString pkgStageDir = buildRoot + "/pkg/" + pkgName;
        if (QDir(pkgStageDir).exists()) {
            const auto elfRep = PackageInspector::detectElfDependencies(pkgStageDir);
            if (elfRep.scanned && elfRep.elfFileCount > 0) {
                if (!elfRep.archDepends.isEmpty()) {
                    appendLog(QString("Detected %1 Arch runtime dependencies from %2 ELF binaries: %3\n")
                                  .arg(elfRep.archDepends.size())
                                  .arg(elfRep.elfFileCount)
                                  .arg(elfRep.archDepends.join(", ")));
                    QFile pbIn(buildRoot + "/PKGBUILD");
                    if (pbIn.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        const QString updatedPb = PackageInspector::injectDependsIntoPkgbuild(
                            QString::fromUtf8(pbIn.readAll()), elfRep.archDepends);
                        pbIn.close();
                        QSaveFile pbOut(buildRoot + "/PKGBUILD");
                        if (pbOut.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                            pbOut.write(updatedPb.toUtf8()) >= 0 && pbOut.commit()) {
                            QProcess repkg;
                            repkg.setWorkingDirectory(buildRoot);
                            repkg.start(makepkg, {"-fdR", "--noconfirm"});
                            if (repkg.waitForFinished(30000) && repkg.exitCode() == 0)
                                appendLog("Repackaged with detected Arch depends=() in .PKGINFO\n");
                        }
                    }
                }
                if (!elfRep.missingLibraries.isEmpty()) {
                    appendLog("WARNING: Unresolved shared libraries detected: " + elfRep.missingLibraries.join(", ") + "\n");
                }
            }
        }

        const QFileInfoList built = QDir(buildRoot).entryInfoList({"*.pkg.tar.*"}, QDir::Files, QDir::Time);
        if (built.isEmpty()) {
            completeCurrentOperation(false, tr("makepkg finished, but no .pkg.tar.* package was produced."));
            return;
        }

        PendingOp installPkgOp = op;
        const QString idPrefix = (op.kind == "deb" || op.kind == "rpm" || op.kind == "appimage")
                                     ? (op.kind + ":")
                                     : QStringLiteral("archive:");
        installPkgOp.id = idPrefix + pkgName;
        installPkgOp.name = pkgName;
        installPkgOp.displayName = displayName;
        installPkgOp.packageId = pkgName;
        installPkgOp.source = "local-pkg";
        installPkgOp.repository = op.kind;
        installPkgOp.version = version;
        installPkgOp.description = summary;
        installPkgOp.url = homepage;
        installPkgOp.githubRepo = githubRepo;
        installPkgOp.updateFeedUrl = updateFeedUrl;
        installPkgOp.localPath = built.first().absoluteFilePath();
        installPkgOp.origLocalPath = op.origLocalPath.isEmpty() ? sourcePath : op.origLocalPath;
        installPkgOp.pkgbuildPath = buildRoot;
        installPkgOp.previousPkgPath = rollbackPkgPath;
        installPkgOp.previousVersion = rollbackVer;
        installPkgOp.needsSudo = true;
        appendLog("Built native Arch package: " + installPkgOp.localPath + "\n");
        executePacmanOrYay(installPkgOp);
    });

    appendLog("$ makepkg -fd --noconfirm\n");
    m_activeProcess->start(makepkg, {"-fd", "--noconfirm"});
}

void Backend::executeShellScriptInstall(const PendingOp &op) {
    const QFileInfo fi(op.localPath);
    if (!fi.exists() || !fi.isFile()) {
        completeCurrentOperation(false, tr("Installer script not found: %1").arg(op.localPath));
        return;
    }
    QFile::setPermissions(fi.absoluteFilePath(), QFile::permissions(fi.absoluteFilePath()) | QFile::ExeOwner);

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
    });

    connect(m_activeProcess, &QProcess::finished, this, [this, op](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        if (status != QProcess::NormalExit || code != 0) {
            completeCurrentOperation(false, tr("Installer script failed (exit %1). Check Activity Log.").arg(code));
            return;
        }
        const QString msg = tr("Completed installer script %1").arg(op.displayName);
        showToast(msg, false, true, tr("Parcel: Script Complete"));
        completeCurrentOperation(true, msg);
    });

    appendLog("$ bash " + fi.absoluteFilePath() + "\n");
    m_activeProcess->start("/bin/bash", {fi.absoluteFilePath()});
}

void Backend::executeMaintenanceOperation(const PendingOp &op) {
    QString program = op.maintenanceCommand;
    QStringList args = op.maintenanceArgs;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const bool useAskpass = m_askpass.isActive();

    if (op.needsSudo) {
        const QString sudo = QStandardPaths::findExecutable("sudo");
        if (sudo.isEmpty()) {
            completeCurrentOperation(false, tr("sudo was not found on this system"));
            return;
        }
        QStringList sudoArgs;
        if (useAskpass) {
            env.insert("SUDO_ASKPASS", QCoreApplication::applicationFilePath());
            env.insert("PARCEL_ASKPASS_SOCKET", m_askpass.socketPath());
            sudoArgs << "-A";
        }
        sudoArgs << program << args;
        program = sudo;
        args = sudoArgs;
    }

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setProcessEnvironment(env);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
    });

    connect(m_activeProcess, &QProcess::finished, this, [this, op](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), false);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        refreshMaintenanceInfo();
        if (status != QProcess::NormalExit || code != 0) {
            completeCurrentOperation(false, tr("%1 failed (exit %2). Check Activity Log.").arg(op.displayName).arg(code));
            return;
        }
        reconcileSystemState();
        const QString msg = tr("Completed: %1").arg(op.displayName);
        showToast(msg, false, true, tr("Parcel: Maintenance"));
        completeCurrentOperation(true, msg);
    });

    appendLog("$ " + program + " " + args.join(' ') + "\n");
    m_activeProcess->start(program, args);
}

void Backend::executeLocalAppImageInstall(const PendingOp &op) {
    const QFileInfo srcInfo(op.localPath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        completeCurrentOperation(false, tr("AppImage not found: %1").arg(op.localPath));
        return;
    }

    const QString slug = Parsers::sanitizeSlug(op.name);
    if (op.installMode == "appimage_pkg") {
        const QString version = op.version.isEmpty() ? QStringLiteral("1.0.0") : op.version;
        const QString display = op.displayName.isEmpty() ? slug : op.displayName;
        QString summary = op.description;
        if (summary.isEmpty() || summary.startsWith("AppImage in ") || summary.startsWith("Local "))
            summary = display + QStringLiteral(" (converted from AppImage)");
        const QString spec = PackageInspector::generateRpmSpecFromAppImage(
            srcInfo.fileName(), slug, display, version, summary, op.url, op.menuCategory);
        executeBuildRpmAndInstall(op, srcInfo.absoluteFilePath(), spec, slug,
                                  display, version, summary, op.url, op.githubRepo, op.updateFeedUrl);
        return;
    }

    const QString appDir = m_manifest.dataDir() + "/apps/" + slug;
    if (!QDir().mkpath(appDir)) {
        completeCurrentOperation(false, tr("Could not create directory %1").arg(appDir));
        return;
    }

    const QString fileName = srcInfo.fileName();
    const QString targetPath = appDir + "/" + fileName;
    appendLog("Installing AppImage from " + srcInfo.absoluteFilePath() + "\n");

    if (QFileInfo(targetPath).exists() && srcInfo.canonicalFilePath() == QFileInfo(targetPath).canonicalFilePath()) {
        finalizeAppImageInstall(op, targetPath, fileName, op.version, {});
        return;
    }

    m_downloadPartPath = targetPath + ".part";
    QFile::remove(m_downloadPartPath);

    m_copySourceFile = new QFile(srcInfo.absoluteFilePath(), this);
    if (!m_copySourceFile->open(QIODevice::ReadOnly)) {
        const QString err = m_copySourceFile->errorString();
        m_copySourceFile->deleteLater();
        m_copySourceFile = nullptr;
        completeCurrentOperation(false, tr("Could not read %1: %2").arg(srcInfo.fileName(), err));
        return;
    }

    m_downloadFile = new QFile(m_downloadPartPath, this);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = m_downloadFile->errorString();
        m_copySourceFile->close();
        m_copySourceFile->deleteLater();
        m_copySourceFile = nullptr;
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
        completeCurrentOperation(false, tr("Could not write %1: %2").arg(m_downloadPartPath, err));
        return;
    }

    const qint64 totalBytes = srcInfo.size();
    setBusy(true, m_busyAction, 0.0,
            totalBytes > 0 ? ("0 B / " + Parsers::formatByteSize(totalBytes)) : tr("Copying AppImage…"));

    m_copyTimer = new QTimer(this);
    m_copyTimer->setInterval(0);
    connect(m_copyTimer, &QTimer::timeout, this, [this, op, targetPath, fileName, totalBytes]() {
        if (!m_copySourceFile || !m_downloadFile)
            return;

        constexpr qint64 kChunkBytes = 1024 * 1024;
        const QByteArray chunk = m_copySourceFile->read(kChunkBytes);
        if (!chunk.isEmpty()) {
            if (m_downloadFile->write(chunk) != chunk.size()) {
                const QString err = m_downloadFile->errorString();
                if (QTimer *t = std::exchange(m_copyTimer, nullptr)) { t->stop(); t->deleteLater(); }
                if (QFile *src = std::exchange(m_copySourceFile, nullptr)) { src->close(); src->deleteLater(); }
                if (QFile *dst = std::exchange(m_downloadFile, nullptr)) { dst->close(); dst->deleteLater(); }
                QFile::remove(m_downloadPartPath);
                m_downloadPartPath.clear();
                completeCurrentOperation(false, tr("Could not copy %1: %2").arg(fileName, err));
                return;
            }
        }

        const qint64 copied = m_copySourceFile->pos();
        if (totalBytes > 0) {
            const double ratio = std::clamp(static_cast<double>(copied) / static_cast<double>(totalBytes), 0.0, 0.99);
            setBusy(true, m_busyAction, ratio,
                    Parsers::formatByteSize(copied) + " / " + Parsers::formatByteSize(totalBytes));
        }

        if (!m_copySourceFile->atEnd())
            return;

        if (QTimer *t = std::exchange(m_copyTimer, nullptr)) { t->stop(); t->deleteLater(); }
        if (QFile *src = std::exchange(m_copySourceFile, nullptr)) { src->close(); src->deleteLater(); }
        if (QFile *dst = std::exchange(m_downloadFile, nullptr)) { dst->flush(); dst->close(); dst->deleteLater(); }

        QFile::remove(targetPath);
        if (!QFile::rename(m_downloadPartPath, targetPath)) {
            QFile::remove(m_downloadPartPath);
            m_downloadPartPath.clear();
            completeCurrentOperation(false, tr("Could not finalize %1").arg(targetPath));
            return;
        }
        m_downloadPartPath.clear();

        finalizeAppImageInstall(op, targetPath, fileName, op.version, op.url);
    });
    m_copyTimer->start();
}

void Backend::finalizeAppImageInstall(const PendingOp &op, const QString &targetPath,
                                      const QString &assetName, const QString &version,
                                      const QString &htmlUrl) {
    const QString slug = Parsers::sanitizeSlug(op.name);
    const auto previous = m_manifest.find(op.id);
    if (previous.has_value() && !previous->binaryPath.isEmpty() && previous->binaryPath != targetPath)
        QFile::remove(previous->binaryPath);

    QFile::setPermissions(targetPath,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                          QFile::ReadGroup | QFile::ExeGroup |
                          QFile::ReadOther | QFile::ExeOther);

    // Expose on ~/.local/bin.
    const QString binDir = QDir::homePath() + "/.local/bin";
    QDir().mkpath(binDir);
    const QString symlinkPath = binDir + "/" + slug;
    QFile::remove(symlinkPath);
    QFile::link(targetPath, symlinkPath);

    // Best-effort icon extraction from the AppImage (matching fedora-app-finder).
    QString iconName = PackageInspector::extractAppImageIcon(targetPath, slug);
    if (iconName.isEmpty())
        iconName = QStringLiteral("parcel");
    else
        appendLog("Extracted AppImage icon: " + iconName + "\n");

    QString desktopPath;
    QString resolvedCategory;
    if (op.addToMenu) {
        const QString appsDir = QDir::homePath() + "/.local/share/applications";
        QDir().mkpath(appsDir);
        desktopPath = appsDir + "/parcel-" + slug + ".desktop";
        resolvedCategory = MenuManager::inferMenuCategory(op.displayName, op.description, {}, op.menuCategory);
        QSaveFile desktopFile(desktopPath);
        if (desktopFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            desktopFile.write(
                Parsers::desktopFileContents(slug, op.displayName, op.description, targetPath, iconName, resolvedCategory)
                    .toUtf8());
            desktopFile.commit();
            QFile::setPermissions(desktopPath,
                                  QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        }
        MenuManager::refreshDesktopCaches();
    }

    ParcelApp app = previous.value_or(ParcelApp{});
    app.id = op.id;
    app.name = op.name;
    app.displayName = op.displayName;
    app.source = op.source;
    app.kind = QStringLiteral("appimage");
    app.repository = op.repository;
    if (!op.description.isEmpty())
        app.description = op.description;
    app.url = htmlUrl.isEmpty() ? op.url : htmlUrl;
    if (!op.downloadUrl.isEmpty()) app.downloadUrl = op.downloadUrl;
    if (!op.githubRepo.isEmpty()) app.githubRepo = op.githubRepo;
    if (!op.aurPkgbase.isEmpty()) app.aurPkgbase = op.aurPkgbase;
    if (!op.updateFeedUrl.isEmpty()) app.updateFeedUrl = op.updateFeedUrl;
    if (!op.updateSourceLabel.isEmpty()) app.updateSourceLabel = op.updateSourceLabel;
    app.installedVersion = version;
    app.latestVersion = version;
    app.binaryPath = targetPath;
    app.localPath = op.localPath.isEmpty() ? targetPath : op.localPath;
    app.symlinkPath = symlinkPath;
    app.desktopPath = desktopPath;
    app.inMenu = !desktopPath.isEmpty();
    app.menuCategory = resolvedCategory;
    app.assetName = assetName;
    app.updateAvailable = false;
    app.updateNote = tr("Up to date");
    app.missingFromSystem = false;
    if (app.installedAt.isEmpty())
        app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    m_manifest.upsert(app);
    QString saveErr;
    if (!m_manifest.save(&saveErr))
        setError(saveErr);
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    appendLog("Installed to " + targetPath + "\n");
    const QString summary = version.isEmpty()
                                ? (op.type == PendingOp::Update
                                       ? tr("Updated %1").arg(op.displayName)
                                       : tr("Installed %1").arg(op.displayName))
                                : (op.type == PendingOp::Update
                                       ? tr("Updated %1 to %2").arg(op.displayName, version)
                                       : tr("Installed %1 %2").arg(op.displayName, version));
    showToast(summary, false, true, tr("Parcel: %1").arg(op.type == PendingOp::Update ? tr("Updated") : tr("Installed")));
    completeCurrentOperation(true, summary);
    checkForPreviousVersionsAfterInstall(app, op.origLocalPath.isEmpty() ? op.localPath : op.origLocalPath);
}

bool Backend::isPathOwnedByAnotherApp(const QString &excludeId, const QString &path, bool desktopPath) const {
    if (path.isEmpty())
        return false;
    const QString norm = QDir::cleanPath(path);
    const QString canon = QFileInfo(path).canonicalFilePath();
    for (const auto &other : m_manifest.apps()) {
        if (other.id == excludeId || other.missingFromSystem)
            continue;
        const QString p = desktopPath ? other.desktopPath : other.symlinkPath;
        if (p.isEmpty())
            continue;
        if (QDir::cleanPath(p) == norm)
            return true;
        if (!canon.isEmpty() && QFileInfo(p).canonicalFilePath() == canon)
            return true;
    }
    return false;
}

void Backend::checkForPreviousVersionsAfterInstall(const ParcelApp &newApp, const QString &sourceFilePath) {
    auto normalizeBaseSlug = [](QString raw) {
        QString s = Parsers::sanitizeSlug(raw);
        for (const QString &suf : {QStringLiteral("-bin"), QStringLiteral("-git"), QStringLiteral("-appimage")}) {
            if (s.endsWith(suf) && s.size() > suf.size()) {
                s.chop(suf.size());
                break;
            }
        }
        return s;
    };
    auto stripPkgrel = [](const QString &ver) {
        static const QRegularExpression relRe(R"(-\d+$)");
        QString out = ver.trimmed();
        out.remove(relRe);
        return out;
    };
    auto isWithinDir = [](const QString &filePath, const QString &dirPath) {
        if (filePath.isEmpty() || dirPath.isEmpty())
            return false;
        const QString dCanon = QFileInfo(dirPath).canonicalFilePath();
        const QString fCanon = QFileInfo(filePath).canonicalFilePath();
        if (dCanon.isEmpty() || fCanon.isEmpty())
            return false;
        return fCanon.startsWith(dCanon + "/");
    };

    const QString newBase = normalizeBaseSlug(newApp.name);
    const QString newDispBase = normalizeBaseSlug(newApp.displayName);
    if (newBase.isEmpty() && newDispBase.isEmpty())
        return;

    // Auto-prevent duplicate launcher entries: remove any broken or orphaned user .desktop entries for this app.
    if (!newApp.desktopPath.isEmpty()) {
        const auto newFields = MenuManager::parseDesktopFile(newApp.desktopPath);
        const QStringList dupes = MenuManager::findDuplicateUserEntries(
            newApp.desktopPath, newApp.displayName, Parsers::sanitizeSlug(newApp.name),
            newFields.value("StartupWMClass"));
        bool removedAnyDupe = false;
        for (const QString &dp : dupes) {
            const auto df = MenuManager::parseDesktopFile(dp);
            const bool broken = !MenuManager::isDesktopExecValid(df.value("Exec"));
            const bool ownedByActive = isPathOwnedByAnotherApp(newApp.id, dp, true);
            if (broken || !ownedByActive) {
                if (MenuManager::removeMenuEntry(dp, {}, false)) {
                    appendLog("Auto-removed duplicate/stale launcher entry: " + dp + "\n");
                    removedAnyDupe = true;
                }
            }
        }
        if (removedAnyDupe)
            MenuManager::refreshDesktopCaches();
    }
    scanDuplicateMenuEntries();

    const QString newBinCanon = !newApp.binaryPath.isEmpty() ? QFileInfo(newApp.binaryPath).canonicalFilePath() : QString();
    const QString newLocalCanon = !newApp.localPath.isEmpty() ? QFileInfo(newApp.localPath).canonicalFilePath() : QString();
    const QString newSrcCanon = !sourceFilePath.isEmpty() ? QFileInfo(sourceFilePath).canonicalFilePath() : QString();
    const QString newUpstreamVer = stripPkgrel(newApp.installedVersion);

    PreviousVersionPlan plan;
    plan.newAppId = newApp.id;
    plan.newAppName = newApp.displayName.isEmpty() ? newApp.name : newApp.displayName;
    plan.newDesktopPath = newApp.desktopPath;

    QStringList bulletLines;
    QSet<QString> coveredPacmanPkgs;
    QSet<QString> coveredDownloads;
    QSet<QString> coveredDesktops;
    if (!newApp.packageId.isEmpty())
        coveredPacmanPkgs.insert(newApp.packageId);
    coveredPacmanPkgs.insert(newApp.name);

    // 1. Check other tracked apps in Parcel's manifest with the same normalized base app name.
    for (const auto &other : m_manifest.apps()) {
        if (other.id == newApp.id)
            continue;
        const QString oBase = normalizeBaseSlug(other.name);
        const QString oDispBase = normalizeBaseSlug(other.displayName);
        const bool baseMatch = (!newBase.isEmpty() && (oBase == newBase || oDispBase == newBase)) ||
                               (!newDispBase.isEmpty() && (oBase == newDispBase || oDispBase == newDispBase));
        if (!baseMatch)
            continue;

        const QString oBinCanon = !other.binaryPath.isEmpty() ? QFileInfo(other.binaryPath).canonicalFilePath() : QString();
        if (!newBinCanon.isEmpty() && !oBinCanon.isEmpty() && oBinCanon == newBinCanon)
            continue;

        plan.manifestAppIds.append(other.id);
        if (!other.packageId.isEmpty())
            coveredPacmanPkgs.insert(other.packageId);
        coveredPacmanPkgs.insert(other.name);

        const QString verTag = other.installedVersion.isEmpty() ? QString() : (" " + other.installedVersion);
        const QString modeTag = other.installMode.isEmpty() || other.installMode == "default"
                                    ? (other.kind.isEmpty() ? other.source : other.kind)
                                    : other.installMode;
        if (other.missingFromSystem) {
            bulletLines.append(tr("• Clean up replaced entry: %1%2 (%3)").arg(other.displayName, verTag, modeTag));
        } else {
            bulletLines.append(tr("• Uninstall %1%2 (%3) and remove its menu entry").arg(other.displayName, verTag, modeTag));
        }

        if (!other.desktopPath.isEmpty() &&
            other.desktopPath != newApp.desktopPath &&
            MenuManager::isUserDesktopEntry(other.desktopPath) &&
            !coveredDesktops.contains(other.desktopPath)) {
            plan.staleDesktopPaths.append(other.desktopPath);
            coveredDesktops.insert(other.desktopPath);
        }

        if (!other.localPath.isEmpty() && QFileInfo::exists(other.localPath) &&
            isWithinDir(other.localPath, m_downloadsDir)) {
            const QString canon = QFileInfo(other.localPath).canonicalFilePath();
            if (canon != newSrcCanon && canon != newLocalCanon && canon != newBinCanon &&
                !coveredDownloads.contains(canon)) {
                plan.downloadFilePaths.append(other.localPath);
                coveredDownloads.insert(canon);
                bulletLines.append(tr("• Delete old download: %1").arg(QFileInfo(other.localPath).fileName()));
            }
        }
    }

    // 2. Check untracked installed pacman package variants still present on the system (e.g. foo-bin when local AppImage was installed).
    for (auto it = m_systemPackages.cbegin(); it != m_systemPackages.cend(); ++it) {
        const QString pkg = it.key();
        if (coveredPacmanPkgs.contains(pkg))
            continue;
        if (!newBase.isEmpty() && normalizeBaseSlug(pkg) == newBase) {
            plan.untrackedPacmanPkgs.append(pkg);
            coveredPacmanPkgs.insert(pkg);
            bulletLines.append(tr("• Uninstall system package %1 (%2) via pacman").arg(pkg, it.value()));
        }
    }

    // 3. Check older installer files for the same app sitting in Downloads.
    QDir dlDir(m_downloadsDir);
    if (dlDir.exists()) {
        QFileInfoList candidates;
        for (const QFileInfo &entry : dlDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable)) {
            if (entry.fileName().startsWith('.'))
                continue;
            if (entry.isFile()) {
                candidates.append(entry);
            } else if (entry.isDir()) {
                QDir sub(entry.absoluteFilePath());
                for (const QFileInfo &subFi : sub.entryInfoList(QDir::Files | QDir::Readable)) {
                    if (!subFi.fileName().startsWith('.'))
                        candidates.append(subFi);
                }
            }
        }
        for (const QFileInfo &fi : candidates) {
            const QString canon = fi.canonicalFilePath();
            if (canon.isEmpty() || canon == newSrcCanon || canon == newLocalCanon || canon == newBinCanon ||
                coveredDownloads.contains(canon))
                continue;
            const auto info = Parsers::parseLocalPackageFile(fi.absoluteFilePath());
            if (!info.valid)
                continue;
            const QString fBase = normalizeBaseSlug(info.name);
            const bool nameMatch = (!newBase.isEmpty() && fBase == newBase) ||
                                   (!newDispBase.isEmpty() && fBase == newDispBase);
            if (!nameMatch)
                continue;

            const QString cmpNew = (info.kind == "pkg") ? newApp.installedVersion : newUpstreamVer;
            const bool strictlyOlder = !info.version.isEmpty() && !cmpNew.isEmpty() &&
                                       Parsers::compareVersions(info.version, cmpNew) < 0;
            if (strictlyOlder) {
                plan.downloadFilePaths.append(fi.absoluteFilePath());
                coveredDownloads.insert(canon);
                bulletLines.append(tr("• Delete old download: %1").arg(fi.fileName()));
            }
        }
    }

    if (plan.empty())
        return;

    plan.title = tr("Remove previous version of %1?").arg(plan.newAppName);
    const QString verSuffix = newApp.installedVersion.isEmpty() ? QString() : (" " + newApp.installedVersion);
    const bool hasInstalledPrev = !plan.manifestAppIds.isEmpty() || !plan.untrackedPacmanPkgs.isEmpty();
    const QString intro = hasInstalledPrev
                              ? tr("%1%2 was installed, and a previous version was not automatically overwritten. Remove the older version, menu entry, and downloads below?")
                                    .arg(plan.newAppName, verSuffix)
                              : tr("%1%2 was installed. Also remove the older version files from Downloads?")
                                    .arg(plan.newAppName, verSuffix);
    plan.body = intro + "\n\n" + bulletLines.join("\n");

    m_previousVersionPlan = plan;
    emit previousVersionPromptChanged();
}

void Backend::dismissPreviousVersionPrompt() {
    if (m_previousVersionPlan.empty())
        return;
    m_previousVersionPlan = {};
    emit previousVersionPromptChanged();
}

void Backend::confirmRemovePreviousVersion() {
    if (m_previousVersionPlan.empty())
        return;
    const PreviousVersionPlan plan = m_previousVersionPlan;
    m_previousVersionPlan = {};
    emit previousVersionPromptChanged();

    appendLog("\n=== Removing previous version of " + plan.newAppName + " ===\n");
    int removedCount = 0;

    // 1. Remove any stale user desktop entries not owned by the newly installed app or another surviving app.
    const QSet<QString> removingIds(plan.manifestAppIds.cbegin(), plan.manifestAppIds.cend());
    for (const QString &dp : plan.staleDesktopPaths) {
        if (dp == plan.newDesktopPath)
            continue;
        bool ownedBySurviving = false;
        const QString dpNorm = QDir::cleanPath(dp);
        for (const auto &app : m_manifest.apps()) {
            if (removingIds.contains(app.id) || app.missingFromSystem || app.desktopPath.isEmpty())
                continue;
            if (QDir::cleanPath(app.desktopPath) == dpNorm) {
                ownedBySurviving = true;
                break;
            }
        }
        if (ownedBySurviving)
            continue;
        if (MenuManager::isUserDesktopEntry(dp) && QFileInfo::exists(dp)) {
            if (MenuManager::removeMenuEntry(dp, {}, false)) {
                appendLog("Removed old launcher entry: " + dp + "\n");
                ++removedCount;
            }
        }
    }

    // 2. Remove older matching installer files from Downloads (strictly inside m_downloadsDir).
    const QString dlCanon = QFileInfo(m_downloadsDir).canonicalFilePath();
    for (const QString &fp : plan.downloadFilePaths) {
        const QFileInfo fi(fp);
        const QString fCanon = fi.canonicalFilePath();
        if (!dlCanon.isEmpty() && !fCanon.isEmpty() && fCanon.startsWith(dlCanon + "/") && fi.isFile()) {
            if (QFile::remove(fp)) {
                appendLog("Deleted old download: " + fp + "\n");
                ++removedCount;
            }
        }
    }

    // 3. Uninstall or clean up older tracked apps.
    bool queuedAsync = false;
    bool manifestChanged = false;
    for (const QString &oldId : plan.manifestAppIds) {
        const auto found = m_manifest.find(oldId);
        if (!found.has_value())
            continue;
        if (found->missingFromSystem) {
            m_manifest.remove(oldId);
            manifestChanged = true;
            ++removedCount;
            appendLog("Removed replaced manifest entry: " + oldId + "\n");
        } else {
            uninstallApp(oldId);
            queuedAsync = true;
        }
    }

    // 4. Uninstall older untracked system pacman package variants.
    for (const QString &pkg : plan.untrackedPacmanPkgs) {
        PendingOp op;
        op.type = PendingOp::Uninstall;
        op.id = "repo:" + pkg;
        op.name = pkg;
        op.displayName = pkg;
        op.source = QStringLiteral("repo");
        op.kind = QStringLiteral("repo");
        op.packageId = pkg;
        op.needsSudo = true;
        enqueueOperation(op);
        queuedAsync = true;
    }

    if (manifestChanged)
        m_manifest.save();
    MenuManager::refreshDesktopCaches();
    scanDuplicateMenuEntries();
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();

    if (!queuedAsync && removedCount > 0) {
        const QString msg = tr("Removed previous version files for %1").arg(plan.newAppName);
        setStatus(msg);
        showToast(msg, false, false);
    }
}

void Backend::executeAppImageUninstall(const PendingOp &op) {
    const auto found = m_manifest.find(op.id);
    if (!found.has_value()) {
        completeCurrentOperation(false, tr("%1 is not tracked by Parcel").arg(op.displayName));
        return;
    }

    const ParcelApp &app = *found;
    if (!app.symlinkPath.isEmpty() && !isPathOwnedByAnotherApp(app.id, app.symlinkPath, false))
        QFile::remove(app.symlinkPath);
    if (!app.desktopPath.isEmpty() && !isPathOwnedByAnotherApp(app.id, app.desktopPath, true))
        QFile::remove(app.desktopPath);
    if (!app.binaryPath.isEmpty()) {
        PackageInspector::cleanupLocalBinLinks(app.binaryPath, {}, [this](const QString &l) { appendLog(l); });
        const QString appDir = QFileInfo(app.binaryPath).absolutePath();
        const QString appsRoot = QDir(m_manifest.dataDir() + "/apps").absolutePath();
        if (appDir.startsWith(appsRoot + "/"))
            QDir(appDir).removeRecursively();
        else
            QFile::remove(app.binaryPath);
    }
    const QString slug = Parsers::sanitizeSlug(app.name);
    bool anotherUsesSlug = false;
    for (const auto &other : m_manifest.apps()) {
        if (other.id != app.id && !other.missingFromSystem && Parsers::sanitizeSlug(other.name) == slug) {
            anotherUsesSlug = true;
            break;
        }
    }
    if (!anotherUsesSlug)
        PackageInspector::cleanupUserIcons(slug, {}, [this](const QString &l) { appendLog(l); });
    MenuManager::refreshDesktopCaches();

    m_manifest.remove(app.id);
    QString saveErr;
    if (!m_manifest.save(&saveErr))
        setError(saveErr);
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    appendLog("Removed AppImage, icons, and launcher entry for " + op.displayName + "\n");
    const QString msg = tr("Uninstalled %1").arg(op.displayName);
    showToast(msg, false, true, tr("Parcel: Uninstalled"));
    completeCurrentOperation(true, msg);
}

void Backend::executeLocalOptUninstall(const PendingOp &op) {
    const auto found = m_manifest.find(op.id);
    if (!found.has_value()) {
        completeCurrentOperation(false, tr("%1 is not tracked by Parcel").arg(op.displayName));
        return;
    }

    const ParcelApp &app = *found;
    const QStringList extraDesktops = PackageInspector::uninstallLocalOptDir(
        Parsers::sanitizeSlug(app.name), app.binaryPath, {}, [this](const QString &l) { appendLog(l); });

    if (!app.symlinkPath.isEmpty() && !isPathOwnedByAnotherApp(app.id, app.symlinkPath, false))
        QFile::remove(app.symlinkPath);
    if (!app.desktopPath.isEmpty() && !isPathOwnedByAnotherApp(app.id, app.desktopPath, true))
        MenuManager::removeMenuEntry(app.desktopPath, {}, false);
    const QString userApps = QDir::homePath() + "/.local/share/applications";
    for (const QString &name : extraDesktops) {
        const QString candidate = QDir(userApps).filePath(name);
        if (!isPathOwnedByAnotherApp(app.id, candidate, true))
            MenuManager::removeMenuEntry(candidate, userApps, false);
    }
    MenuManager::refreshDesktopCaches();

    m_manifest.remove(app.id);
    QString saveErr;
    if (!m_manifest.save(&saveErr))
        setError(saveErr);
    notifyInstalledAppsChanged();
    rebuildSearchResults();
    refreshDownloads();
    const QString msg = tr("Uninstalled %1").arg(op.displayName);
    showToast(msg, false, true, tr("Parcel: Uninstalled"));
    completeCurrentOperation(true, msg);
}

void Backend::completeCurrentOperation(bool ok, const QString &summary) {
    if (ok && !summary.isEmpty())
        setStatus(summary);
    else if (!ok && !summary.isEmpty())
        setError(summary);

    m_hasCurrentOp = false;
    if (!ok) {
        m_opQueue.clear();
        m_askpass.stop();
        setBusy(false);
        emit operationFinished(false);
        return;
    }

    if (m_opQueue.isEmpty()) {
        m_askpass.stop();
        setBusy(false);
        emit operationFinished(true);
        return;
    }

    startNextOperation();
}

void Backend::cancelOperation() {
    m_opQueue.clear();
    if (QTimer *t = std::exchange(m_copyTimer, nullptr)) {
        t->stop();
        t->deleteLater();
    }
    if (QFile *src = std::exchange(m_copySourceFile, nullptr)) {
        src->close();
        src->deleteLater();
    }
    if (QProcess *proc = std::exchange(m_activeProcess, nullptr)) {
        proc->disconnect(this);
        const qint64 pid = proc->processId();
        if (pid <= 0 || ::kill(-static_cast<pid_t>(pid), SIGTERM) != 0)
            proc->terminate();
        if (!proc->waitForFinished(1500)) {
            if (pid > 0)
                ::kill(-static_cast<pid_t>(pid), SIGKILL);
            proc->kill();
            proc->waitForFinished(500);
        }
        proc->deleteLater();
    }
    if (QNetworkReply *reply = std::exchange(m_activeReply, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (QFile *file = std::exchange(m_downloadFile, nullptr)) {
        file->close();
        file->deleteLater();
    }
    if (!m_downloadPartPath.isEmpty()) {
        QFile::remove(m_downloadPartPath);
        m_downloadPartPath.clear();
    }
    m_processLineBuffer.clear();
    m_hasCurrentOp = false;
    m_askpass.stop();
    setBusy(false);
    setStatus(tr("Operation cancelled"));
}

// ---------------------------------------------------------------------------
// Shelly-inspired Fedora features
// ---------------------------------------------------------------------------

void Backend::toggleAppUpdateSelected(const QString &id, bool selected) {
    bool changed = false;
    for (auto &app : m_manifest.apps()) {
        if (app.id == id) {
            if (app.selectedForUpdate != selected) {
                app.selectedForUpdate = selected;
                changed = true;
            }
            break;
        }
    }
    if (changed) {
        m_manifest.save();
        notifyInstalledAppsChanged();
    }
}

void Backend::selectAllUpdates(bool selected) {
    bool changed = false;
    for (auto &app : m_manifest.apps()) {
        if (app.updateAvailable && !app.missingFromSystem && app.selectedForUpdate != selected) {
            app.selectedForUpdate = selected;
            changed = true;
        }
    }
    if (changed) {
        m_manifest.save();
        notifyInstalledAppsChanged();
    }
}

void Backend::updateSelected() {
    clearError();
    int queued = 0;
    for (const auto &app : m_manifest.apps()) {
        if (!app.updateAvailable || app.missingFromSystem || !app.selectedForUpdate || app.versionLocked)
            continue;
        if (m_skipFlatpakUpdates && (app.source == "flatpak" || app.kind == "flatpak"))
            continue;
        if (m_skipAppImageUpdates && app.kind == "appimage")
            continue;
        updateApp(app.id);
        ++queued;
    }
    if (queued == 0)
        setStatus(tr("No selected updates to install"));
}

void Backend::fetchDowngradeVersions(const QString &pkgName, const QString &installedVersion) {
    clearError();
    const int gen = ++m_downgradeGeneration;
    m_downgradeCandidates.clear();
    emit downgradeCandidatesChanged();

    if (m_asyncQueries) {
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self, gen, pkgName, installedVersion]() {
            const auto candidates = FedoraTools::queryDowngradeCandidates(pkgName, installedVersion);
            QVariantList out;
            out.reserve(candidates.size());
            for (const auto &c : candidates)
                out.append(c.toVariantMap());
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, gen, out]() {
                if (!self || gen != self->m_downgradeGeneration)
                    return;
                self->m_downgradeCandidates = out;
                emit self->downgradeCandidatesChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    const auto candidates = FedoraTools::queryDowngradeCandidates(pkgName, installedVersion);
    for (const auto &c : candidates)
        m_downgradeCandidates.append(c.toVariantMap());
    emit downgradeCandidatesChanged();
}

void Backend::downgradePackages(const QStringList &pkgSpecs) {
    clearError();
    QStringList clean;
    for (const QString &s : pkgSpecs) {
        const QString t = s.trimmed();
        if (!t.isEmpty())
            clean.append(t);
    }
    if (clean.isEmpty()) {
        setError(tr("Select at least one package to downgrade."));
        return;
    }
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:downgrade");
    op.name = clean.join(", ");
    op.displayName = tr("Downgrade %1").arg(clean.join(", "));
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = buildDnfArgs(QStringLiteral("downgrade"), clean);
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::toggleVersionLock(const QString &pkgName, bool locked) {
    clearError();
    const QString clean = pkgName.trimmed();
    if (clean.isEmpty())
        return;
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:versionlock:") + clean;
    op.name = clean;
    op.displayName = locked ? tr("Lock version of %1").arg(clean) : tr("Unlock version of %1").arg(clean);
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"versionlock", locked ? QStringLiteral("add") : QStringLiteral("delete"), clean};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::refreshRepositories() {
    if (m_asyncQueries) {
        if (m_loadingRepos)
            return;
        m_loadingRepos = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self]() {
            const auto repos = FedoraTools::queryRepositories();
            QVariantList out;
            out.reserve(repos.size());
            for (const auto &r : repos)
                out.append(r.toVariantMap());
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, out]() {
                if (!self)
                    return;
                self->m_loadingRepos = false;
                self->m_repositories = out;
                emit self->repositoriesChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    m_repositories.clear();
    for (const auto &r : FedoraTools::queryRepositories())
        m_repositories.append(r.toVariantMap());
    emit repositoriesChanged();
}

void Backend::setRepositoryEnabled(const QString &repoId, bool enabled) {
    clearError();
    const QString clean = repoId.trimmed();
    if (clean.isEmpty())
        return;
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:repo:") + clean;
    op.name = clean;
    op.displayName = enabled ? tr("Enable repository %1").arg(clean) : tr("Disable repository %1").arg(clean);
    op.maintenanceCommand = dnf;
    if (FedoraTools::isDnf5(dnf)) {
        op.maintenanceArgs = {"config-manager", "setopt", QString("%1.enabled=%2").arg(clean, enabled ? "1" : "0")};
    } else {
        op.maintenanceArgs = {"config-manager", enabled ? QStringLiteral("--set-enabled") : QStringLiteral("--set-disabled"), clean};
    }
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::enableCoprRepo(const QString &ownerProject) {
    clearError();
    const QString clean = ownerProject.trimmed();
    if (!clean.contains('/')) {
        setError(tr("Enter a COPR project in 'owner/project' format."));
        return;
    }
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:copr-enable:") + clean;
    op.name = clean;
    op.displayName = tr("Enable COPR %1").arg(clean);
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"copr", "enable", "-y", clean};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::disableCoprRepo(const QString &ownerProject) {
    clearError();
    const QString clean = ownerProject.trimmed();
    if (clean.isEmpty())
        return;
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:copr-disable:") + clean;
    op.name = clean;
    op.displayName = tr("Disable COPR %1").arg(clean);
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"copr", "disable", "-y", clean};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::installRpmFusion(bool freeRepo, bool nonfreeRepo) {
    clearError();
    QStringList urls;
    if (freeRepo) urls << FedoraTools::rpmFusionFreeUrl();
    if (nonfreeRepo) urls << FedoraTools::rpmFusionNonfreeUrl();
    if (urls.isEmpty())
        return;
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:rpmfusion");
    op.name = QStringLiteral("rpmfusion");
    op.displayName = tr("Install RPM Fusion repositories (Fedora %1)").arg(FedoraTools::fedoraReleaseVersion());
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = buildDnfArgs(QStringLiteral("install"), urls);
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::refreshDnfHistory() {
    if (m_asyncQueries) {
        if (m_loadingHistory)
            return;
        m_loadingHistory = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self]() {
            const auto entries = FedoraTools::queryDnfHistory(30);
            QVariantList out;
            out.reserve(entries.size());
            for (const auto &e : entries)
                out.append(e.toVariantMap());
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, out]() {
                if (!self)
                    return;
                self->m_loadingHistory = false;
                self->m_dnfHistory = out;
                emit self->dnfHistoryChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    m_dnfHistory.clear();
    for (const auto &e : FedoraTools::queryDnfHistory(30))
        m_dnfHistory.append(e.toVariantMap());
    emit dnfHistoryChanged();
}

void Backend::undoDnfTransaction(int txId) {
    clearError();
    if (txId <= 0)
        return;
    const QString dnf = FedoraTools::findDnfBinary();
    if (dnf.isEmpty()) {
        setError(tr("dnf was not found on this system."));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:history-undo:") + QString::number(txId);
    op.name = QString::number(txId);
    op.displayName = tr("Undo DNF transaction #%1").arg(txId);
    op.maintenanceCommand = dnf;
    op.maintenanceArgs = {"history", "undo", QString::number(txId), "-y"};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::refreshRpmConfigDiffs() {
    if (m_asyncQueries) {
        if (m_loadingConfigDiffs)
            return;
        m_loadingConfigDiffs = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self]() {
            const auto entries = FedoraTools::scanRpmConfigDiffs();
            QVariantList out;
            out.reserve(entries.size());
            for (const auto &e : entries)
                out.append(e.toVariantMap());
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, out]() {
                if (!self)
                    return;
                self->m_loadingConfigDiffs = false;
                self->m_rpmConfigDiffs = out;
                emit self->rpmConfigDiffsChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    m_rpmConfigDiffs.clear();
    for (const auto &e : FedoraTools::scanRpmConfigDiffs())
        m_rpmConfigDiffs.append(e.toVariantMap());
    emit rpmConfigDiffsChanged();
}

void Backend::repairRpmDb() {
    clearError();
    const QString rpm = QStandardPaths::findExecutable("rpm");
    if (rpm.isEmpty()) {
        setError(tr("rpm was not found on this system."));
        return;
    }
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:rebuilddb");
    op.name = QStringLiteral("rpmdb");
    op.displayName = tr("Rebuild RPM database (rpm --rebuilddb)");
    op.maintenanceCommand = rpm;
    op.maintenanceArgs = {"--rebuilddb"};
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::clearStaleDnfLocks() {
    clearError();
    const QStringList locks = FedoraTools::detectStaleLocks();
    if (locks.isEmpty()) {
        setStatus(tr("No stale DNF/RPM lock files detected"));
        showToast(tr("No stale lock files found"), false, false);
        return;
    }
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:clear-locks");
    op.name = QStringLiteral("locks");
    op.displayName = tr("Remove %n stale lock file(s)", "", locks.size());
    op.maintenanceCommand = QStringLiteral("/bin/rm");
    op.maintenanceArgs = QStringList{"-f"} + locks;
    op.needsSudo = true;
    enqueueOperation(op);
}

void Backend::cleanFlatpakUnused() {
    clearError();
    const QString flatpak = QStandardPaths::findExecutable("flatpak");
    if (flatpak.isEmpty()) {
        setError(tr("flatpak is not installed on this system."));
        return;
    }
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:flatpak-unused");
    op.name = QStringLiteral("flatpak");
    op.displayName = tr("Remove unused Flatpak runtimes");
    op.maintenanceCommand = flatpak;
    op.maintenanceArgs = {"uninstall", "--unused", "-y"};
    op.needsSudo = false;
    enqueueOperation(op);
}

void Backend::refreshFirmware() {
    if (m_asyncQueries) {
        if (m_loadingFirmware)
            return;
        m_loadingFirmware = true;
        QPointer<Backend> self(this);
        QThread *worker = QThread::create([self]() {
            QString err;
            const auto devs = FedoraTools::queryFirmwareDevices(&err);
            QVariantList out;
            out.reserve(devs.size());
            for (const auto &d : devs)
                out.append(d.toVariantMap());
            if (!self)
                return;
            QMetaObject::invokeMethod(self, [self, out, err]() {
                if (!self)
                    return;
                self->m_loadingFirmware = false;
                self->m_firmwareDevices = out;
                self->m_firmwareError = err;
                emit self->firmwareChanged();
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }

    m_firmwareDevices.clear();
    m_firmwareError.clear();
    QString err;
    const auto devs = FedoraTools::queryFirmwareDevices(&err);
    if (!err.isEmpty())
        m_firmwareError = err;
    for (const auto &d : devs)
        m_firmwareDevices.append(d.toVariantMap());
    emit firmwareChanged();
}

void Backend::refreshFirmwareMetadata() {
    clearError();
    const QString fwupdmgr = QStandardPaths::findExecutable("fwupdmgr");
    if (fwupdmgr.isEmpty()) {
        setError(tr("fwupdmgr is not installed (install the 'fwupd' package)."));
        return;
    }
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:fwupd-refresh");
    op.name = QStringLiteral("fwupd");
    op.displayName = tr("Refresh LVFS firmware metadata");
    op.maintenanceCommand = fwupdmgr;
    op.maintenanceArgs = {"refresh", "--force"};
    op.needsSudo = false;
    enqueueOperation(op);
}

void Backend::updateFirmware(const QString &deviceId) {
    clearError();
    const QString fwupdmgr = QStandardPaths::findExecutable("fwupdmgr");
    if (fwupdmgr.isEmpty()) {
        setError(tr("fwupdmgr is not installed (install the 'fwupd' package)."));
        return;
    }
    PendingOp op;
    op.type = PendingOp::Maintenance;
    op.id = QStringLiteral("maintenance:fwupd-update");
    op.name = deviceId.isEmpty() ? QStringLiteral("firmware") : deviceId;
    op.displayName = deviceId.isEmpty() ? tr("Update all device firmware") : tr("Update device firmware");
    op.maintenanceCommand = fwupdmgr;
    op.maintenanceArgs = deviceId.trimmed().isEmpty()
                             ? QStringList{"update", "-y"}
                             : QStringList{"update", "-y", deviceId.trimmed()};
    op.needsSudo = false;
    enqueueOperation(op);
}

bool Backend::saveAppLaunchOptions(const QString &id, const QString &launchEnv, const QString &launchArgs) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return false;
    ParcelApp app = *found;
    if (app.desktopPath.isEmpty() || !QFileInfo::exists(app.desktopPath)) {
        setError(tr("Add %1 to the app launcher first before saving launch options.").arg(app.displayName));
        return false;
    }
    const auto res = MenuManager::setLaunchOptions(app.desktopPath, launchEnv, launchArgs);
    if (!res.ok) {
        setError(res.error);
        return false;
    }
    app.desktopPath = res.desktopPath;
    app.launchEnv = launchEnv.trimmed();
    app.launchArgs = launchArgs.trimmed();
    m_manifest.upsert(app);
    m_manifest.save();
    notifyInstalledAppsChanged();
    const QString msg = tr("Saved launch options for %1").arg(app.displayName);
    setStatus(msg);
    showToast(msg, false, false);
    return true;
}

QString Backend::readAppSpec(const QString &id) const {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return {};
    if (!found->specPath.isEmpty()) {
        const QFileInfoList specs = QDir(found->specPath).entryInfoList({"*.spec"}, QDir::Files);
        if (!specs.isEmpty()) {
            QFile f(specs.first().absoluteFilePath());
            if (f.open(QIODevice::ReadOnly | QIODevice::Text))
                return QString::fromUtf8(f.readAll());
        }
    }
    return readAppPkgbuild(id);
}

bool Backend::saveAppSpec(const QString &id, const QString &contents) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return false;
    if (found->specPath.isEmpty())
        return saveAppPkgbuild(id, contents);
    const QFileInfoList specs = QDir(found->specPath).entryInfoList({"*.spec"}, QDir::Files);
    const QString spPath = specs.isEmpty()
                               ? QDir(found->specPath).filePath(Parsers::sanitizeSlug(found->name) + ".spec")
                               : specs.first().absoluteFilePath();
    QSaveFile f(spPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        f.write(contents.toUtf8()) < 0 || !f.commit()) {
        setError(tr("Could not save %1").arg(spPath));
        return false;
    }
    appendLog("Updated RPM spec: " + spPath + "\n");
    setStatus(tr("Saved RPM .spec changes"));
    return true;
}

QString Backend::previewSpecForItem(const QVariantMap &item,
                                    const QString &installMode,
                                    const QString &menuCategory) const {
    const QString filePath = item.value("filePath", item.value("localPath")).toString();
    const QString kind = item.value("kind").toString();
    const QString cat = menuCategory.isEmpty() ? QStringLiteral("Auto (Recommended)") : menuCategory;
    if (filePath.isEmpty() || !QFileInfo::exists(filePath))
        return tr("# Preview is available for downloaded/local files.\n# Select a local file in Downloads to preview its generated Fedora RPM .spec.\n");

    const QString fileName = QFileInfo(filePath).fileName();
    if (kind == "archive" || installMode == "archive_pkg") {
        const auto meta = PackageInspector::inspectArchive(filePath);
        if (!meta.valid)
            return "# Could not inspect archive: " + meta.error + "\n";
        return PackageInspector::generateRpmSpecFromArchive(fileName, meta, cat);
    }
    if (kind == "deb" || installMode == "deb_pkg") {
        const auto meta = PackageInspector::inspectDeb(filePath);
        if (!meta.valid)
            return "# Could not inspect .deb: " + meta.error + "\n";
        return PackageInspector::generateRpmSpecFromDeb(fileName, meta);
    }
    if (kind == "appimage" || installMode == "appimage_pkg") {
        const auto info = Parsers::parseLocalPackageFile(filePath);
        const QString slug = info.valid ? info.name : Parsers::sanitizeSlug(item.value("name").toString());
        const QString display = item.value("displayName", info.displayName).toString();
        const QString ver = item.value("version", info.version).toString();
        return PackageInspector::generateRpmSpecFromAppImage(
            fileName, slug, display.isEmpty() ? slug : display,
            ver.isEmpty() ? QStringLiteral("1.0.0") : ver,
            display + QStringLiteral(" (converted from AppImage)"),
            item.value("url").toString(), cat);
    }
    return tr("# This format installs directly via DNF without generating a custom RPM .spec.\n");
}

void Backend::executeBuildRpmAndInstall(const PendingOp &op, const QString &sourcePath,
                                        const QString &specText, const QString &pkgName,
                                        const QString &displayName, const QString &version,
                                        const QString &summary, const QString &homepage,
                                        const QString &githubRepo, const QString &updateFeedUrl) {
    const QString rpmbuild = QStandardPaths::findExecutable("rpmbuild");
    if (rpmbuild.isEmpty()) {
        completeCurrentOperation(false, tr("rpmbuild (rpm-build) is not installed; install 'rpm-build' or use Local (~/.local/opt) mode."));
        return;
    }

    const QString topDir = m_manifest.dataDir() + "/rpmbuild/" + pkgName;

    // Preserve previous built .rpm for 1-click rollback before rebuilding.
    QString rollbackPkgPath;
    QString rollbackVer;
    if (QDir(topDir + "/RPMS").exists()) {
        QDirIterator prevIt(topDir + "/RPMS", {"*.rpm"}, QDir::Files, QDirIterator::Subdirectories);
        if (prevIt.hasNext()) {
            const QString prevRpm = prevIt.next();
            const QString rbDir = m_manifest.dataDir() + "/rollback/" + pkgName;
            QDir(rbDir).removeRecursively();
            if (QDir().mkpath(rbDir)) {
                const QString dst = rbDir + "/" + QFileInfo(prevRpm).fileName();
                if (QFile::copy(prevRpm, dst)) {
                    rollbackPkgPath = dst;
                    rollbackVer = m_systemPackages.value(pkgName);
                    appendLog("Saved rollback RPM: " + dst + "\n");
                }
            }
        }
    }

    QDir(topDir).removeRecursively();
    for (const QString &sub : {QStringLiteral("BUILD"), QStringLiteral("BUILDROOT"),
                               QStringLiteral("RPMS"), QStringLiteral("SOURCES"), QStringLiteral("SPECS")}) {
        if (!QDir().mkpath(topDir + "/" + sub)) {
            completeCurrentOperation(false, tr("Could not create rpmbuild directory %1").arg(topDir));
            return;
        }
    }

    const QString stagedSrc = topDir + "/SOURCES/" + QFileInfo(sourcePath).fileName();
    if (!QFile::link(sourcePath, stagedSrc) && !QFile::copy(sourcePath, stagedSrc)) {
        completeCurrentOperation(false, tr("Could not stage %1 for rpmbuild").arg(sourcePath));
        return;
    }

    const QString specFile = topDir + "/SPECS/" + pkgName + ".spec";
    QSaveFile sf(specFile);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        sf.write(specText.toUtf8()) < 0 || !sf.commit()) {
        completeCurrentOperation(false, tr("Could not write RPM spec in %1").arg(topDir));
        return;
    }

    setBusy(true, tr("Building native Fedora RPM for %1…").arg(displayName), 0.35, tr("Running rpmbuild…"));
    appendLog("Generated RPM spec: " + specFile + "\n");

    m_processLineBuffer.clear();
    m_activeProcess = new QProcess(this);
    m_activeProcess->setWorkingDirectory(topDir);
    m_activeProcess->setChildProcessModifier([]() { ::setpgid(0, 0); });
    m_activeProcess->setStandardInputFile(QProcess::nullDevice());
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), true);
    });

    connect(m_activeProcess, &QProcess::finished, this, [=](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            consumeProcessOutput(QString::fromUtf8(m_activeProcess->readAllStandardOutput()), true);
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }
        if (status != QProcess::NormalExit || code != 0) {
            completeCurrentOperation(false, tr("rpmbuild failed for %1 (exit %2). Check Activity Log.").arg(displayName).arg(code));
            return;
        }

        // Locate built .rpm inside topDir/RPMS.
        QString builtRpm;
        QDirIterator rpmIt(topDir + "/RPMS", {"*.rpm"}, QDir::Files, QDirIterator::Subdirectories);
        if (rpmIt.hasNext())
            builtRpm = rpmIt.next();
        if (builtRpm.isEmpty()) {
            completeCurrentOperation(false, tr("rpmbuild finished, but no .rpm package was produced."));
            return;
        }

        PendingOp installPkgOp = op;
        const QString idPrefix = (op.kind == "deb" || op.kind == "rpm" || op.kind == "appimage")
                                     ? (op.kind + ":")
                                     : QStringLiteral("archive:");
        installPkgOp.id = idPrefix + pkgName;
        installPkgOp.name = pkgName;
        installPkgOp.displayName = displayName;
        installPkgOp.packageId = pkgName;
        installPkgOp.source = "local-pkg";
        installPkgOp.repository = op.kind;
        installPkgOp.version = version;
        installPkgOp.description = summary;
        installPkgOp.url = homepage;
        installPkgOp.githubRepo = githubRepo;
        installPkgOp.updateFeedUrl = updateFeedUrl;
        installPkgOp.localPath = builtRpm;
        installPkgOp.origLocalPath = op.origLocalPath.isEmpty() ? sourcePath : op.origLocalPath;
        installPkgOp.specPath = topDir + "/SPECS";
        installPkgOp.previousPkgPath = rollbackPkgPath;
        installPkgOp.previousVersion = rollbackVer;
        installPkgOp.needsSudo = true;
        appendLog("Built native Fedora RPM: " + builtRpm + "\n");
        executePacmanOrYay(installPkgOp);
    });

    appendLog(QString("$ rpmbuild -bb --define \"_topdir %1\" %2\n").arg(topDir, specFile));
    m_activeProcess->start(rpmbuild, {"-bb", "--define", "_topdir " + topDir, specFile});
}
