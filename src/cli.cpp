#include "cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

#include "backend.h"
#include "fedora_tools.h"

namespace Cli {

namespace {

void printUsage(QTextStream &out) {
    out << "Parcel for Fedora (v0.3.0) — Package Manager, Converter & System Utilities\n\n"
        << "Usage:\n"
        << "  parcel [open|<file>]                       Open GUI (or install a local .rpm / .AppImage / .deb / .flatpak / archive)\n"
        << "  parcel list [--explicit] [--json]          List apps tracked through Parcel\n"
        << "  parcel discover [--json]                   Discover existing AppImages, ~/.local/opt apps, and Flatpaks\n"
        << "  parcel downloads [--json]                  List installable packages in ~/Downloads\n"
        << "  parcel search <query> [--source all|downloads|repo|copr|flatpak|github|web] [--json]\n"
        << "                                             Search Fedora repos, COPR, Flathub, GitHub, Web, and Downloads\n"
        << "  parcel install <file|pkg> [--convert-rpm|--local|--user|--system]\n"
        << "                                             Install or convert a local package file (.rpm/.deb/.AppImage/.flatpak/.flatpakref/archive) or Fedora repo package\n"
        << "  parcel remove <id|pkg>                     Uninstall a tracked app or Fedora package\n"
        << "  parcel check-updates [--json]              Check tracked apps for updates\n"
        << "  parcel upgrade [--no-flatpak] [--no-appimage]\n"
        << "                                             Upgrade outdated tracked apps\n"
        << "  parcel downgrade <pkg> [pkg2...] [--list-options] [--json]\n"
        << "                                             List downgrade candidates or downgrade packages together\n"
        << "  parcel versionlock [list|add <pkg>|delete <pkg>] [--json]\n"
        << "                                             Manage DNF version locks\n"
        << "  parcel repo [list|enable <id>|disable <id>|copr-enable <o/p>|copr-disable <o/p>|rpmfusion] [--json]\n"
        << "                                             Inspect and manage Fedora, COPR, and RPM Fusion repos\n"
        << "  parcel history [list|undo <id>] [--json]   Inspect DNF transaction history or undo a transaction\n"
        << "  parcel firmware [list|updates|refresh|update] [--json]\n"
        << "                                             Inspect or update UEFI/peripheral firmware via fwupd\n"
        << "  parcel config-diffs [--json]               List .rpmnew / .rpmsave config diffs under /etc\n"
        << "  parcel cleanup [--orphans] [--cache] [--flatpak] [--locks] [--rpmdb]\n"
        << "                                             Run system maintenance and repair actions\n"
        << "  parcel skill install                       Install the Parcel agent skill\n"
        << "  parcel --version [--json]                  Show version and Fedora backend info\n";
}

int installSkill() {
    QTextStream out(stdout);
    QTextStream err(stderr);

    QFile bundled(":/skill/SKILL.md");
    if (!bundled.open(QIODevice::ReadOnly)) {
        err << "Error: bundled skill resource not found\n";
        return 1;
    }

    const QString skillDir = QDir::homePath() + "/.agents/skills/parcel";
    if (!QDir().mkpath(skillDir)) {
        err << "Error: could not create " << skillDir << "\n";
        return 1;
    }

    const QString dest = skillDir + "/SKILL.md";
    QSaveFile file(dest);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write(bundled.readAll()) < 0 || !file.commit()) {
        err << "Error: could not write " << dest << "\n";
        return 1;
    }

    out << "Installed Parcel skill to " << dest << "\n";
    return 0;
}

int runAsyncOp(Backend &backend, QTextStream &out, QTextStream &err, const std::function<void()> &trigger) {
    QEventLoop loop;
    bool ok = false;
    QObject::connect(&backend, &Backend::operationFinished, &loop, [&](bool succeeded) {
        ok = succeeded;
        loop.quit();
    });
    QObject::connect(&backend, &Backend::authPromptChanged, &loop, [&]() {
        if (backend.authPromptPending()) {
            err << "Error: administrator privileges required; run with sudo or open Parcel GUI.\n";
            backend.cancelAuthPrompt();
            ok = false;
            loop.quit();
        }
    });
    trigger();
    if (!backend.errorMessage().isEmpty() && !backend.busy()) {
        err << "Error: " << backend.errorMessage() << "\n";
        return 1;
    }
    if (backend.busy())
        loop.exec();
    if (!ok) {
        if (!backend.errorMessage().isEmpty())
            err << "Error: " << backend.errorMessage() << "\n";
        return 1;
    }
    if (!backend.statusMessage().isEmpty())
        out << backend.statusMessage() << "\n";
    return 0;
}

} // namespace

bool isCliCommand(const QStringList &args) {
    if (args.size() < 2)
        return false;
    const QString &cmd = args[1];
    if (cmd == "open")
        return false;
    static const QSet<QString> kCommands = {
        "list", "discover", "downloads", "install", "remove", "uninstall",
        "search", "check-updates", "upgrade", "downgrade", "versionlock",
        "repo", "history", "firmware", "config-diffs", "cleanup",
        "skill", "--help", "-h", "--version", "-v"
    };
    return kCommands.contains(cmd);
}

int run(const QStringList &args) {
    QTextStream out(stdout);
    QTextStream err(stderr);
    const QString cmd = args.value(1);
    const bool json = args.contains("--json");

    if (cmd == "--help" || cmd == "-h") {
        printUsage(out);
        return 0;
    }
    if (cmd == "--version" || cmd == "-v") {
        if (json) {
            QJsonObject root;
            root["name"] = "parcel";
            root["version"] = "0.3.0";
            root["platform"] = "fedora";
            root["fedoraVersion"] = FedoraTools::fedoraReleaseVersion();
            root["dnfBinary"] = QFileInfo(FedoraTools::findDnfBinary()).fileName();
            root["fwupdAvailable"] = FedoraTools::isFwupdAvailable();
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else {
            out << "parcel 0.3.0\n";
        }
        return 0;
    }
    if (cmd == "skill") {
        if (args.value(2) == "install")
            return installSkill();
        err << "Error: expected 'parcel skill install'\n";
        return 1;
    }

    Backend backend;

    if (cmd == "discover") {
        const int added = backend.discoverInstalledApps();
        const QVariantList apps = backend.installedApps();
        if (json) {
            QJsonObject root;
            root["discovered"] = added;
            root["count"] = apps.size();
            root["apps"] = QJsonArray::fromVariantList(apps);
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else {
            out << "Discovered " << added << " additional app(s). Total tracked: " << apps.size() << ".\n";
        }
        return 0;
    }

    if (cmd == "list") {
        if (args.contains("--explicit"))
            backend.setExplicitOnlyFilter(true);
        const QVariantList apps = backend.installedApps();
        if (json) {
            QJsonObject root;
            root["count"] = apps.size();
            root["updateCount"] = backend.updateCount();
            root["lastCheckedAt"] = backend.lastCheckedAt();
            root["apps"] = QJsonArray::fromVariantList(apps);
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else if (apps.isEmpty()) {
            out << "No apps installed through Parcel yet.\n";
        } else {
            for (const auto &v : apps) {
                const QVariantMap m = v.toMap();
                const QString status = m.value("missingFromSystem").toBool()
                                           ? "missing"
                                           : m.value("versionLocked").toBool()
                                                 ? "locked"
                                                 : m.value("updateAvailable").toBool()
                                                       ? ("update -> " + m.value("latestVersion").toString())
                                                       : "up-to-date";
                out << m.value("id").toString() << "\t"
                    << m.value("installedVersion").toString() << "\t"
                    << status << "\n";
            }
        }
        return 0;
    }

    if (cmd == "downloads") {
        const QVariantList items = backend.downloadPackages();
        if (json) {
            QJsonObject root;
            root["directory"] = backend.downloadsDir();
            root["count"] = items.size();
            root["packages"] = QJsonArray::fromVariantList(items);
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else if (items.isEmpty()) {
            out << "No installable packages found in " << backend.downloadsDir() << ".\n";
        } else {
            for (const auto &v : items) {
                const QVariantMap m = v.toMap();
                out << m.value("kind").toString() << "\t"
                    << m.value("displayName").toString() << "\t"
                    << m.value("version").toString() << "\t"
                    << m.value("sizeLabel").toString() << "\t"
                    << m.value("fileName").toString() << "\n";
            }
        }
        return 0;
    }

    if (cmd == "install") {
        QString target;
        const bool convertRpm = args.contains("--convert-rpm");
        const bool localExtract = args.contains("--local");
        const bool fpSystem = args.contains("--system");
        const bool fpUser = args.contains("--user");
        for (int i = 2; i < args.size(); ++i) {
            if (args[i].startsWith("--"))
                continue;
            target = args[i].trimmed();
            break;
        }
        if (target.isEmpty()) {
            err << "Error: install requires a local package file or Fedora package name\n";
            return 1;
        }
        return runAsyncOp(backend, out, err, [&]() {
            if (QFileInfo::exists(target) || target.startsWith("file://")) {
                QString mode;
                const QString kind = Parsers::classifyFilename(QFileInfo(target).fileName());
                if (convertRpm) {
                    if (kind == "flatpakbundle" || kind == "flatpakref") mode = QStringLiteral("flatpak_pkg");
                    else if (kind == "deb") mode = QStringLiteral("deb_pkg");
                    else if (kind == "appimage") mode = QStringLiteral("appimage_pkg");
                    else if (kind == "archive") mode = QStringLiteral("archive_pkg");
                } else if (localExtract) {
                    if (kind == "flatpakbundle" || kind == "flatpakref") mode = QStringLiteral("flatpak_local");
                    else if (kind == "deb") mode = QStringLiteral("deb_local");
                    else if (kind == "rpm") mode = QStringLiteral("rpm_local");
                    else if (kind == "appimage") mode = QStringLiteral("appimage_local");
                    else if (kind == "archive") mode = QStringLiteral("archive_local");
                } else if (fpSystem && (kind == "flatpakbundle" || kind == "flatpakref")) {
                    mode = QStringLiteral("flatpak_system");
                } else if (fpUser && (kind == "flatpakbundle" || kind == "flatpakref")) {
                    mode = QStringLiteral("flatpak_user");
                }
                backend.installLocalFile(target, mode);
            } else {
                QVariantMap item{
                    {"id", "repo:" + target},
                    {"name", target},
                    {"displayName", target},
                    {"source", "repo"},
                    {"kind", "repo"},
                    {"packageId", target},
                    {"repository", "fedora"},
                    {"installable", true},
                };
                backend.installApp(item);
            }
        });
    }

    if (cmd == "remove" || cmd == "uninstall") {
        const QString target = args.value(2).trimmed();
        if (target.isEmpty()) {
            err << "Error: remove requires an app ID or package name\n";
            return 1;
        }
        QString appId = target;
        if (!backend.manifest().contains(appId) && backend.manifest().contains("repo:" + target))
            appId = "repo:" + target;
        return runAsyncOp(backend, out, err, [&]() { backend.uninstallApp(appId); });
    }

    if (cmd == "search") {
        QString source = "all";
        QStringList queryParts;
        for (int i = 2; i < args.size(); ++i) {
            if (args[i] == "--json")
                continue;
            if (args[i] == "--source" && i + 1 < args.size()) {
                source = args[++i];
                continue;
            }
            queryParts.append(args[i]);
        }
        const QString query = queryParts.join(' ').trimmed();
        if (query.isEmpty() && source != "downloads") {
            err << "Error: search requires a query\n";
            return 1;
        }

        QEventLoop loop;
        QObject::connect(&backend, &Backend::searchFinished, &loop, &QEventLoop::quit);
        backend.search(query, source);
        if (backend.searching())
            loop.exec();

        if (!backend.errorMessage().isEmpty() && backend.searchResults().isEmpty()) {
            err << "Error: " << backend.errorMessage() << "\n";
            return 1;
        }

        const QVariantList results = backend.searchResults();
        if (json) {
            QJsonObject root;
            root["query"] = query;
            root["source"] = backend.sourceFilter();
            root["count"] = results.size();
            root["results"] = QJsonArray::fromVariantList(results);
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else if (results.isEmpty()) {
            out << "No matches found.\n";
        } else {
            for (const auto &v : results) {
                const QVariantMap m = v.toMap();
                out << m.value("source").toString() << "/" << m.value("repository").toString() << "\t"
                    << m.value("name").toString() << "\t"
                    << m.value("version").toString() << "\t"
                    << m.value("description").toString() << "\n";
            }
        }
        return 0;
    }

    if (cmd == "check-updates") {
        QEventLoop loop;
        QObject::connect(&backend, &Backend::updateCheckFinished, &loop, &QEventLoop::quit);
        backend.checkUpdates();
        if (backend.checkingUpdates())
            loop.exec();

        if (!backend.errorMessage().isEmpty()) {
            err << "Error: " << backend.errorMessage() << "\n";
            return 1;
        }

        const QVariantList apps = backend.installedApps();
        if (json) {
            QJsonObject root;
            root["updateCount"] = backend.updateCount();
            root["lastCheckedAt"] = backend.lastCheckedAt();
            root["apps"] = QJsonArray::fromVariantList(apps);
            out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        } else {
            out << backend.updateCount() << " update(s) available.\n";
            for (const auto &v : apps) {
                const QVariantMap m = v.toMap();
                if (m.value("updateAvailable").toBool()) {
                    out << "  " << m.value("displayName").toString() << ": "
                        << m.value("installedVersion").toString() << " -> "
                        << m.value("latestVersion").toString() << "\n";
                }
            }
        }
        return 0;
    }

    if (cmd == "upgrade") {
        if (args.contains("--no-flatpak"))
            backend.setSkipFlatpakUpdates(true);
        if (args.contains("--no-appimage"))
            backend.setSkipAppImageUpdates(true);
        QEventLoop checkLoop;
        QObject::connect(&backend, &Backend::updateCheckFinished, &checkLoop, &QEventLoop::quit);
        backend.checkUpdates();
        if (backend.checkingUpdates())
            checkLoop.exec();
        if (backend.updateCount() == 0) {
            out << "All tracked apps are up to date.\n";
            return 0;
        }
        return runAsyncOp(backend, out, err, [&]() { backend.updateAll(); });
    }

    if (cmd == "downgrade") {
        const bool listOnly = args.contains("--list-options");
        QStringList pkgs;
        for (int i = 2; i < args.size(); ++i) {
            if (!args[i].startsWith("--"))
                pkgs.append(args[i]);
        }
        if (pkgs.isEmpty()) {
            err << "Error: downgrade requires at least one package name\n";
            return 1;
        }
        if (listOnly) {
            QJsonArray allArr;
            for (const QString &p : pkgs) {
                backend.fetchDowngradeVersions(p);
                const QVariantList cands = backend.downgradeCandidates();
                if (json) {
                    QJsonObject o;
                    o["package"] = p;
                    o["candidates"] = QJsonArray::fromVariantList(cands);
                    allArr.append(o);
                } else {
                    out << p << ":\n";
                    if (cands.isEmpty()) {
                        out << "  (no older versions available in enabled repos)\n";
                    } else {
                        for (const auto &v : cands) {
                            const QVariantMap m = v.toMap();
                            out << "  " << m.value("nevra").toString() << "\t[" << m.value("repository").toString() << "]\n";
                        }
                    }
                }
            }
            if (json)
                out << QJsonDocument(QJsonObject{{"packages", allArr}}).toJson(QJsonDocument::Indented);
            return 0;
        }
        return runAsyncOp(backend, out, err, [&]() { backend.downgradePackages(pkgs); });
    }

    if (cmd == "versionlock") {
        const QString sub = args.value(2, QStringLiteral("list"));
        if (sub == "list") {
            const QStringList locked = backend.versionLockedPackages();
            if (json) {
                out << QJsonDocument(QJsonObject{{"locked", QJsonArray::fromStringList(locked)}}).toJson(QJsonDocument::Indented);
            } else if (locked.isEmpty()) {
                out << "No packages are currently version-locked.\n";
            } else {
                for (const QString &p : locked)
                    out << p << "\n";
            }
            return 0;
        }
        const QString pkg = args.value(3).trimmed();
        if ((sub == "add" || sub == "delete") && !pkg.isEmpty())
            return runAsyncOp(backend, out, err, [&]() { backend.toggleVersionLock(pkg, sub == "add"); });
        err << "Error: expected 'parcel versionlock [list|add <pkg>|delete <pkg>]'\n";
        return 1;
    }

    if (cmd == "repo") {
        const QString sub = args.value(2, QStringLiteral("list"));
        if (sub == "list") {
            backend.refreshRepositories();
            const QVariantList repos = backend.repositories();
            if (json) {
                out << QJsonDocument(QJsonObject{{"count", repos.size()}, {"repositories", QJsonArray::fromVariantList(repos)}})
                           .toJson(QJsonDocument::Indented);
            } else {
                for (const auto &v : repos) {
                    const QVariantMap m = v.toMap();
                    out << (m.value("enabled").toBool() ? "[enabled] " : "[disabled]") << " "
                        << m.value("id").toString() << "\t" << m.value("name").toString() << "\n";
                }
            }
            return 0;
        }
        if (sub == "enable" || sub == "disable") {
            const QString id = args.value(3).trimmed();
            if (id.isEmpty()) { err << "Error: repo ID required\n"; return 1; }
            return runAsyncOp(backend, out, err, [&]() { backend.setRepositoryEnabled(id, sub == "enable"); });
        }
        if (sub == "copr-enable" || sub == "copr-disable") {
            const QString proj = args.value(3).trimmed();
            if (proj.isEmpty()) { err << "Error: COPR owner/project required\n"; return 1; }
            return runAsyncOp(backend, out, err, [&]() {
                if (sub == "copr-enable") backend.enableCoprRepo(proj);
                else backend.disableCoprRepo(proj);
            });
        }
        if (sub == "rpmfusion") {
            return runAsyncOp(backend, out, err, [&]() { backend.installRpmFusion(true, true); });
        }
        err << "Error: unknown repo subcommand '" << sub << "'\n";
        return 1;
    }

    if (cmd == "history") {
        const QString sub = args.value(2, QStringLiteral("list"));
        if (sub == "list") {
            backend.refreshDnfHistory();
            const QVariantList hist = backend.dnfHistory();
            if (json) {
                out << QJsonDocument(QJsonObject{{"count", hist.size()}, {"transactions", QJsonArray::fromVariantList(hist)}})
                           .toJson(QJsonDocument::Indented);
            } else {
                for (const auto &v : hist) {
                    const QVariantMap m = v.toMap();
                    out << "#" << m.value("id").toInt() << "\t" << m.value("dateTime").toString()
                        << "\t" << m.value("alteredCount").toInt() << " pkgs\t"
                        << m.value("commandLine").toString() << "\n";
                }
            }
            return 0;
        }
        if (sub == "undo") {
            const int txId = args.value(3).toInt();
            if (txId <= 0) { err << "Error: valid transaction ID required\n"; return 1; }
            return runAsyncOp(backend, out, err, [&]() { backend.undoDnfTransaction(txId); });
        }
        err << "Error: expected 'parcel history [list|undo <id>]'\n";
        return 1;
    }

    if (cmd == "firmware") {
        const QString sub = args.value(2, QStringLiteral("list"));
        if (sub == "list" || sub == "updates") {
            backend.refreshFirmware();
            const QVariantList devs = backend.firmwareDevices();
            if (json) {
                QJsonObject root;
                root["available"] = backend.fwupdAvailable();
                root["updateCount"] = backend.firmwareUpdateCount();
                root["error"] = backend.firmwareError();
                root["devices"] = QJsonArray::fromVariantList(devs);
                out << QJsonDocument(root).toJson(QJsonDocument::Indented);
            } else if (!backend.fwupdAvailable()) {
                out << backend.firmwareError() << "\n";
            } else if (devs.isEmpty()) {
                out << "No firmware devices reported by fwupdmgr.\n";
            } else {
                for (const auto &v : devs) {
                    const QVariantMap m = v.toMap();
                    if (sub == "updates" && !m.value("updateAvailable").toBool())
                        continue;
                    out << m.value("name").toString() << "\t" << m.value("currentVersion").toString();
                    if (m.value("updateAvailable").toBool())
                        out << " -> " << m.value("latestVersion").toString() << " [update available]";
                    out << "\n";
                }
            }
            return 0;
        }
        if (sub == "refresh")
            return runAsyncOp(backend, out, err, [&]() { backend.refreshFirmwareMetadata(); });
        if (sub == "update")
            return runAsyncOp(backend, out, err, [&]() { backend.updateFirmware(args.value(3)); });
        err << "Error: expected 'parcel firmware [list|updates|refresh|update]'\n";
        return 1;
    }

    if (cmd == "config-diffs") {
        backend.refreshRpmConfigDiffs();
        const QVariantList diffs = backend.rpmConfigDiffs();
        if (json) {
            out << QJsonDocument(QJsonObject{{"count", diffs.size()}, {"diffs", QJsonArray::fromVariantList(diffs)}})
                       .toJson(QJsonDocument::Indented);
        } else if (diffs.isEmpty()) {
            out << "No .rpmnew or .rpmsave files found under /etc.\n";
        } else {
            for (const auto &v : diffs) {
                const QVariantMap m = v.toMap();
                out << "[" << m.value("kind").toString() << "] " << m.value("rpmFilePath").toString()
                    << " vs " << m.value("configPath").toString() << "\n";
            }
        }
        return 0;
    }

    if (cmd == "cleanup") {
        if (args.contains("--locks"))
            return runAsyncOp(backend, out, err, [&]() { backend.clearStaleDnfLocks(); });
        if (args.contains("--rpmdb"))
            return runAsyncOp(backend, out, err, [&]() { backend.repairRpmDb(); });
        if (args.contains("--flatpak"))
            return runAsyncOp(backend, out, err, [&]() { backend.cleanFlatpakUnused(); });
        if (args.contains("--cache"))
            return runAsyncOp(backend, out, err, [&]() { backend.cleanPackageCaches(); });
        return runAsyncOp(backend, out, err, [&]() { backend.removeOrphanPackages(); });
    }

    err << "Error: unknown command '" << cmd << "'\n";
    printUsage(err);
    return 1;
}

} // namespace Cli
