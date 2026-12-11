#include "fedora_tools.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace FedoraTools {

namespace {

QString runSimpleCommand(const QString &program, const QStringList &args, int timeoutMs = 15000, int *exitCode = nullptr) {
    if (program.isEmpty())
        return {};
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        if (exitCode)
            *exitCode = -1;
        return {};
    }
    if (exitCode)
        *exitCode = proc.exitCode();
    return QString::fromUtf8(proc.readAllStandardOutput());
}

} // namespace

QString findDnfBinary() {
    const QString dnf5 = QStandardPaths::findExecutable("dnf5");
    if (!dnf5.isEmpty())
        return dnf5;
    return QStandardPaths::findExecutable("dnf");
}

bool isDnf5(const QString &dnfBinary) {
    const QString bin = dnfBinary.isEmpty() ? findDnfBinary() : dnfBinary;
    if (bin.isEmpty())
        return false;
    if (QFileInfo(bin).fileName() == "dnf5")
        return true;
    const QString out = runSimpleCommand(bin, {"--version"}, 4000);
    return out.contains("dnf5", Qt::CaseInsensitive);
}

QString fedoraReleaseVersion() {
    static QString cached;
    if (!cached.isEmpty())
        return cached;
    QFile f("/etc/os-release");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(f.readAll());
        static const QRegularExpression verRe(R"re((?m)^VERSION_ID="?(\d+)"?$)re");
        if (auto m = verRe.match(text); m.hasMatch()) {
            cached = m.captured(1);
            return cached;
        }
    }
    const QString rpm = QStandardPaths::findExecutable("rpm");
    if (!rpm.isEmpty()) {
        const QString out = runSimpleCommand(rpm, {"-E", "%fedora"}, 4000).trimmed();
        if (!out.isEmpty() && out != "%fedora") {
            cached = out;
            return cached;
        }
    }
    cached = QStringLiteral("45");
    return cached;
}

QHash<QString, QString> queryInstalledRpms() {
    const QString rpm = QStandardPaths::findExecutable("rpm");
    if (rpm.isEmpty())
        return {};
    const QString out = runSimpleCommand(rpm, {"-qa", "--qf", "%{NAME}\t%{EVR}\n"}, 12000);
    return Parsers::parseRpmInstalled(out);
}

QSet<QString> queryUserInstalledRpms() {
    QSet<QString> result;
    const QString dnf = findDnfBinary();
    if (dnf.isEmpty())
        return result;
    // Always query local rpmdb only (-C --installed) so this never downloads remote repo metadata.
    const QString out = runSimpleCommand(
        dnf, {"repoquery", "-C", "-q", "--installed", "--userinstalled", "--qf", "%{name}\n"}, 8000);
    for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
        const QString name = line.trimmed();
        if (!name.isEmpty())
            result.insert(name);
    }
    return result;
}

QVector<RepoEntry> queryRepositories() {
    const QString dnf = findDnfBinary();
    if (dnf.isEmpty())
        return {};
    const QString out = runSimpleCommand(dnf, {"repolist", "--all"}, 10000);
    return Parsers::parseDnfRepolist(out);
}

QVector<DnfHistoryEntry> queryDnfHistory(int limit) {
    const QString dnf = findDnfBinary();
    if (dnf.isEmpty())
        return {};
    const QString out = runSimpleCommand(dnf, {"history", "list"}, 10000);
    QVector<DnfHistoryEntry> entries = Parsers::parseDnfHistoryList(out);
    if (entries.size() > limit)
        entries.resize(limit);
    return entries;
}

QSet<QString> queryVersionLockedPackages() {
    const QString dnf = findDnfBinary();
    if (dnf.isEmpty())
        return {};
    const QString out = runSimpleCommand(dnf, {"versionlock", "list"}, 6000);
    return Parsers::parseVersionlockList(out);
}

QVector<DowngradeCandidate> queryDowngradeCandidates(const QString &pkgName, const QString &installedVersion) {
    const QString dnf = findDnfBinary();
    if (dnf.isEmpty() || pkgName.trimmed().isEmpty())
        return {};
    int code = -1;
    // Try local DNF cache first (-C) for instant results; fall back to network metadata only if cache is empty.
    QString out = runSimpleCommand(
        dnf,
        {"repoquery", "-C", "-q", "--available", "--qf", "%{name}\t%{evr}\t%{arch}\t%{repoid}\n", pkgName.trimmed()},
        10000, &code);
    if (code != 0 && out.trimmed().isEmpty()) {
        out = runSimpleCommand(
            dnf,
            {"repoquery", "-q", "--available", "--qf", "%{name}\t%{evr}\t%{arch}\t%{repoid}\n", pkgName.trimmed()},
            20000, &code);
    }
    return Parsers::parseDowngradeCandidates(out, installedVersion);
}

QVector<ConfigDiffEntry> scanRpmConfigDiffs(const QString &configRoot, int maxEntries) {
    QVector<ConfigDiffEntry> entries;
    if (configRoot.isEmpty() || !QDir(configRoot).exists())
        return entries;

    const QString diffBin = QStandardPaths::findExecutable("diff");
    QDirIterator it(configRoot, {"*.rpmnew", "*.rpmsave"}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext() && entries.size() < maxEntries) {
        const QString rpmPath = it.next();
        ConfigDiffEntry entry;
        entry.rpmFilePath = rpmPath;
        if (rpmPath.endsWith(".rpmnew")) {
            entry.kind = QStringLiteral("rpmnew");
            entry.configPath = rpmPath.left(rpmPath.size() - 7);
        } else {
            entry.kind = QStringLiteral("rpmsave");
            entry.configPath = rpmPath.left(rpmPath.size() - 8);
        }
        if (!diffBin.isEmpty() && QFileInfo::exists(entry.configPath)) {
            QProcess proc;
            proc.start(diffBin, {"-u", entry.configPath, entry.rpmFilePath});
            if (proc.waitForFinished(4000)) {
                QString out = QString::fromUtf8(proc.readAllStandardOutput());
                if (out.size() > 16000)
                    out = out.left(16000) + "\n… (diff truncated)\n";
                entry.diffText = out.trimmed().isEmpty() ? QStringLiteral("Files are identical.") : out;
            }
        } else {
            entry.diffText = QFileInfo::exists(entry.configPath)
                                 ? QStringLiteral("Install 'diffutils' to preview unified diffs.")
                                 : QStringLiteral("Original config file does not exist (orphaned backup).");
        }
        entries.append(entry);
    }
    return entries;
}

QStringList detectStaleLocks() {
    QStringList locks;
    const QStringList candidates = {
        QStringLiteral("/var/lib/rpm/.rpm.lock"),
        QStringLiteral("/var/cache/dnf/metadata_lock.pid"),
        QStringLiteral("/var/cache/libdnf5/download_lock.pid"),
        QStringLiteral("/run/dnf/dnf.lock"),
    };
    for (const QString &path : candidates) {
        const QFileInfo fi(path);
        if (!fi.exists())
            continue;
        if (path.endsWith(".pid")) {
            QFile f(path);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString pidStr = QString::fromUtf8(f.readAll()).trimmed();
                if (!pidStr.isEmpty() && !QDir("/proc/" + pidStr).exists())
                    locks.append(path);
            }
        }
    }
    return locks;
}

bool isFwupdAvailable() {
    return !QStandardPaths::findExecutable("fwupdmgr").isEmpty();
}

QVector<FirmwareDevice> queryFirmwareDevices(QString *error) {
    const QString fwupdmgr = QStandardPaths::findExecutable("fwupdmgr");
    if (fwupdmgr.isEmpty()) {
        if (error)
            *error = QStringLiteral("fwupdmgr is not installed (install the 'fwupd' package to manage UEFI/peripheral firmware).");
        return {};
    }
    int code = 0;
    const QString devOut = runSimpleCommand(fwupdmgr, {"get-devices", "--json"}, 15000, &code);
    QVector<FirmwareDevice> devices = Parsers::parseFwupdDevicesJson(devOut.toUtf8(), error);

    const QString updOut = runSimpleCommand(fwupdmgr, {"get-updates", "--json"}, 15000);
    const QVector<FirmwareDevice> updates = Parsers::parseFwupdUpdatesJson(updOut.toUtf8());
    QHash<QString, FirmwareDevice> updById;
    for (const auto &u : updates)
        updById.insert(u.deviceId, u);

    for (auto &d : devices) {
        if (updById.contains(d.deviceId)) {
            const auto &u = updById.value(d.deviceId);
            d.updateAvailable = true;
            if (!u.latestVersion.isEmpty())
                d.latestVersion = u.latestVersion;
            if (!u.updateDescription.isEmpty())
                d.updateDescription = u.updateDescription;
        }
    }
    return devices;
}

QString rpmFusionFreeUrl(const QString &fedoraVer) {
    const QString v = fedoraVer.isEmpty() ? fedoraReleaseVersion() : fedoraVer;
    return QString("https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-%1.noarch.rpm").arg(v);
}

QString rpmFusionNonfreeUrl(const QString &fedoraVer) {
    const QString v = fedoraVer.isEmpty() ? fedoraReleaseVersion() : fedoraVer;
    return QString("https://mirrors.rpmfusion.org/nonfree/fedora/rpmfusion-nonfree-release-%1.noarch.rpm").arg(v);
}

} // namespace FedoraTools
