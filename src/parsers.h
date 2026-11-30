#pragma once

#include <QHash>
#include <QString>
#include <QVariantMap>
#include <QVector>

struct SearchResult {
    QString id;              // "repo:<pkg>", "aur:<pkg>", "github:<owner/repo>"
    QString name;
    QString displayName;
    QString source;          // "repo", "aur", "github"
    QString repository;      // "extra", "omarchy", "aur", or "owner/repo"
    QString version;
    QString description;
    QString url;
    QString maintainer;
    int votesOrStars = 0;
    bool installedOnSystem = false;
    bool installedByParcel = false;
    bool outOfDate = false;

    QVariantMap toVariantMap() const;
};

struct GithubReleaseInfo {
    bool valid = false;
    QString tagName;
    QString releaseName;
    QString htmlUrl;
    QString assetName;
    QString downloadUrl;
    qint64 assetSize = 0;
    QString error;
};

namespace Parsers {

QVector<SearchResult> parsePacmanSearch(const QString &output);
QVector<SearchResult> parseAurSearchJson(const QByteArray &json, QString *error = nullptr);
QHash<QString, QString> parseAurInfoVersions(const QByteArray &json, QString *error = nullptr);
QVector<SearchResult> parseGithubSearchJson(const QByteArray &json, QString *error = nullptr);
GithubReleaseInfo parseGithubReleaseJson(const QByteArray &json, const QString &arch = {});

QHash<QString, QString> parseCheckupdatesOutput(const QString &output);
QHash<QString, QString> parsePacmanInstalled(const QString &output);

// Compares two version strings (Arch package versions or GitHub semver tags).
// Returns -1 if a < b, 0 if equal, 1 if a > b.
int compareVersions(const QString &a, const QString &b);

// Extracts "owner/repo" from a direct GitHub URL or "owner/repo" query, or empty if not a repo reference.
QString parseGithubRepoReference(const QString &input);

// Produces a safe lowercase identifier for AppImage directories and desktop files.
QString sanitizeSlug(const QString &input);

// Generates a desktop entry for an installed GitHub AppImage.
QString desktopFileContents(const QString &slug, const QString &displayName,
                            const QString &description, const QString &execPath);

} // namespace Parsers
