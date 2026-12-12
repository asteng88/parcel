#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "askpass.h"
#include "copr_publisher.h"
#include "manifest.h"
#include "menu_manager.h"
#include "package_inspector.h"
#include "parsers.h"

class QFile;
class QNetworkReply;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList installedApps READ installedApps NOTIFY installedAppsChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(int searchResultsCount READ searchResultsCount NOTIFY searchResultsChanged)
    Q_PROPERTY(int totalSearchResultsCount READ totalSearchResultsCount NOTIFY searchResultsChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY categoryFilterChanged)
    Q_PROPERTY(QVariantList searchCategories READ searchCategories NOTIFY searchResultsChanged)
    Q_PROPERTY(QVariantList downloadPackages READ downloadPackages NOTIFY downloadsChanged)
    Q_PROPERTY(int downloadsCount READ downloadsCount NOTIFY downloadsChanged)
    Q_PROPERTY(QString downloadsDir READ downloadsDir NOTIFY downloadsDirChanged)
    Q_PROPERTY(QString sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY sourceFilterChanged)
    Q_PROPERTY(QStringList enabledSources READ enabledSources NOTIFY enabledSourcesChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(bool checkingUpdates READ checkingUpdates NOTIFY checkingUpdatesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyAction READ busyAction NOTIFY busyChanged)
    Q_PROPERTY(QString busyDetail READ busyDetail NOTIFY busyChanged)
    Q_PROPERTY(double busyProgress READ busyProgress NOTIFY busyChanged)
    Q_PROPERTY(int installedCount READ installedCount NOTIFY installedAppsChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY installedAppsChanged)
    Q_PROPERTY(QString lastCheckedAt READ lastCheckedAt NOTIFY installedAppsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString toastMessage READ toastMessage NOTIFY toastChanged)
    Q_PROPERTY(bool toastShowUpdatesAction READ toastShowUpdatesAction NOTIFY toastChanged)
    Q_PROPERTY(QString activityLog READ activityLog NOTIFY activityLogChanged)
    Q_PROPERTY(bool authPromptPending READ authPromptPending NOTIFY authPromptChanged)
    Q_PROPERTY(QString authPromptMessage READ authPromptMessage NOTIFY authPromptChanged)
    Q_PROPERTY(bool plainTextLog READ plainTextLog WRITE setPlainTextLog NOTIFY optionsChanged)
    Q_PROPERTY(bool autoCheckUpdates READ autoCheckUpdates WRITE setAutoCheckUpdates NOTIFY optionsChanged)
    Q_PROPERTY(bool desktopNotifications READ desktopNotifications WRITE setDesktopNotifications NOTIFY optionsChanged)
    Q_PROPERTY(bool defaultAddToMenu READ defaultAddToMenu WRITE setDefaultAddToMenu NOTIFY optionsChanged)
    Q_PROPERTY(QStringList menuCategoryChoices READ menuCategoryChoices CONSTANT)
    Q_PROPERTY(bool flatpakAvailable READ flatpakAvailable NOTIFY installedAppsChanged)
    Q_PROPERTY(QVariantMap inspectedLocalInfo READ inspectedLocalInfo NOTIFY inspectedLocalInfoChanged)
    Q_PROPERTY(bool inspectingLocal READ inspectingLocal NOTIFY inspectedLocalInfoChanged)
    Q_PROPERTY(bool previousVersionPromptPending READ previousVersionPromptPending NOTIFY previousVersionPromptChanged)
    Q_PROPERTY(QString previousVersionPromptTitle READ previousVersionPromptTitle NOTIFY previousVersionPromptChanged)
    Q_PROPERTY(QString previousVersionPromptBody READ previousVersionPromptBody NOTIFY previousVersionPromptChanged)
    Q_PROPERTY(QVariantList duplicateMenuEntries READ duplicateMenuEntries NOTIFY duplicateMenuEntriesChanged)
    Q_PROPERTY(int duplicateMenuCount READ duplicateMenuCount NOTIFY duplicateMenuEntriesChanged)
    Q_PROPERTY(QVariantMap maintenanceInfo READ maintenanceInfo NOTIFY maintenanceInfoChanged)
    Q_PROPERTY(QVariantList repositories READ repositories NOTIFY repositoriesChanged)
    Q_PROPERTY(QVariantList dnfHistory READ dnfHistory NOTIFY dnfHistoryChanged)
    Q_PROPERTY(QVariantList rpmConfigDiffs READ rpmConfigDiffs NOTIFY rpmConfigDiffsChanged)
    Q_PROPERTY(bool fwupdAvailable READ fwupdAvailable NOTIFY firmwareChanged)
    Q_PROPERTY(QVariantList firmwareDevices READ firmwareDevices NOTIFY firmwareChanged)
    Q_PROPERTY(int firmwareUpdateCount READ firmwareUpdateCount NOTIFY firmwareChanged)
    Q_PROPERTY(QString firmwareError READ firmwareError NOTIFY firmwareChanged)
    Q_PROPERTY(QVariantList downgradeCandidates READ downgradeCandidates NOTIFY downgradeCandidatesChanged)
    Q_PROPERTY(QStringList versionLockedPackages READ versionLockedPackages NOTIFY versionLockedChanged)
    Q_PROPERTY(int selectedUpdateCount READ selectedUpdateCount NOTIFY installedAppsChanged)
    Q_PROPERTY(bool skipFlatpakUpdates READ skipFlatpakUpdates WRITE setSkipFlatpakUpdates NOTIFY optionsChanged)
    Q_PROPERTY(bool skipAppImageUpdates READ skipAppImageUpdates WRITE setSkipAppImageUpdates NOTIFY optionsChanged)
    Q_PROPERTY(bool dnfBestAvailable READ dnfBestAvailable WRITE setDnfBestAvailable NOTIFY optionsChanged)
    Q_PROPERTY(bool dnfSkipBroken READ dnfSkipBroken WRITE setDnfSkipBroken NOTIFY optionsChanged)
    Q_PROPERTY(bool developerMode READ developerMode WRITE setDeveloperMode NOTIFY optionsChanged)
    Q_PROPERTY(bool explicitOnlyFilter READ explicitOnlyFilter WRITE setExplicitOnlyFilter NOTIFY installedAppsChanged)
    Q_PROPERTY(QString fedoraVersion READ fedoraVersion CONSTANT)
    Q_PROPERTY(QVariantMap coprAccount READ coprAccount NOTIFY coprAccountChanged)
    Q_PROPERTY(bool coprTestingConnection READ coprTestingConnection NOTIFY coprAccountChanged)
    Q_PROPERTY(QString coprTestStatus READ coprTestStatus NOTIFY coprAccountChanged)
    Q_PROPERTY(QStringList availableCoprChroots READ availableCoprChroots CONSTANT)

public:
    explicit Backend(const QString &dataDir = {}, bool autoReconcile = true,
                     QObject *parent = nullptr, const QString &downloadsDir = {});
    ~Backend() override;

    QVariantList installedApps() const;
    QVariantList searchResults() const;
    int searchResultsCount() const { return m_searchResultsCache.size(); }
    int totalSearchResultsCount() const { return m_mergedResults.size(); }
    QString categoryFilter() const { return m_categoryFilter; }
    QVariantList searchCategories() const { return m_searchCategories; }
    QVariantList downloadPackages() const { return m_downloadPackages; }
    int downloadsCount() const { return m_downloadPackages.size(); }
    QString downloadsDir() const { return m_downloadsDir; }
    QString sourceFilter() const { return m_sourceFilter; }
    QStringList enabledSources() const { return m_enabledSources; }
    QString searchQuery() const { return m_searchQuery; }
    bool searching() const { return m_searching; }
    bool checkingUpdates() const { return m_checkingUpdates; }
    bool busy() const { return m_busy; }
    QString busyAction() const { return m_busyAction; }
    QString busyDetail() const { return m_busyDetail; }
    double busyProgress() const { return m_busyProgress; }
    int installedCount() const { return m_manifest.apps().size(); }
    int updateCount() const { return m_manifest.updateCount(); }
    int selectedUpdateCount() const;
    QString lastCheckedAt() const { return m_manifest.lastCheckedAt(); }
    QString errorMessage() const { return m_errorMessage; }
    QString statusMessage() const { return m_statusMessage; }
    QString toastMessage() const { return m_toastMessage; }
    bool toastShowUpdatesAction() const { return m_toastShowUpdatesAction; }
    QString activityLog() const { return m_activityLog; }
    bool authPromptPending() const { return m_authPromptPending; }
    QString authPromptMessage() const { return m_authPromptMessage; }
    bool plainTextLog() const { return m_plainTextLog; }
    bool autoCheckUpdates() const { return m_autoCheckUpdates; }
    bool desktopNotifications() const { return m_desktopNotifications; }
    bool defaultAddToMenu() const { return m_defaultAddToMenu; }
    bool skipFlatpakUpdates() const { return m_skipFlatpakUpdates; }
    bool skipAppImageUpdates() const { return m_skipAppImageUpdates; }
    bool dnfBestAvailable() const { return m_dnfBestAvailable; }
    bool dnfSkipBroken() const { return m_dnfSkipBroken; }
    bool developerMode() const { return m_developerMode; }
    bool explicitOnlyFilter() const { return m_explicitOnlyFilter; }
    QString fedoraVersion() const;
    QVariantMap coprAccount() const { return m_coprProfile.toVariantMap(); }
    bool coprTestingConnection() const { return m_coprTestingConnection; }
    QString coprTestStatus() const { return m_coprTestStatus; }
    QStringList availableCoprChroots() const;
    QStringList menuCategoryChoices() const { return MenuManager::categoryChoices(); }
    bool flatpakAvailable() const;
    QVariantMap inspectedLocalInfo() const { return m_inspectedLocalInfo; }
    bool inspectingLocal() const { return m_inspectingLocal; }
    bool previousVersionPromptPending() const { return !m_previousVersionPlan.empty(); }
    QString previousVersionPromptTitle() const { return m_previousVersionPlan.title; }
    QString previousVersionPromptBody() const { return m_previousVersionPlan.body; }
    QVariantList duplicateMenuEntries() const { return m_duplicateMenuEntries; }
    int duplicateMenuCount() const { return m_duplicateMenuEntries.size(); }
    QVariantMap maintenanceInfo() const { return m_maintenanceInfo; }
    QVariantList repositories() const { return m_repositories; }
    QVariantList dnfHistory() const { return m_dnfHistory; }
    QVariantList rpmConfigDiffs() const { return m_rpmConfigDiffs; }
    bool fwupdAvailable() const;
    QVariantList firmwareDevices() const { return m_firmwareDevices; }
    int firmwareUpdateCount() const;
    QString firmwareError() const { return m_firmwareError; }
    QVariantList downgradeCandidates() const { return m_downgradeCandidates; }
    QStringList versionLockedPackages() const;

    QStringList buildDnfArgs(const QString &action, const QStringList &targets) const;
    const Manifest &manifest() const { return m_manifest; }

    Q_INVOKABLE void setPlainTextLog(bool enabled);
    Q_INVOKABLE void setAutoCheckUpdates(bool enabled);
    Q_INVOKABLE void setDesktopNotifications(bool enabled);
    Q_INVOKABLE void setDefaultAddToMenu(bool enabled);
    Q_INVOKABLE void setSkipFlatpakUpdates(bool enabled);
    Q_INVOKABLE void setSkipAppImageUpdates(bool enabled);
    Q_INVOKABLE void setDnfBestAvailable(bool enabled);
    Q_INVOKABLE void setDnfSkipBroken(bool enabled);
    Q_INVOKABLE void setDeveloperMode(bool enabled);
    Q_INVOKABLE void setExplicitOnlyFilter(bool enabled);
    Q_INVOKABLE void resetOptions();

    // Developer Mode: Fedora COPR RPM repository registration, credentials & publishing
    Q_INVOKABLE QVariantMap parseCoprConfigBlock(const QString &rawIni) const;
    Q_INVOKABLE void saveCoprAccount(const QString &username,
                                     const QString &login,
                                     const QString &token,
                                     const QString &coprUrl,
                                     const QString &defaultProject,
                                     const QStringList &chroots,
                                     const QString &maintainerName,
                                     const QString &maintainerEmail);
    Q_INVOKABLE void clearCoprAccount(bool alsoRemoveCoprConfig = false);
    Q_INVOKABLE void openFedoraAccountRegistration();
    Q_INVOKABLE void openCoprApiTokenPage();
    Q_INVOKABLE void testCoprConnection();
    Q_INVOKABLE void createCoprProject(const QString &projectName,
                                       const QStringList &chroots,
                                       const QString &description = {});
    Q_INVOKABLE QVariantMap exportCoprCredentials(const QString &filePathOrUrl = {});
    Q_INVOKABLE QVariantMap importCoprCredentials(const QString &filePathOrUrl);
    Q_INVOKABLE void publishAppToCopr(const QString &id,
                                      const QString &projectName,
                                      const QStringList &chroots,
                                      const QString &description = {});
    Q_INVOKABLE void publishLocalFileToCopr(const QString &filePathOrUrl,
                                            const QString &projectName,
                                            const QStringList &chroots,
                                            const QString &description = {});

    Q_INVOKABLE void setSourceFilter(const QString &source);
    Q_INVOKABLE void setCategoryFilter(const QString &category);
    Q_INVOKABLE void toggleSearchSource(const QString &source);
    Q_INVOKABLE bool isSourceEnabled(const QString &source) const;
    Q_INVOKABLE void search(const QString &query, const QString &source = {});
    Q_INVOKABLE void scanWebpage(const QString &url);

    Q_INVOKABLE void checkUpdates(bool silent = false);
    Q_INVOKABLE void checkSingleAppUpdate(const QString &id);
    Q_INVOKABLE bool setOnlineSource(const QString &id, const QString &rawInput);
    Q_INVOKABLE int discoverInstalledApps();

    Q_INVOKABLE void installApp(const QVariantMap &item);
    Q_INVOKABLE void installAppWithOptions(const QVariantMap &item,
                                           const QString &installMode,
                                           bool addToMenu,
                                           const QString &menuCategory);
    Q_INVOKABLE void updateApp(const QString &id);
    Q_INVOKABLE void updateAll();
    Q_INVOKABLE void uninstallApp(const QString &id);
    Q_INVOKABLE void forgetApp(const QString &id);
    Q_INVOKABLE QString describeUninstall(const QString &id) const;

    Q_INVOKABLE void addOrUpdateMenuEntry(const QString &id, const QString &category);
    Q_INVOKABLE void removeMenuEntry(const QString &id);
    Q_INVOKABLE bool canRemoveMenuEntry(const QString &id) const;
    Q_INVOKABLE void scanDuplicateMenuEntries();
    Q_INVOKABLE bool removeSingleMenuEntry(const QString &desktopPath);
    Q_INVOKABLE int removeAllDuplicateMenuEntries();
    Q_INVOKABLE int removeDuplicateMenuEntriesForApp(const QString &id);
    Q_INVOKABLE QVariantMap lintAppPackage(const QString &id);
    Q_INVOKABLE void rollbackApp(const QString &id);
    Q_INVOKABLE QVariantMap inspectDroppedFile(const QString &filePathOrUrl);
    Q_INVOKABLE void refreshMaintenanceInfo();
    Q_INVOKABLE void removeOrphanPackages();
    Q_INVOKABLE void cleanPackageCaches();
    Q_INVOKABLE void createSystemSnapshot(const QString &description = {});

    Q_INVOKABLE void submitAuthPassword(const QString &password);
    Q_INVOKABLE void cancelAuthPrompt();
    Q_INVOKABLE void confirmRemovePreviousVersion();
    Q_INVOKABLE void dismissPreviousVersionPrompt();
    Q_INVOKABLE void cancelOperation();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearStatus();
    Q_INVOKABLE void dismissToast();
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void openExternalUrl(const QString &url);
    Q_INVOKABLE void openLocalFolder(const QString &path);
    Q_INVOKABLE void launchApp(const QString &id);
    Q_INVOKABLE void refreshInstalled();
    Q_INVOKABLE void refreshDownloads();
    Q_INVOKABLE void setDownloadsDir(const QString &dirPathOrUrl);
    Q_INVOKABLE void installLocalFile(const QString &filePathOrUrl, const QString &installMode = {});
    Q_INVOKABLE void inspectLocalPackage(const QString &filePath);
    Q_INVOKABLE void downloadAndInstallLatestForLocal(const QString &installMode = {},
                                                      bool addToMenu = true,
                                                      const QString &menuCategory = QStringLiteral("Auto (Recommended)"));

    // Shelly-inspired Fedora features: selective updates, downgrade, versionlock, utilities, firmware, launch editor, RPM spec
    Q_INVOKABLE void toggleAppUpdateSelected(const QString &id, bool selected);
    Q_INVOKABLE void selectAllUpdates(bool selected);
    Q_INVOKABLE void updateSelected();
    Q_INVOKABLE void fetchDowngradeVersions(const QString &pkgName, const QString &installedVersion = {});
    Q_INVOKABLE void downgradePackages(const QStringList &pkgSpecs);
    Q_INVOKABLE void toggleVersionLock(const QString &pkgName, bool locked);
    Q_INVOKABLE void refreshRepositories();
    Q_INVOKABLE void setRepositoryEnabled(const QString &repoId, bool enabled);
    Q_INVOKABLE void enableCoprRepo(const QString &ownerProject);
    Q_INVOKABLE void disableCoprRepo(const QString &ownerProject);
    Q_INVOKABLE void installRpmFusion(bool freeRepo = true, bool nonfreeRepo = true);
    Q_INVOKABLE void refreshDnfHistory();
    Q_INVOKABLE void undoDnfTransaction(int txId);
    Q_INVOKABLE void refreshRpmConfigDiffs();
    Q_INVOKABLE void repairRpmDb();
    Q_INVOKABLE void clearStaleDnfLocks();
    Q_INVOKABLE void cleanFlatpakUnused();
    Q_INVOKABLE void refreshFirmware();
    Q_INVOKABLE void refreshFirmwareMetadata();
    Q_INVOKABLE void updateFirmware(const QString &deviceId = {});
    Q_INVOKABLE bool saveAppLaunchOptions(const QString &id, const QString &launchEnv, const QString &launchArgs);
    Q_INVOKABLE QString readAppSpec(const QString &id) const;
    Q_INVOKABLE bool saveAppSpec(const QString &id, const QString &contents);
    Q_INVOKABLE QString previewSpecForItem(const QVariantMap &item,
                                           const QString &installMode,
                                           const QString &menuCategory) const;

signals:
    void installedAppsChanged();
    void searchResultsChanged();
    void downloadsChanged();
    void downloadsDirChanged();
    void sourceFilterChanged();
    void categoryFilterChanged();
    void enabledSourcesChanged();
    void searchQueryChanged();
    void searchingChanged();
    void checkingUpdatesChanged();
    void busyChanged();
    void errorMessageChanged();
    void statusMessageChanged();
    void toastChanged();
    void activityLogChanged();
    void authPromptChanged();
    void optionsChanged();
    void coprAccountChanged();
    void inspectedLocalInfoChanged();
    void previousVersionPromptChanged();
    void duplicateMenuEntriesChanged();
    void maintenanceInfoChanged();
    void repositoriesChanged();
    void dnfHistoryChanged();
    void rpmConfigDiffsChanged();
    void firmwareChanged();
    void downgradeCandidatesChanged();
    void versionLockedChanged();
    void searchFinished();
    void updateCheckFinished();
    void operationFinished(bool ok);

private:
    struct PendingOp {
        enum Type { Install, Update, Uninstall, Maintenance } type = Install;
        QString id;
        QString name;
        QString displayName;
        QString source;
        QString kind;
        QString installMode = QStringLiteral("default");
        QString packageId;
        QString repository;
        QString description;
        QString url;
        QString downloadUrl;
        QString githubRepo;
        QString coprProject;
        QString updateFeedUrl;
        QString updateSourceLabel;
        QString version;
        QString localPath;
        QString origLocalPath;
        QString specPath;
        QString previousPkgPath;
        QString previousVersion;
        QString maintenanceCommand;
        QStringList maintenanceArgs;
        bool addToMenu = true;
        QString menuCategory = QStringLiteral("Auto (Recommended)");
        bool needsSudo = false;
    };

    struct PreviousVersionPlan {
        QString newAppId;
        QString newAppName;
        QString newDesktopPath;
        QStringList manifestAppIds;
        QStringList untrackedRpmPkgs;
        QStringList staleDesktopPaths;
        QStringList downloadFilePaths;
        QString title;
        QString body;
        bool empty() const {
            return manifestAppIds.isEmpty() && untrackedRpmPkgs.isEmpty() &&
                   staleDesktopPaths.isEmpty() && downloadFilePaths.isEmpty();
        }
    };

    struct MenuStatusSnapshot {
        QString appId;
        QString desktopPath;
        QString menuCategory;
        bool inMenu = false;
    };

    void setError(const QString &message);
    void setStatus(const QString &message);
    void showToast(const QString &message, bool showUpdatesAction = false, bool alsoDesktop = false,
                   const QString &desktopTitle = {});
    void appendLog(const QString &text);
    void setBusy(bool busy, const QString &action = {}, double progress = -1.0, const QString &detail = {});
    void consumeProcessOutput(const QString &chunk, bool isBuild);
    QString settingsFilePath() const;
    void loadSettings();
    void saveSettings() const;

    void notifyInstalledAppsChanged();
    void reconcileSystemState();
    void applyReconciledState(const QHash<QString, QString> &systemPackages,
                              const QSet<QString> &versionLocked,
                              const QSet<QString> &userInstalled,
                              const QHash<QString, FlatpakInstalledEntry> &flatpaks,
                              bool hasRpm,
                              bool hasFlatpak,
                              const QVector<MenuStatusSnapshot> &menuStatuses,
                              const QVariantList &duplicateEntries);
    void refreshMenuStatuses();
    void rebuildSearchResults();
    void applyCategoryFilterToSearchCache();
    void autoScanWebpagesForDownloads(int generation, const QStringList &urls, int maxDepth);
    void finishSearchLeg(int generation);
    void finishUpdateLeg();

    void checkOnlineUpdateForApp(const QString &appId, bool partOfBatch);
    void checkUpdateFeedForApp(const QString &appId, const QString &feedUrl, const QString &preferKind,
                               const std::function<void(bool found)> &onDone);
    void checkGithubReleaseForApp(const QString &appId, const QString &repo, const QString &preferKind,
                                  const std::function<void(bool found)> &onDone);
    void checkWebpageForApp(const QString &appId, const QString &pageUrl, const QString &preferKind,
                            const std::function<void(bool found)> &onDone);
    void autoDiscoverOnlineSourceForApp(const QString &appId, const std::function<void()> &onDone);
    void checkLocalFileOnlineVersion(int generation, const QString &filePath, const QString &slug,
                                     const QString &version, const QString &kind,
                                     const QString &homepageUrl, const QString &githubRepo,
                                     const QString &updateFeedUrl);

    void enqueueOperation(const PendingOp &op);
    void startNextOperation();
    bool hasPasswordlessSudo() const;
    void executeOperation(const PendingOp &op);
    void executeDnfOperation(const PendingOp &op);
    void executeFlatpakOperation(const PendingOp &op);
    void executeGithubInstallOrUpdate(const PendingOp &op);
    void executeDownloadAndInstall(const PendingOp &op, const QString &url, const QString &suggestedName,
                                   const QString &version, const QString &htmlUrl, qint64 expectedSize = 0);
    void dispatchDownloadedOrLocalFile(const PendingOp &op, const QString &filePath,
                                       const QString &version, const QString &htmlUrl);
    void executeLocalAppImageInstall(const PendingOp &op);
    void executeLocalArchiveInstall(const PendingOp &op);
    void executeLocalDebInstall(const PendingOp &op);
    void executeLocalRpmInstall(const PendingOp &op);
    void executeLocalFlatpakInstall(const PendingOp &op);
    void executeBuildRpmAndInstall(const PendingOp &op, const QString &sourcePath,
                                   const QString &specText, const QString &pkgName,
                                   const QString &displayName, const QString &version,
                                   const QString &summary, const QString &homepage,
                                   const QString &githubRepo, const QString &updateFeedUrl);
    void executeShellScriptInstall(const PendingOp &op);
    void executeMaintenanceOperation(const PendingOp &op);
    void executeAppImageUninstall(const PendingOp &op);
    void executeLocalOptUninstall(const PendingOp &op);
    void finalizeAppImageInstall(const PendingOp &op, const QString &targetPath,
                                 const QString &assetName, const QString &version,
                                 const QString &htmlUrl);
    void checkForPreviousVersionsAfterInstall(const ParcelApp &newApp, const QString &sourceFilePath = {});
    bool isPathOwnedByAnotherApp(const QString &excludeId, const QString &path, bool desktopPath) const;
    void completeCurrentOperation(bool ok, const QString &summary = {});

    void ensureCoprProjectAndUploadSrpm(const QString &srpmPath,
                                        const QString &projectName,
                                        const QStringList &chroots,
                                        const QString &description,
                                        const QString &publishedAppId,
                                        const QString &publishedVer,
                                        const QString &pkgLabel);
    void uploadSrpmToCopr(const QString &srpmPath,
                          const QString &projectName,
                          const QString &publishedAppId,
                          const QString &publishedVer,
                          const QString &pkgLabel);

    Manifest m_manifest;
    QNetworkAccessManager m_network;
    AskpassServer m_askpass;

    QString m_sourceFilter = QStringLiteral("all");
    QString m_categoryFilter = QStringLiteral("all");
    QStringList m_enabledSources = {"downloads", "repo", "copr", "flatpak", "github", "web"};
    QString m_searchQuery;
    bool m_searching = false;
    int m_searchGeneration = 0;
    int m_pendingSearchLegs = 0;
    QVector<SearchResult> m_downloadSearchResults;
    QVector<SearchResult> m_repoResults;
    QVector<SearchResult> m_coprResults;
    QVector<SearchResult> m_flatpakResults;
    QVector<SearchResult> m_githubResults;
    QVector<SearchResult> m_webResults;
    QVector<SearchResult> m_scannedPageResults;
    QVector<SearchResult> m_mergedResults;

    QHash<QString, QString> m_systemPackages;
    QSet<QString> m_userInstalledPackages;
    QSet<QString> m_versionLockedSet;
    QHash<QString, FlatpakInstalledEntry> m_systemFlatpaks;

    bool m_checkingUpdates = false;
    bool m_silentUpdateCheck = false;
    int m_pendingUpdateLegs = 0;

    bool m_busy = false;
    QString m_busyAction;
    QString m_busyDetail;
    double m_busyProgress = -1.0;
    QString m_processLineBuffer;

    QString m_errorMessage;
    QString m_statusMessage;
    QString m_toastMessage;
    bool m_toastShowUpdatesAction = false;
    QString m_activityLog;

    bool m_authPromptPending = false;
    QString m_authPromptMessage;

    QQueue<PendingOp> m_opQueue;
    PendingOp m_currentOp;
    bool m_hasCurrentOp = false;
    QProcess *m_activeProcess = nullptr;
    QNetworkReply *m_activeReply = nullptr;
    QFile *m_downloadFile = nullptr;
    QFile *m_copySourceFile = nullptr;
    QTimer *m_copyTimer = nullptr;
    QString m_downloadPartPath;

    QString m_downloadsDir;
    bool m_customDownloadsDir = false;
    QFileSystemWatcher m_downloadsWatcher;
    QVariantList m_downloadPackages;

    struct CachedLocalInspection {
        qint64 sizeBytes = -1;
        qint64 lastModifiedMs = -1;
        QVariantMap info;
        QString homepageUrl;
        QString githubRepo;
        QString updateFeedUrl;
        bool onlineChecked = false;
    };
    QHash<QString, CachedLocalInspection> m_inspectCache;

    QVariantMap m_inspectedLocalInfo;
    bool m_inspectingLocal = false;
    int m_inspectGeneration = 0;
    PreviousVersionPlan m_previousVersionPlan;
    QVariantList m_duplicateMenuEntries;
    QVariantMap m_maintenanceInfo;
    QVariantList m_repositories;
    QVariantList m_dnfHistory;
    QVariantList m_rpmConfigDiffs;
    QVariantList m_firmwareDevices;
    QString m_firmwareError;
    QVariantList m_downgradeCandidates;

    bool m_plainTextLog = true;
    bool m_autoCheckUpdates = true;
    bool m_desktopNotifications = true;
    bool m_defaultAddToMenu = true;
    bool m_skipFlatpakUpdates = false;
    bool m_skipAppImageUpdates = false;
    bool m_dnfBestAvailable = true;
    bool m_dnfSkipBroken = false;
    bool m_developerMode = false;
    bool m_explicitOnlyFilter = false;

    CoprProfile m_coprProfile;
    bool m_coprTestingConnection = false;
    QString m_coprTestStatus;

    bool m_asyncQueries = false;
    bool m_cachedFlatpakAvailable = false;
    bool m_cachedFwupdAvailable = false;
    bool m_cachedHasDnf = false;
    bool m_cachedHasBsdtar = false;
    bool m_cachedHasRpmbuild = false;
    QString m_cachedFedoraVersion;
    mutable QVariantList m_installedAppsCache;
    mutable bool m_installedAppsCacheDirty = true;
    QVariantList m_searchResultsCache;
    QVariantList m_searchCategories;
    QTimer m_downloadsDebounce;

    bool m_reconciling = false;
    bool m_refreshingDownloads = false;
    bool m_downloadsRefreshPending = false;
    bool m_scanningDuplicateMenus = false;
    bool m_loadingRepos = false;
    bool m_loadingHistory = false;
    bool m_loadingConfigDiffs = false;
    bool m_loadingMaintenance = false;
    bool m_loadingFirmware = false;
    int m_downgradeGeneration = 0;
};
