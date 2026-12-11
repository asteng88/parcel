#include "cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

#include "backend.h"

namespace Cli {

namespace {

void printUsage(QTextStream &out) {
    out << "Usage:\n"
        << "  parcel [open|<file>]                       Open Parcel (or install a local .AppImage / .pkg.tar.* / .deb / archive)\n"
        << "  parcel list [--json]                       List apps tracked through Parcel\n"
        << "  parcel discover [--json]                   Discover existing AppImages, ~/.local/opt apps, and Flatpaks\n"
        << "  parcel downloads [--json]                  List installable packages in ~/Downloads\n"
        << "  parcel install <file>                      Install a local .AppImage, .pkg.tar.*, .deb, archive, or .flatpakref\n"
        << "  parcel search <query> [--source all|downloads|repo|aur|flatpak|github|web] [--json]\n"
        << "                                             Search Arch/Omarchy repos, AUR, Flathub, GitHub, Web, and Downloads\n"
        << "  parcel check-updates [--json]              Check Parcel-tracked apps for updates\n"
        << "  parcel skill install                       Install the Parcel agent skill\n";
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

} // namespace

bool isCliCommand(const QStringList &args) {
    if (args.size() < 2)
        return false;
    const QString &cmd = args[1];
    if (cmd == "open")
        return false;
    return cmd == "list" || cmd == "discover" || cmd == "downloads" || cmd == "install" ||
           cmd == "search" || cmd == "check-updates" ||
           cmd == "skill" || cmd == "--help" || cmd == "-h" ||
           cmd == "--version" || cmd == "-v";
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
        out << "parcel 0.3.0\n";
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
        const QString target = args.value(2).trimmed();
        if (target.isEmpty()) {
            err << "Error: install requires a path to an .AppImage, .pkg.tar.*, .deb, archive, or .flatpakref file\n";
            return 1;
        }
        QEventLoop loop;
        bool ok = false;
        QObject::connect(&backend, &Backend::operationFinished, &loop, [&](bool succeeded) {
            ok = succeeded;
            loop.quit();
        });
        QObject::connect(&backend, &Backend::authPromptChanged, &loop, [&]() {
            if (backend.authPromptPending()) {
                err << "Error: administrator authentication required; open Parcel GUI or run with sudo pacman -U\n";
                backend.cancelAuthPrompt();
                ok = false;
                loop.quit();
            }
        });
        backend.installLocalFile(target);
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

    err << "Error: unknown command '" << cmd << "'\n";
    printUsage(err);
    return 1;
}

} // namespace Cli
