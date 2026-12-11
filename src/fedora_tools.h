#pragma once

#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include "parsers.h"

namespace FedoraTools {

// Returns absolute path to dnf5 (preferred) or dnf, or empty if neither is installed.
QString findDnfBinary();

// Returns true when dnf5 is the active DNF binary.
bool isDnf5(const QString &dnfBinary = {});

// Returns the Fedora release version (e.g. "45") from /etc/os-release or rpm -E %fedora.
QString fedoraReleaseVersion();

// Queries installed RPM packages via `rpm -qa`.
QHash<QString, QString> queryInstalledRpms();

// Queries explicitly user-installed RPM names via `dnf repoquery --userinstalled`.
QSet<QString> queryUserInstalledRpms();

// Queries enabled & disabled DNF repositories via `dnf repolist --all`.
QVector<RepoEntry> queryRepositories();

// Queries DNF transaction history via `dnf history list`.
QVector<DnfHistoryEntry> queryDnfHistory(int limit = 25);

// Queries versionlocked package names via `dnf versionlock list`.
QSet<QString> queryVersionLockedPackages();

// Queries available older versions of a package for downgrade selection.
QVector<DowngradeCandidate> queryDowngradeCandidates(const QString &pkgName, const QString &installedVersion = {});

// Scans configRoot (default "/etc") for *.rpmnew and *.rpmsave files and generates unified diffs.
QVector<ConfigDiffEntry> scanRpmConfigDiffs(const QString &configRoot = QStringLiteral("/etc"), int maxEntries = 50);

// Detects stale DNF / RPM lock files without removing them automatically.
QStringList detectStaleLocks();

// Queries optional fwupdmgr hardware devices & available firmware updates.
bool isFwupdAvailable();
QVector<FirmwareDevice> queryFirmwareDevices(QString *error = nullptr);

// Returns official RPM Fusion release RPM URLs for the current Fedora version.
QString rpmFusionFreeUrl(const QString &fedoraVer = {});
QString rpmFusionNonfreeUrl(const QString &fedoraVer = {});

} // namespace FedoraTools
