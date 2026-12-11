#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <functional>

struct ArchiveMetadata {
    bool valid = false;
    QString appName;
    QString slug;
    QString version;
    QString summary;
    QString topDir;
    QString mainExecutable;
    QString cliExecutable;
    QString iconRelpath;
    QString asarRelpath;
    QString asarIconEntry;
    bool hasChromeSandbox = false;
    QString chromeSandboxRelpath;
    QString urlScheme;
    QString desktopName;
    QStringList allExecutables;
    QString homepageUrl;
    QString githubRepo;
    QString updateFeedUrl;
    QString error;

    QVariantMap toVariantMap() const;
};

struct DebMetadata {
    bool valid = false;
    QString packageName;
    QString slug;
    QString version;
    QString summary;
    QString architecture;
    QString homepage;
    bool hasChromeSandbox = false;
    QStringList chromeSandboxPaths;
    QStringList desktopFiles;
    QString dataMemberName;
    QString error;

    QVariantMap toVariantMap() const;
};

struct RpmMetadata {
    bool valid = false;
    QString packageName;
    QString slug;
    QString version;
    QString summary;
    QString architecture;
    QString homepage;
    bool hasChromeSandbox = false;
    QStringList chromeSandboxPaths;
    QStringList desktopFiles;
    QString error;

    QVariantMap toVariantMap() const;
};

struct AurExportResult {
    bool ok = false;
    QString exportDir;
    QString pkgbuildPath;
    QString srcinfoPath;
    QString readmePath;
    QString aurPkgName;
    QString error;

    QVariantMap toVariantMap() const;
};

struct ElfDependencyReport {
    bool scanned = false;
    int elfFileCount = 0;
    QStringList neededSonames;
    QStringList archDepends;
    QStringList missingLibraries;

    QVariantMap toVariantMap() const;
};

struct ChecksumResult {
    bool ok = false;         // true if computed (and matched when a checksum file/expected hash was present)
    bool verified = false;   // true if verified against a checksum file or expected SHA-256
    bool mismatch = false;   // true if an expected checksum existed and DID NOT match!
    QString actualSha256;
    QString expectedSha256;
    QString checksumSource;  // sibling filename or "expected"
    QString summary;

    QVariantMap toVariantMap() const;
};

struct LintReport {
    bool ok = false;
    bool namcapAvailable = false;
    QStringList errors;
    QStringList warnings;
    QStringList info;
    QString rawOutput;

    QVariantMap toVariantMap() const;
};

struct DirMetadataHints {
    QString updateFeedUrl;
    QString githubRepo;
    QString homepageUrl;
};

struct LocalInstallOutcome {
    bool ok = false;
    QString installPath;    // ~/.local/opt/<slug> or AppImage path
    QString symlinkPath;    // ~/.local/bin/<slug>
    QString desktopPath;    // ~/.local/share/applications/*.desktop
    QString menuCategory;
    QString iconName;
    QString error;
};

namespace PackageInspector {

using LogCallback = std::function<void(const QString &)>;

// Parses electron-updater app-update.yml into {updateFeedUrl, githubRepo}.
QPair<QString, QString> parseAppUpdateYml(const QString &text);

// Extracts a single file entry (e.g. "package.json" or "icon.png") from an Electron .asar archive.
QByteArray extractAsarEntry(const QString &asarPath, const QString &entryPath, QString *error = nullptr);

// Quickly inspects an installed directory (/opt/<slug> or ~/.local/opt/<slug>) for update hints.
DirMetadataHints inspectInstalledDirMetadata(const QString &installDir);

// Inspects a Linux .tar.gz/.tar.xz/.tar.bz2/.tar.zst/.zip archive for app metadata, icons, executables, and Electron sandbox.
ArchiveMetadata inspectArchive(const QString &archivePath);

// Inspects an Ubuntu/Debian .deb package using pure C++ ar parsing + bsdtar.
DebMetadata inspectDeb(const QString &debPath);

// Inspects a Fedora/RPM .rpm package using bsdtar.
RpmMetadata inspectRpm(const QString &rpmPath);

// Extracts the best PNG/SVG icon from an AppImage into ~/.local/share/icons/hicolor/... and returns icon name or empty.
QString extractAppImageIcon(const QString &appImagePath, const QString &slug, const QString &homeDir = {});

// Installs a Linux tarball/zip locally into ~/.local/opt/<slug> with CLI symlink, icon, and launcher entry.
LocalInstallOutcome installArchiveLocal(const QString &archivePath,
                                        const ArchiveMetadata &meta,
                                        bool addToMenu,
                                        const QString &menuCategory,
                                        const LogCallback &onLog = {},
                                        const QString &homeDir = {});

// Extracts an Ubuntu/Debian .deb locally into ~/.local/opt/<slug> with CLI symlinks, icons, and rewritten launcher entries.
LocalInstallOutcome installDebLocal(const QString &debPath,
                                    const DebMetadata &meta,
                                    bool addToMenu,
                                    const QString &menuCategory,
                                    const LogCallback &onLog = {},
                                    const QString &homeDir = {});

// Extracts a Fedora/RPM .rpm locally into ~/.local/opt/<slug> with CLI symlinks, icons, and rewritten launcher entries.
LocalInstallOutcome installRpmLocal(const QString &rpmPath,
                                    const RpmMetadata &meta,
                                    bool addToMenu,
                                    const QString &menuCategory,
                                    const LogCallback &onLog = {},
                                    const QString &homeDir = {});

// Generates an Arch Linux PKGBUILD for converting a Linux archive into a native Arch package.
QString generatePkgbuildFromArchive(const QString &archiveFilename,
                                    const ArchiveMetadata &meta,
                                    const QString &menuCategory = QStringLiteral("Auto (Recommended)"),
                                    const QString &sourceUrl = {},
                                    const QString &sha256 = {});

// Generates an Arch Linux PKGBUILD for converting a Debian/Ubuntu .deb into a native Arch package.
QString generatePkgbuildFromDeb(const QString &debFilename,
                                const DebMetadata &meta,
                                const QString &sourceUrl = {},
                                const QString &sha256 = {});

// Generates an Arch Linux PKGBUILD for converting a Fedora/RPM .rpm into a native Arch package.
QString generatePkgbuildFromRpm(const QString &rpmFilename,
                                const RpmMetadata &meta,
                                const QString &sourceUrl = {},
                                const QString &sha256 = {});

// Generates an Arch Linux PKGBUILD for converting an AppImage into a native Arch package.
QString generatePkgbuildFromAppImage(const QString &appImageFilename,
                                     const QString &slug,
                                     const QString &displayName,
                                     const QString &version,
                                     const QString &summary,
                                     const QString &homepage = {},
                                     const QString &menuCategory = QStringLiteral("Auto (Recommended)"),
                                     const QString &sourceUrl = {},
                                     const QString &sha256 = {});

// Exports a verified converted Arch package's PKGBUILD + .SRCINFO + publishing guide for the AUR.
AurExportResult exportAurPackage(const QString &pkgbuildDir,
                                 const QString &exportRoot,
                                 const QString &pkgName,
                                 const QString &downloadUrl = {},
                                 const QString &homepageUrl = {},
                                 const QString &maintainerHeader = {});

// Generates a Fedora RPM .spec for converting a Linux archive into a native RPM package.
QString generateRpmSpecFromArchive(const QString &archiveFilename,
                                   const ArchiveMetadata &meta,
                                   const QString &menuCategory = QStringLiteral("Auto (Recommended)"),
                                   const QString &sourceUrl = {});

// Generates a Fedora RPM .spec for converting a Debian/Ubuntu .deb into a native RPM package.
QString generateRpmSpecFromDeb(const QString &debFilename,
                               const DebMetadata &meta,
                               const QString &sourceUrl = {});

// Generates a Fedora RPM .spec for converting an AppImage into a native RPM package.
QString generateRpmSpecFromAppImage(const QString &appImageFilename,
                                    const QString &slug,
                                    const QString &displayName,
                                    const QString &version,
                                    const QString &summary,
                                    const QString &homepage = {},
                                    const QString &menuCategory = QStringLiteral("Auto (Recommended)"),
                                    const QString &sourceUrl = {});

// Injects or updates Requires: lines inside a Fedora RPM .spec string.
QString injectRequiresIntoRpmSpec(const QString &specText, const QStringList &reqList);

// Lints a Fedora RPM .spec and/or built .rpm using built-in checks + rpmlint (when installed).
LintReport lintRpmPackage(const QString &specPath, const QString &builtRpmPath = {});

// Scans ELF binaries in an extracted package root using readelf + ldconfig + rpm -qf (or pacman -Qo)
// to resolve package dependencies and detect any missing shared libraries.
ElfDependencyReport detectElfDependencies(const QString &rootDir);

// Injects or updates the depends=(...) array inside a PKGBUILD string.
QString injectDependsIntoPkgbuild(const QString &pkgbuildText, const QStringList &depends);

// Computes SHA-256 of filePath and auto-verifies against expectedHex or sibling .sha256 / SHA256SUMS files.
ChecksumResult verifyFileSha256(const QString &filePath, const QString &expectedHex = {});

// Lints a PKGBUILD and/or built .pkg.tar.* using built-in checks + namcap (when installed).
LintReport lintArchPackage(const QString &pkgbuildPath, const QString &builtPkgPath = {});

// Safe cleanup helpers for local installs (~/.local/opt, ~/.local/bin symlinks, user hicolor icons).
void cleanupUserIcons(const QString &slug, const QString &homeDir = {}, const LogCallback &onLog = {});
void cleanupLocalBinLinks(const QString &targetRoot, const QString &homeDir = {}, const LogCallback &onLog = {});
QStringList uninstallLocalOptDir(const QString &slug,
                                 const QString &localPath,
                                 const QString &homeDir = {},
                                 const LogCallback &onLog = {});

} // namespace PackageInspector
