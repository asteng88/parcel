#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QVariantMap>
#include <QVector>

struct SearchResult {
    QString id;              // "repo:<pkg>", "copr:<proj>:<pkg>", "flatpak:<id>", "github:<owner/repo>", "web:<url>", "local:<slug>"
    QString name;
    QString displayName;
    QString source;          // "repo", "copr", "flatpak", "github", "web", "local"
    QString kind;            // "repo", "copr", "flatpak", "appimage", "archive", "deb", "rpm", "flatpakbundle", "flatpakref", "script", "webpage"
    QString repository;      // "fedora", "updates", "rpmfusion-free", "copr", "flathub", "owner/repo", etc.
    QString packageId;       // RPM pkgname, Flatpak appId, or slug
    QString version;
    QString description;
    QString url;             // Homepage or webpage URL
    QString downloadUrl;     // Direct asset download URL when available
    QString localPath;       // Local file path when source == "local"
    QString assetName;       // Asset filename when applicable
    QString arch;
    QString maintainer;
    qint64 sizeBytes = 0;
    int votesOrStars = 0;
    bool installedOnSystem = false;
    bool installedByParcel = false;
    bool outOfDate = false;
    bool installable = true;
    QString unavailableReason;
    int installScore = 0;
    QString category;        // "downloads", "native", "flatpak", "portable", "websites", "unavailable"
    QString categoryLabel;
    bool bestMatch = false;

    QVariantMap toVariantMap() const;
};

struct GithubReleaseInfo {
    bool valid = false;
    QString tagName;
    QString releaseName;
    QString htmlUrl;
    QString assetName;
    QString assetKind;       // "appimage", "pkg", "deb", "archive", "flatpakbundle", "flatpakref"
    QString downloadUrl;
    qint64 assetSize = 0;
    QString error;
};

struct FlatpakInstalledEntry {
    QString appId;
    QString name;
    QString version;
    QString origin;
    bool systemScope = false;
};

struct ElectronManifestInfo {
    bool valid = false;
    QString version;
    QString downloadUrl;
};

struct ManualOnlineSource {
    bool valid = false;
    bool cleared = false;
    QString githubRepo;
    QString updateFeedUrl;
    QString sourceLabel;
    QString error;
};

struct OperationProgressUpdate {
    bool matched = false;
    double progress = -1.0; // 0.0..1.0 when known, < 0 to leave unchanged/indeterminate
    QString detail;
};

struct LocalPackageInfo {
    bool valid = false;
    QString kind;        // "appimage", "rpm", "deb", "archive", "flatpakbundle", "flatpakref", "script"
    QString id;          // "local:<slug>", "repo:<pkgname>", "deb:<slug>", "archive:<slug>", "flatpak:<slug>", "script:<slug>"
    QString name;        // slug or RPM pkgname
    QString displayName; // friendly display name
    QString version;     // parsed version if present
    QString filePath;    // absolute path
    QString fileName;    // basename
};

struct RepoEntry {
    QString id;
    QString name;
    bool enabled = false;
    bool isCopr = false;
    bool isRpmFusion = false;

    QVariantMap toVariantMap() const;
};

struct DnfHistoryEntry {
    int id = 0;
    QString commandLine;
    QString dateTime;
    QString actions;
    int alteredCount = 0;

    QVariantMap toVariantMap() const;
};

struct FirmwareDevice {
    QString deviceId;
    QString name;
    QString vendor;
    QString summary;
    QString currentVersion;
    QString latestVersion;
    QString updateDescription;
    QString plugin;
    bool updatable = false;
    bool updateAvailable = false;

    QVariantMap toVariantMap() const;
};

struct ConfigDiffEntry {
    QString configPath;
    QString rpmFilePath;
    QString kind; // "rpmnew" or "rpmsave"
    QString diffText;

    QVariantMap toVariantMap() const;
};

struct DowngradeCandidate {
    QString name;
    QString version;
    QString arch;
    QString repository;
    QString nevra;

    QVariantMap toVariantMap() const;
};

namespace Parsers {

QString hostArch();
QString classifyFilename(const QString &fileName);
bool isLinuxAssetName(const QString &fileName, const QString &arch = {});
int assetRank(const QString &kind, const QString &fileName, const QString &arch = {}, const QString &preferKind = {});
QString extractVersionFromText(const QString &text);

// Fedora DNF5/DNF4, RPM, COPR, Versionlock, History & Firmware parsers
QVector<SearchResult> parseDnfRepoquery(const QString &output);
QVector<SearchResult> parseDnfSearch(const QString &output);
QVector<SearchResult> parseCoprSearchJson(const QByteArray &json, QString *error = nullptr);
QHash<QString, QString> parseRpmInstalled(const QString &output);
QHash<QString, QString> parseDnfCheckUpgrade(const QString &output);
QVector<RepoEntry> parseDnfRepolist(const QString &output);
QVector<DnfHistoryEntry> parseDnfHistoryList(const QString &output);
QSet<QString> parseVersionlockList(const QString &output);
QVector<DowngradeCandidate> parseDowngradeCandidates(const QString &output, const QString &installedVersion = {});
QVector<FirmwareDevice> parseFwupdDevicesJson(const QByteArray &json, QString *error = nullptr);
QVector<FirmwareDevice> parseFwupdUpdatesJson(const QByteArray &json, QString *error = nullptr);

// Flatpak & Flathub parsers
QVector<SearchResult> parseFlathubSearchJson(const QByteArray &json, const QString &arch = {}, QString *error = nullptr);
QVector<SearchResult> parseFlatpakSearchOutput(const QString &output);
QVector<FlatpakInstalledEntry> parseFlatpakListOutput(const QString &output);
QHash<QString, QString> parseFlatpakUpdatesOutput(const QString &output);
QString parseFlatpakRefAppId(const QString &content);

QVector<SearchResult> parseGithubSearchJson(const QByteArray &json, QString *error = nullptr);
GithubReleaseInfo parseGithubReleaseJson(const QByteArray &json, const QString &arch = {}, const QString &preferKind = {});
QVector<SearchResult> parseGithubReleaseAssets(const QByteArray &json,
                                               const QString &fullName,
                                               const QString &repoName,
                                               const QString &repoDescription,
                                               int stars,
                                               const QString &arch = {});

QVector<SearchResult> parseDuckDuckGoHtml(const QString &html, const QString &arch = {}, int limit = 10);
QVector<SearchResult> parseWebpageLinuxDownloads(const QString &html, const QString &baseUrl, const QString &arch = {}, int limit = 20);
QStringList extractSubpageDownloadLinks(const QString &html, const QString &baseUrl, int limit = 3);
QString parseDirectWebUrl(const QString &input);

ElectronManifestInfo parseElectronUpdateManifest(const QString &text,
                                                 const QString &baseUrl,
                                                 const QString &arch = {},
                                                 const QString &preferKind = {});
ManualOnlineSource parseManualOnlineSource(const QString &rawInput);

// Compares two version strings (RPM EVR or GitHub semver tags).
// Returns -1 if a < b, 0 if equal, 1 if a > b.
int compareVersions(const QString &a, const QString &b);

// Extracts "owner/repo" from a direct GitHub URL or "owner/repo" query, or empty if not a repo reference.
QString parseGithubRepoReference(const QString &input);

// Produces a safe lowercase identifier for AppImage directories and desktop files.
QString sanitizeSlug(const QString &input);

// Generates a desktop entry for an installed local or GitHub app.
QString desktopFileContents(const QString &slug,
                            const QString &displayName,
                            const QString &description,
                            const QString &execPath,
                            const QString &iconName = QStringLiteral("parcel"),
                            const QString &category = QStringLiteral("Utility"),
                            const QString &mimeType = {},
                            const QString &extraExecFlags = {});

// Parses a single line of dnf / rpmbuild / flatpak / fwupdmgr output into progress (0..1) and step detail.
OperationProgressUpdate parseOperationProgress(const QString &rawLine, bool isBuild, double currentProgress = -1.0);

// Formats a byte count into a human-readable auto-scaled binary string (B, KiB, MiB, GiB, TiB).
QString formatByteSize(qint64 bytes, bool showSign = false);

// Recognizes local installable files (.rpm, .AppImage, .deb, Linux archives, .flatpak, .flatpakref, shell scripts).
LocalPackageInfo parseLocalPackageFile(const QString &filePath);

// Classifies a search result into a Discover UI category ("downloads", "native", "flatpak", "portable", "websites", "unavailable").
QString classifySearchCategory(const SearchResult &item);
QString searchCategoryLabel(const QString &category);
int searchCategoryOrder(const QString &category);

// Filters out unrelated / noisy results (e.g. fuzzy Flathub mismatches, tutorial blogs, -devel packages, companion helper repos).
bool isSearchResultRelevant(const SearchResult &item, const QString &query);

// Evaluates whether a search result can install cleanly on Fedora and computes a best-first priority score.
void evaluateAndRankSearchResult(SearchResult &item,
                                 const QString &query,
                                 bool hasCoprOrHelper,
                                 bool hasBsdtar,
                                 bool hasRpmbuild);

} // namespace Parsers
