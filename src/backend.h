#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "askpass.h"
#include "manifest.h"
#include "parsers.h"

class QFile;
class QNetworkReply;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList installedApps READ installedApps NOTIFY installedAppsChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    Q_PROPERTY(QString sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY sourceFilterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(bool checkingUpdates READ checkingUpdates NOTIFY checkingUpdatesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyAction READ busyAction NOTIFY busyChanged)
    Q_PROPERTY(double busyProgress READ busyProgress NOTIFY busyChanged)
    Q_PROPERTY(int installedCount READ installedCount NOTIFY installedAppsChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY installedAppsChanged)
    Q_PROPERTY(QString lastCheckedAt READ lastCheckedAt NOTIFY installedAppsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString activityLog READ activityLog NOTIFY activityLogChanged)
    Q_PROPERTY(bool authPromptPending READ authPromptPending NOTIFY authPromptChanged)
    Q_PROPERTY(QString authPromptMessage READ authPromptMessage NOTIFY authPromptChanged)

public:
    explicit Backend(const QString &dataDir = {}, bool autoReconcile = true, QObject *parent = nullptr);
    ~Backend() override;

    QVariantList installedApps() const;
    QVariantList searchResults() const;
    QString sourceFilter() const { return m_sourceFilter; }
    QString searchQuery() const { return m_searchQuery; }
    bool searching() const { return m_searching; }
    bool checkingUpdates() const { return m_checkingUpdates; }
    bool busy() const { return m_busy; }
    QString busyAction() const { return m_busyAction; }
    double busyProgress() const { return m_busyProgress; }
    int installedCount() const { return m_manifest.apps().size(); }
    int updateCount() const { return m_manifest.updateCount(); }
    QString lastCheckedAt() const { return m_manifest.lastCheckedAt(); }
    QString errorMessage() const { return m_errorMessage; }
    QString statusMessage() const { return m_statusMessage; }
    QString activityLog() const { return m_activityLog; }
    bool authPromptPending() const { return m_authPromptPending; }
    QString authPromptMessage() const { return m_authPromptMessage; }

    const Manifest &manifest() const { return m_manifest; }

    Q_INVOKABLE void setSourceFilter(const QString &source);
    Q_INVOKABLE void search(const QString &query, const QString &source = {});
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void installApp(const QVariantMap &item);
    Q_INVOKABLE void updateApp(const QString &id);
    Q_INVOKABLE void updateAll();
    Q_INVOKABLE void uninstallApp(const QString &id);
    Q_INVOKABLE void submitAuthPassword(const QString &password);
    Q_INVOKABLE void cancelAuthPrompt();
    Q_INVOKABLE void cancelOperation();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearStatus();
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void openExternalUrl(const QString &url);
    Q_INVOKABLE void launchApp(const QString &id);
    Q_INVOKABLE void refreshInstalled();

signals:
    void installedAppsChanged();
    void searchResultsChanged();
    void sourceFilterChanged();
    void searchQueryChanged();
    void searchingChanged();
    void checkingUpdatesChanged();
    void busyChanged();
    void errorMessageChanged();
    void statusMessageChanged();
    void activityLogChanged();
    void authPromptChanged();
    void searchFinished();
    void updateCheckFinished();

private:
    struct PendingOp {
        enum Type { Install, Update, Uninstall } type = Install;
        QString id;
        QString name;
        QString displayName;
        QString source;
        QString repository;
        QString description;
        QString url;
        QString version;
        bool needsSudo = false;
    };

    void setError(const QString &message);
    void setStatus(const QString &message);
    void appendLog(const QString &text);
    void setBusy(bool busy, const QString &action = {}, double progress = -1.0);

    void reconcileSystemState();
    void rebuildSearchResults();
    void finishSearchLeg(int generation);
    void finishUpdateLeg();

    void enqueueOperation(const PendingOp &op);
    void startNextOperation();
    bool hasPasswordlessSudo() const;
    void executeOperation(const PendingOp &op);
    void executePacmanOrYay(const PendingOp &op);
    void executeGithubInstallOrUpdate(const PendingOp &op);
    void executeGithubUninstall(const PendingOp &op);
    void downloadGithubAsset(const PendingOp &op, const GithubReleaseInfo &release);
    void completeCurrentOperation(bool ok, const QString &summary = {});

    Manifest m_manifest;
    QNetworkAccessManager m_network;
    AskpassServer m_askpass;

    QString m_sourceFilter = "all";
    QString m_searchQuery;
    bool m_searching = false;
    int m_searchGeneration = 0;
    int m_pendingSearchLegs = 0;
    QVector<SearchResult> m_repoResults;
    QVector<SearchResult> m_aurResults;
    QVector<SearchResult> m_githubResults;
    QVector<SearchResult> m_mergedResults;

    QHash<QString, QString> m_systemPackages;

    bool m_checkingUpdates = false;
    int m_pendingUpdateLegs = 0;

    bool m_busy = false;
    QString m_busyAction;
    double m_busyProgress = -1.0;

    QString m_errorMessage;
    QString m_statusMessage;
    QString m_activityLog;

    bool m_authPromptPending = false;
    QString m_authPromptMessage;

    QQueue<PendingOp> m_opQueue;
    PendingOp m_currentOp;
    bool m_hasCurrentOp = false;
    QProcess *m_activeProcess = nullptr;
    QNetworkReply *m_activeReply = nullptr;
    QFile *m_downloadFile = nullptr;
    QString m_downloadPartPath;
};
