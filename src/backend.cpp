#include "backend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

namespace {

constexpr auto kUserAgent = "Parcel/0.1.0 (Omarchy)";

QNetworkRequest makeRequest(const QUrl &url, bool github = false) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(20000);
    if (github) {
        req.setRawHeader("Accept", "application/vnd.github+json");
        req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    }
    return req;
}

} // namespace

Backend::Backend(const QString &dataDir, bool autoReconcile, QObject *parent)
    : QObject(parent), m_manifest(dataDir) {
    QString loadError;
    if (!m_manifest.load(&loadError))
        setError(loadError);
    if (autoReconcile)
        reconcileSystemState();
}

Backend::~Backend() {
    cancelOperation();
    m_askpass.stop();
}

QVariantList Backend::installedApps() const {
    QVector<ParcelApp> sorted = m_manifest.apps();
    std::sort(sorted.begin(), sorted.end(), [](const ParcelApp &a, const ParcelApp &b) {
        if (a.updateAvailable != b.updateAvailable)
            return a.updateAvailable;
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });
    QVariantList list;
    list.reserve(sorted.size());
    for (const auto &app : sorted)
        list.append(app.toVariantMap());
    return list;
}

QVariantList Backend::searchResults() const {
    QVariantList list;
    list.reserve(m_mergedResults.size());
    for (const auto &item : m_mergedResults)
        list.append(item.toVariantMap());
    return list;
}

void Backend::setSourceFilter(const QString &source) {
    const QString normalized = (source == "repo" || source == "aur" || source == "github") ? source : "all";
    if (normalized == m_sourceFilter)
        return;
    m_sourceFilter = normalized;
    emit sourceFilterChanged();
    if (!m_searchQuery.isEmpty())
        search(m_searchQuery, m_sourceFilter);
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

void Backend::appendLog(const QString &text) {
    if (text.isEmpty())
        return;
    m_activityLog.append(text);
    // Cap log size so long AUR builds stay responsive.
    if (m_activityLog.size() > 200000)
        m_activityLog = m_activityLog.right(150000);
    emit activityLogChanged();
}

void Backend::setBusy(bool busy, const QString &action, double progress) {
    m_busy = busy;
    m_busyAction = action;
    m_busyProgress = progress;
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

void Backend::launchApp(const QString &id) {
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;
    if (app.source == "github" && !app.binaryPath.isEmpty()) {
        if (!QFileInfo::exists(app.binaryPath)) {
            setError(tr("App binary is missing: %1").arg(app.binaryPath));
            return;
        }
        if (!QProcess::startDetached(app.binaryPath, {}))
            setError(tr("Could not launch %1").arg(app.displayName));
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

void Backend::reconcileSystemState() {
    m_systemPackages.clear();
    const QString pacman = QStandardPaths::findExecutable("pacman");
    if (!pacman.isEmpty()) {
        QProcess proc;
        proc.start(pacman, {"-Q"});
        if (proc.waitForFinished(4000) && proc.exitCode() == 0)
            m_systemPackages = Parsers::parsePacmanInstalled(QString::fromUtf8(proc.readAllStandardOutput()));
    }

    bool manifestDirty = false;
    for (auto &app : m_manifest.apps()) {
        if (app.source == "repo" || app.source == "aur") {
            if (m_systemPackages.contains(app.name)) {
                const QString actual = m_systemPackages.value(app.name);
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
            } else if (!pacman.isEmpty()) {
                app.missingFromSystem = true;
                app.updateAvailable = false;
            }
        } else if (app.source == "github") {
            app.missingFromSystem = app.binaryPath.isEmpty() || !QFileInfo::exists(app.binaryPath);
            if (app.missingFromSystem)
                app.updateAvailable = false;
        }
    }

    if (manifestDirty)
        m_manifest.save();
    emit installedAppsChanged();
    rebuildSearchResults();
}

void Backend::search(const QString &query, const QString &source) {
    const QString trimmed = query.trimmed();
    if (!source.isEmpty() && source != m_sourceFilter) {
        m_sourceFilter = (source == "repo" || source == "aur" || source == "github") ? source : "all";
        emit sourceFilterChanged();
    }
    m_searchQuery = trimmed;
    emit searchQueryChanged();
    clearError();

    ++m_searchGeneration;
    const int gen = m_searchGeneration;
    m_repoResults.clear();
    m_aurResults.clear();
    m_githubResults.clear();
    m_mergedResults.clear();
    emit searchResultsChanged();

    if (trimmed.isEmpty()) {
        m_searching = false;
        m_pendingSearchLegs = 0;
        emit searchingChanged();
        emit searchFinished();
        return;
    }

    const QString directGithubRepo = Parsers::parseGithubRepoReference(trimmed);
    const bool wantRepo = directGithubRepo.isEmpty() && (m_sourceFilter == "all" || m_sourceFilter == "repo");
    const bool wantAur = directGithubRepo.isEmpty() && (m_sourceFilter == "all" || m_sourceFilter == "aur");
    const bool wantGithub = !directGithubRepo.isEmpty() || m_sourceFilter == "all" || m_sourceFilter == "github";

    m_pendingSearchLegs = (wantRepo ? 1 : 0) + (wantAur ? 1 : 0) + (wantGithub ? 1 : 0);
    m_searching = m_pendingSearchLegs > 0;
    emit searchingChanged();

    if (wantRepo) {
        const QString pacman = QStandardPaths::findExecutable("pacman");
        if (pacman.isEmpty()) {
            setError(tr("pacman was not found on this system"));
            finishSearchLeg(gen);
        } else {
            auto *proc = new QProcess(this);
            connect(proc, &QProcess::finished, this, [this, proc, gen](int code, QProcess::ExitStatus status) {
                proc->deleteLater();
                if (gen != m_searchGeneration)
                    return;
                if (status == QProcess::NormalExit && code == 0) {
                    m_repoResults = Parsers::parsePacmanSearch(QString::fromUtf8(proc->readAllStandardOutput()));
                } else if (code > 1) {
                    const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                    if (!err.isEmpty())
                        setError(err);
                }
                finishSearchLeg(gen);
            });
            connect(proc, &QProcess::errorOccurred, this, [this, proc, gen](QProcess::ProcessError) {
                if (proc->state() == QProcess::NotRunning) {
                    proc->deleteLater();
                    if (gen == m_searchGeneration)
                        finishSearchLeg(gen);
                }
            });
            proc->start(pacman, {"-Ss", trimmed});
        }
    }

    if (wantAur) {
        QUrl url("https://aur.archlinux.org/rpc/v5/search/" + QString::fromUtf8(QUrl::toPercentEncoding(trimmed)));
        QUrlQuery q;
        q.addQueryItem("by", "name-desc");
        url.setQuery(q);
        QNetworkReply *reply = m_network.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
            reply->deleteLater();
            if (gen != m_searchGeneration)
                return;
            if (reply->error() == QNetworkReply::NoError) {
                QString parseErr;
                m_aurResults = Parsers::parseAurSearchJson(reply->readAll(), &parseErr);
                if (!parseErr.isEmpty() && m_sourceFilter == "aur")
                    setError(parseErr);
            } else if (m_sourceFilter == "aur") {
                setError(tr("AUR search failed: %1").arg(reply->errorString()));
            }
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
                        m_githubResults = {item};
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
            q.addQueryItem("per_page", "15");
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
                } else if (m_sourceFilter == "github") {
                    const QJsonObject errObj = QJsonDocument::fromJson(payload).object();
                    const QString apiMsg = errObj.value("message").toString();
                    setError(tr("GitHub search failed: %1").arg(apiMsg.isEmpty() ? reply->errorString() : apiMsg));
                }
                finishSearchLeg(gen);
            });
        }
    }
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
    combined.reserve(m_repoResults.size() + m_aurResults.size() + m_githubResults.size());

    auto annotate = [this](SearchResult item) {
        item.installedByParcel = m_manifest.contains(item.id);
        if (item.source == "repo" || item.source == "aur")
            item.installedOnSystem = item.installedOnSystem || m_systemPackages.contains(item.name);
        else
            item.installedOnSystem = item.installedByParcel;
        return item;
    };

    for (const auto &r : m_repoResults) combined.append(annotate(r));
    for (const auto &r : m_aurResults) combined.append(annotate(r));
    for (const auto &r : m_githubResults) combined.append(annotate(r));

    const QString needle = m_searchQuery.toLower();
    std::stable_sort(combined.begin(), combined.end(), [&needle](const SearchResult &a, const SearchResult &b) {
        const bool exactA = a.name.toLower() == needle || a.repository.toLower() == needle;
        const bool exactB = b.name.toLower() == needle || b.repository.toLower() == needle;
        if (exactA != exactB)
            return exactA;
        const bool omarchyA = a.repository == "omarchy";
        const bool omarchyB = b.repository == "omarchy";
        if (omarchyA != omarchyB)
            return omarchyA;
        return false;
    });

    m_mergedResults = combined;
    emit searchResultsChanged();
}

void Backend::checkUpdates() {
    if (m_checkingUpdates)
        return;

    clearError();
    reconcileSystemState();

    QStringList repoNames;
    QStringList aurNames;
    QVector<ParcelApp> githubApps;

    for (const auto &app : m_manifest.apps()) {
        if (app.missingFromSystem)
            continue;
        if (app.source == "repo") repoNames.append(app.name);
        else if (app.source == "aur") aurNames.append(app.name);
        else if (app.source == "github") githubApps.append(app);
    }

    m_pendingUpdateLegs = (repoNames.isEmpty() ? 0 : 1) + (aurNames.isEmpty() ? 0 : 1) + githubApps.size();
    if (m_pendingUpdateLegs == 0) {
        m_manifest.setLastCheckedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        m_manifest.save();
        emit installedAppsChanged();
        setStatus(m_manifest.apps().isEmpty()
                      ? tr("No Parcel-installed apps to check yet")
                      : tr("All apps are up to date"));
        emit updateCheckFinished();
        return;
    }

    m_checkingUpdates = true;
    emit checkingUpdatesChanged();

    if (!repoNames.isEmpty()) {
        const QString checkupdates = QStandardPaths::findExecutable("checkupdates");
        if (checkupdates.isEmpty()) {
            setError(tr("checkupdates (pacman-contrib) is not installed; cannot check repo updates"));
            finishUpdateLeg();
        } else {
            auto *proc = new QProcess(this);
            connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
                proc->deleteLater();
                // checkupdates exits 0 when updates exist and 2 when everything is up to date.
                if (status == QProcess::NormalExit && (code == 0 || code == 2)) {
                    const auto updates = Parsers::parseCheckupdatesOutput(QString::fromUtf8(proc->readAllStandardOutput()));
                    for (auto &app : m_manifest.apps()) {
                        if (app.source != "repo" || app.missingFromSystem)
                            continue;
                        if (updates.contains(app.name)) {
                            app.latestVersion = updates.value(app.name);
                            app.updateAvailable = Parsers::compareVersions(app.installedVersion, app.latestVersion) < 0;
                        } else {
                            app.latestVersion = app.installedVersion;
                            app.updateAvailable = false;
                        }
                    }
                } else {
                    const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                    setError(err.isEmpty() ? tr("checkupdates failed with exit code %1").arg(code) : err);
                }
                finishUpdateLeg();
            });
            proc->start(checkupdates, {});
        }
    }

    if (!aurNames.isEmpty()) {
        QUrl url("https://aur.archlinux.org/rpc/v5/info");
        QUrlQuery q;
        for (const QString &name : aurNames)
            q.addQueryItem("arg[]", name);
        url.setQuery(q);
        QNetworkReply *reply = m_network.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QString parseErr;
                const auto versions = Parsers::parseAurInfoVersions(reply->readAll(), &parseErr);
                if (!parseErr.isEmpty()) {
                    setError(parseErr);
                } else {
                    for (auto &app : m_manifest.apps()) {
                        if (app.source != "aur" || app.missingFromSystem)
                            continue;
                        if (versions.contains(app.name)) {
                            app.latestVersion = versions.value(app.name);
                            app.updateAvailable = Parsers::compareVersions(app.installedVersion, app.latestVersion) < 0;
                        }
                    }
                }
            } else {
                setError(tr("AUR update check failed: %1").arg(reply->errorString()));
            }
            finishUpdateLeg();
        });
    }

    for (const auto &ghApp : githubApps) {
        const QString appId = ghApp.id;
        const QUrl url("https://api.github.com/repos/" + ghApp.repository + "/releases/latest");
        QNetworkReply *reply = m_network.get(makeRequest(url, true));
        connect(reply, &QNetworkReply::finished, this, [this, reply, appId]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const auto info = Parsers::parseGithubReleaseJson(reply->readAll());
                for (auto &app : m_manifest.apps()) {
                    if (app.id != appId)
                        continue;
                    if (!info.tagName.isEmpty()) {
                        app.latestVersion = info.tagName;
                        app.updateAvailable = Parsers::compareVersions(app.installedVersion, app.latestVersion) < 0;
                    }
                }
            } else {
                setError(tr("GitHub update check failed: %1").arg(reply->errorString()));
            }
            finishUpdateLeg();
        });
    }
}

void Backend::finishUpdateLeg() {
    if (--m_pendingUpdateLegs > 0)
        return;

    m_pendingUpdateLegs = 0;
    m_checkingUpdates = false;
    m_manifest.setLastCheckedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_manifest.save();
    emit checkingUpdatesChanged();
    emit installedAppsChanged();

    const int updates = m_manifest.updateCount();
    if (updates > 0)
        setStatus(tr("%n updates available", "", updates));
    else
        setStatus(tr("All apps are up to date"));
    emit updateCheckFinished();
}

void Backend::installApp(const QVariantMap &item) {
    clearError();
    PendingOp op;
    op.type = PendingOp::Install;
    op.id = item.value("id").toString();
    op.name = item.value("name").toString();
    op.displayName = item.value("displayName", op.name).toString();
    if (op.displayName.isEmpty())
        op.displayName = op.name;
    op.source = item.value("source").toString();
    op.repository = item.value("repository").toString();
    op.description = item.value("description").toString();
    op.url = item.value("url").toString();
    op.version = item.value("version").toString();
    op.needsSudo = (op.source == "repo" || op.source == "aur");

    if (op.id.isEmpty() || op.name.isEmpty()) {
        setError(tr("Invalid package selection"));
        return;
    }
    if (op.source == "aur" && QStandardPaths::findExecutable("yay").isEmpty()) {
        setError(tr("yay is not installed; install yay to add AUR packages"));
        return;
    }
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
    op.repository = app.repository;
    op.description = app.description;
    op.url = app.url;
    op.version = app.latestVersion;
    op.needsSudo = (app.source == "repo" || app.source == "aur");

    if (op.source == "aur" && QStandardPaths::findExecutable("yay").isEmpty()) {
        setError(tr("yay is not installed; cannot update AUR packages"));
        return;
    }
    enqueueOperation(op);
}

void Backend::updateAll() {
    clearError();
    int queued = 0;
    for (const auto &app : m_manifest.apps()) {
        if (!app.updateAvailable || app.missingFromSystem)
            continue;
        updateApp(app.id);
        ++queued;
    }
    if (queued == 0)
        setStatus(tr("All apps are up to date"));
}

void Backend::uninstallApp(const QString &id) {
    clearError();
    const auto found = m_manifest.find(id);
    if (!found.has_value())
        return;
    const ParcelApp &app = *found;

    // If the app was already removed outside Parcel, just clean up the manifest.
    if (app.missingFromSystem) {
        m_manifest.remove(app.id);
        m_manifest.save();
        emit installedAppsChanged();
        rebuildSearchResults();
        setStatus(tr("Removed %1 from Parcel").arg(app.displayName));
        return;
    }

    PendingOp op;
    op.type = PendingOp::Uninstall;
    op.id = app.id;
    op.name = app.name;
    op.displayName = app.displayName;
    op.source = app.source;
    op.repository = app.repository;
    op.needsSudo = (app.source == "repo" || app.source == "aur");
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
    m_hasCurrentOp = false;
    m_askpass.stop();
    setBusy(false);
    setStatus(tr("Authentication cancelled"));
}

void Backend::executeOperation(const PendingOp &op) {
    const QString label = op.type == PendingOp::Uninstall
                              ? tr("Uninstalling %1…").arg(op.displayName)
                              : op.type == PendingOp::Update
                                    ? tr("Updating %1…").arg(op.displayName)
                                    : tr("Installing %1…").arg(op.displayName);
    setBusy(true, label, -1.0);
    appendLog("\n=== " + label + " ===\n");

    if (op.source == "repo" || op.source == "aur") {
        executePacmanOrYay(op);
    } else if (op.source == "github") {
        if (op.type == PendingOp::Uninstall)
            executeGithubUninstall(op);
        else
            executeGithubInstallOrUpdate(op);
    } else {
        completeCurrentOperation(false, tr("Unsupported package source: %1").arg(op.source));
    }
}

void Backend::executePacmanOrYay(const PendingOp &op) {
    QString program;
    QStringList args;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    const bool useAskpass = m_askpass.isActive();
    if (useAskpass) {
        env.insert("SUDO_ASKPASS", QCoreApplication::applicationFilePath());
        env.insert("PARCEL_ASKPASS_SOCKET", m_askpass.socketPath());
    }

    if (op.type == PendingOp::Uninstall) {
        program = QStandardPaths::findExecutable("sudo");
        if (program.isEmpty()) {
            completeCurrentOperation(false, tr("sudo was not found on this system"));
            return;
        }
        if (useAskpass)
            args << "-A";
        args << "pacman" << "-Rns" << "--noconfirm" << "--" << op.name;
    } else if (op.source == "repo") {
        program = QStandardPaths::findExecutable("sudo");
        if (program.isEmpty()) {
            completeCurrentOperation(false, tr("sudo was not found on this system"));
            return;
        }
        if (useAskpass)
            args << "-A";
        args << "pacman" << "-S" << "--noconfirm";
        if (op.type == PendingOp::Install)
            args << "--needed";
        args << "--" << op.name;
    } else {
        program = QStandardPaths::findExecutable("yay");
        if (program.isEmpty()) {
            completeCurrentOperation(false, tr("yay was not found on this system"));
            return;
        }
        if (useAskpass)
            args << "--sudoflags" << "-A";
        args << "-S" << "--noconfirm";
        if (op.type == PendingOp::Install)
            args << "--needed";
        args << "--" << ("aur/" + op.name);
    }

    m_activeProcess = new QProcess(this);
    m_activeProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_activeProcess->setProcessEnvironment(env);

    connect(m_activeProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_activeProcess)
            appendLog(QString::fromUtf8(m_activeProcess->readAllStandardOutput()));
    });

    connect(m_activeProcess, &QProcess::finished, this, [this, op](int code, QProcess::ExitStatus status) {
        if (m_activeProcess) {
            appendLog(QString::fromUtf8(m_activeProcess->readAllStandardOutput()));
            m_activeProcess->deleteLater();
            m_activeProcess = nullptr;
        }

        if (status != QProcess::NormalExit || code != 0) {
            // Stop askpass so a wrong password prompts again next time.
            m_askpass.stop();
            completeCurrentOperation(false, tr("Command failed for %1 (exit %2). Check Activity Log for details.")
                                                .arg(op.displayName)
                                                .arg(code));
            return;
        }

        reconcileSystemState();

        if (op.type == PendingOp::Uninstall) {
            if (m_systemPackages.contains(op.name)) {
                completeCurrentOperation(false, tr("%1 is still installed after removal").arg(op.displayName));
                return;
            }
            m_manifest.remove(op.id);
            QString saveErr;
            if (!m_manifest.save(&saveErr))
                setError(saveErr);
            emit installedAppsChanged();
            rebuildSearchResults();
            completeCurrentOperation(true, tr("Uninstalled %1").arg(op.displayName));
        } else {
            if (!m_systemPackages.contains(op.name)) {
                completeCurrentOperation(false, tr("%1 did not appear in pacman after installation").arg(op.displayName));
                return;
            }
            const QString installedVer = m_systemPackages.value(op.name);
            ParcelApp app = m_manifest.find(op.id).value_or(ParcelApp{});
            app.id = op.id;
            app.name = op.name;
            app.displayName = op.displayName;
            app.source = op.source;
            app.repository = op.repository;
            if (!op.description.isEmpty())
                app.description = op.description;
            if (!op.url.isEmpty())
                app.url = op.url;
            app.installedVersion = installedVer;
            app.latestVersion = installedVer;
            app.updateAvailable = false;
            app.missingFromSystem = false;
            if (app.installedAt.isEmpty())
                app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            m_manifest.upsert(app);
            QString saveErr;
            if (!m_manifest.save(&saveErr))
                setError(saveErr);
            emit installedAppsChanged();
            rebuildSearchResults();
            completeCurrentOperation(true, op.type == PendingOp::Update
                                               ? tr("Updated %1 to %2").arg(op.displayName, installedVer)
                                               : tr("Installed %1 %2").arg(op.displayName, installedVer));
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

void Backend::executeGithubInstallOrUpdate(const PendingOp &op) {
    const QUrl url("https://api.github.com/repos/" + op.repository + "/releases/latest");
    appendLog("GET " + url.toString() + "\n");
    m_activeReply = m_network.get(makeRequest(url, true));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, op]() {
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
                                                .arg(op.repository, apiMsg.isEmpty() ? reply->errorString() : apiMsg));
            return;
        }

        const GithubReleaseInfo release = Parsers::parseGithubReleaseJson(payload);
        if (!release.valid) {
            completeCurrentOperation(false, tr("%1: %2").arg(op.repository, release.error));
            return;
        }

        appendLog(QString("Selected release %1 asset %2\n").arg(release.tagName, release.assetName));
        downloadGithubAsset(op, release);
    });
}

void Backend::downloadGithubAsset(const PendingOp &op, const GithubReleaseInfo &release) {
    const QString slug = Parsers::sanitizeSlug(op.name);
    const QString appDir = m_manifest.dataDir() + "/apps/" + slug;
    if (!QDir().mkpath(appDir)) {
        completeCurrentOperation(false, tr("Could not create directory %1").arg(appDir));
        return;
    }

    const QString targetPath = appDir + "/" + release.assetName;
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

    setBusy(true, tr("Downloading %1…").arg(release.assetName), 0.0);
    appendLog("Downloading " + release.downloadUrl + "\n");

    QNetworkRequest req = makeRequest(QUrl(release.downloadUrl));
    req.setTransferTimeout(0); // Large AppImages may take longer than 20s.
    m_activeReply = m_network.get(req);

    connect(m_activeReply, &QNetworkReply::readyRead, this, [this]() {
        if (m_activeReply && m_downloadFile)
            m_downloadFile->write(m_activeReply->readAll());
    });

    connect(m_activeReply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0)
            setBusy(true, m_busyAction, static_cast<double>(received) / static_cast<double>(total));
    });

    connect(m_activeReply, &QNetworkReply::finished, this, [this, op, release, slug, targetPath]() {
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

        // Remove any older AppImage version when updating so we don't leave stale binaries behind.
        const auto previous = m_manifest.find(op.id);
        if (previous.has_value() && !previous->binaryPath.isEmpty() && previous->binaryPath != targetPath)
            QFile::remove(previous->binaryPath);

        QFile::remove(targetPath);
        if (!QFile::rename(m_downloadPartPath, targetPath)) {
            QFile::remove(m_downloadPartPath);
            m_downloadPartPath.clear();
            completeCurrentOperation(false, tr("Could not finalize %1").arg(targetPath));
            return;
        }
        m_downloadPartPath.clear();

        QFile::setPermissions(targetPath,
                              QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                              QFile::ReadGroup | QFile::ExeGroup |
                              QFile::ReadOther | QFile::ExeOther);

        // Expose on ~/.local/bin and in the Omarchy app launcher.
        const QString binDir = QDir::homePath() + "/.local/bin";
        QDir().mkpath(binDir);
        const QString symlinkPath = binDir + "/" + slug;
        QFile::remove(symlinkPath);
        QFile::link(targetPath, symlinkPath);

        const QString appsDir = QDir::homePath() + "/.local/share/applications";
        QDir().mkpath(appsDir);
        const QString desktopPath = appsDir + "/parcel-" + slug + ".desktop";
        QSaveFile desktopFile(desktopPath);
        if (desktopFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            desktopFile.write(Parsers::desktopFileContents(slug, op.displayName, op.description, targetPath).toUtf8());
            desktopFile.commit();
        }

        ParcelApp app = previous.value_or(ParcelApp{});
        app.id = op.id;
        app.name = op.name;
        app.displayName = op.displayName;
        app.source = "github";
        app.repository = op.repository;
        if (!op.description.isEmpty())
            app.description = op.description;
        app.url = release.htmlUrl.isEmpty() ? op.url : release.htmlUrl;
        app.installedVersion = release.tagName;
        app.latestVersion = release.tagName;
        app.binaryPath = targetPath;
        app.symlinkPath = symlinkPath;
        app.desktopPath = desktopPath;
        app.assetName = release.assetName;
        app.updateAvailable = false;
        app.missingFromSystem = false;
        if (app.installedAt.isEmpty())
            app.installedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

        m_manifest.upsert(app);
        QString saveErr;
        if (!m_manifest.save(&saveErr))
            setError(saveErr);
        emit installedAppsChanged();
        rebuildSearchResults();
        appendLog("Installed to " + targetPath + "\n");
        completeCurrentOperation(true, op.type == PendingOp::Update
                                           ? tr("Updated %1 to %2").arg(op.displayName, release.tagName)
                                           : tr("Installed %1 %2").arg(op.displayName, release.tagName));
    });
}

void Backend::executeGithubUninstall(const PendingOp &op) {
    const auto found = m_manifest.find(op.id);
    if (!found.has_value()) {
        completeCurrentOperation(false, tr("%1 is not tracked by Parcel").arg(op.displayName));
        return;
    }

    const ParcelApp &app = *found;
    if (!app.symlinkPath.isEmpty())
        QFile::remove(app.symlinkPath);
    if (!app.desktopPath.isEmpty())
        QFile::remove(app.desktopPath);
    if (!app.binaryPath.isEmpty()) {
        const QString appDir = QFileInfo(app.binaryPath).absolutePath();
        // Only remove directories inside Parcel's own apps folder.
        const QString appsRoot = QDir(m_manifest.dataDir() + "/apps").absolutePath();
        if (appDir.startsWith(appsRoot + "/"))
            QDir(appDir).removeRecursively();
        else
            QFile::remove(app.binaryPath);
    }

    m_manifest.remove(app.id);
    QString saveErr;
    if (!m_manifest.save(&saveErr))
        setError(saveErr);
    emit installedAppsChanged();
    rebuildSearchResults();
    appendLog("Removed AppImage and launcher entry for " + op.displayName + "\n");
    completeCurrentOperation(true, tr("Uninstalled %1").arg(op.displayName));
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
        return;
    }

    startNextOperation();
}

void Backend::cancelOperation() {
    m_opQueue.clear();
    if (m_activeProcess) {
        m_activeProcess->terminate();
        if (!m_activeProcess->waitForFinished(1500))
            m_activeProcess->kill();
        m_activeProcess->deleteLater();
        m_activeProcess = nullptr;
    }
    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply = nullptr;
    }
    if (m_downloadFile) {
        m_downloadFile->close();
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
    }
    if (!m_downloadPartPath.isEmpty()) {
        QFile::remove(m_downloadPartPath);
        m_downloadPartPath.clear();
    }
    m_hasCurrentOp = false;
    m_askpass.stop();
    setBusy(false);
}
