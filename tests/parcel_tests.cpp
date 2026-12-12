#include <QColor>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <signal.h>

#include "askpass.h"
#include "backend.h"
#include "copr_publisher.h"
#include "fedora_tools.h"
#include "manifest.h"
#include "menu_manager.h"
#include "modern_icon_provider.h"
#include "package_inspector.h"
#include "parsers.h"
#include "theme.h"
#include "translator.h"

class ParcelTests : public QObject {
    Q_OBJECT

private slots:
    void manifestAtomicPersistence() {
        QTemporaryDir dir;
        Manifest manifest(dir.path());
        QVERIFY(manifest.load());
        QVERIFY(manifest.apps().isEmpty());

        ParcelApp app;
        app.id = "repo:ripgrep";
        app.name = "ripgrep";
        app.displayName = "ripgrep";
        app.source = "repo";
        app.repository = "extra";
        app.description = "Search tool";
        app.installedVersion = "14.1.0-1";
        app.latestVersion = "14.1.1-1";
        app.updateAvailable = true;
        manifest.upsert(app);
        manifest.setLastCheckedAt("2026-11-30T03:00:00Z");

        QString err;
        QVERIFY2(manifest.save(&err), qPrintable(err));

        Manifest reloaded(dir.path());
        QVERIFY2(reloaded.load(&err), qPrintable(err));
        QCOMPARE(reloaded.apps().size(), 1);
        QCOMPARE(reloaded.updateCount(), 1);
        QCOMPARE(reloaded.lastCheckedAt(), QString("2026-11-30T03:00:00Z"));
        const auto found = reloaded.find("repo:ripgrep");
        QVERIFY(found.has_value());
        QCOMPARE(found->installedVersion, QString("14.1.0-1"));
        QCOMPARE(found->latestVersion, QString("14.1.1-1"));

        QVERIFY(reloaded.remove("repo:ripgrep"));
        QVERIFY(reloaded.save());
        Manifest empty(dir.path());
        QVERIFY(empty.load());
        QVERIFY(empty.apps().isEmpty());
    }

    void githubSearchAndReleaseAssetSelection() {
        const QByteArray searchJson =
            "{\"items\":[{\"name\":\"obsidian-releases\",\"full_name\":\"obsidianmd/obsidian-releases\","
            "\"description\":\"Community plugins and releases\",\"html_url\":\"https://github.com/obsidianmd/obsidian-releases\","
            "\"stargazers_count\":4200,\"owner\":{\"login\":\"obsidianmd\"}}]}";
        QString err;
        const auto results = Parsers::parseGithubSearchJson(searchJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(results.size(), 1);
        QCOMPARE(results[0].id, QString("github:obsidianmd/obsidian-releases"));
        QCOMPARE(results[0].votesOrStars, 4200);

        const QByteArray releaseJson =
            "{\"tag_name\":\"v1.8.4\",\"name\":\"1.8.4\",\"html_url\":\"https://github.com/example/app/releases/tag/v1.8.4\",\"assets\":["
            "{\"name\":\"App-1.8.4-arm64.AppImage\",\"browser_download_url\":\"https://dl/arm64.AppImage\",\"size\":5000},"
            "{\"name\":\"App-1.8.4-x86_64.AppImage.zsync\",\"browser_download_url\":\"https://dl/x64.zsync\",\"size\":100},"
            "{\"name\":\"App-1.8.4-x86_64.AppImage\",\"browser_download_url\":\"https://dl/x64.AppImage\",\"size\":9000}"
            "]}";
        const auto x64 = Parsers::parseGithubReleaseJson(releaseJson, "x86_64");
        QVERIFY(x64.valid);
        QCOMPARE(x64.tagName, QString("v1.8.4"));
        QCOMPARE(x64.assetName, QString("App-1.8.4-x86_64.AppImage"));

        const auto arm64 = Parsers::parseGithubReleaseJson(releaseJson, "aarch64");
        QVERIFY(arm64.valid);
        QCOMPARE(arm64.assetName, QString("App-1.8.4-arm64.AppImage"));

        const QByteArray noAppImageJson = R"({"tag_name": "v1.0.0", "assets": [{"name": "app.dmg", "browser_download_url": "https://dl/app.dmg"}]})";
        const auto none = Parsers::parseGithubReleaseJson(noAppImageJson, "x86_64");
        QVERIFY(!none.valid);
        QVERIFY(!none.error.isEmpty());
    }

    void versionComparison() {
        QCOMPARE(Parsers::compareVersions("1.8.1-1", "1.8.2-1"), -1);
        QCOMPARE(Parsers::compareVersions("1.8.2-1", "1.8.2-1"), 0);
        QCOMPARE(Parsers::compareVersions("1.8.2-2", "1.8.2-1"), 1);
        QCOMPARE(Parsers::compareVersions("v1.2.3", "v1.10.0"), -1);
        QCOMPARE(Parsers::compareVersions("2.0-1", "1:1.0-1"), -1);
    }

    void githubRepoReferenceAndDesktopEntry() {
        QCOMPARE(Parsers::parseGithubRepoReference("https://github.com/omacom/hype/releases"), QString("omacom/hype"));
        QCOMPARE(Parsers::parseGithubRepoReference("obsidianmd/obsidian-releases"), QString("obsidianmd/obsidian-releases"));
        QCOMPARE(Parsers::parseGithubRepoReference("ripgrep"), QString());

        QCOMPARE(Parsers::sanitizeSlug("My Cool App!"), QString("my-cool-app"));
        const QString desktop = Parsers::desktopFileContents("demo", "Demo App", "Does things", "/tmp/demo.AppImage");
        QVERIFY(desktop.contains("Name=Demo App"));
        QVERIFY(desktop.contains("TryExec=/tmp/demo.AppImage"));
        QVERIFY(desktop.contains("X-Parcel-Managed=true"));
    }

    void operationProgressParserTracksDnfAndBuildStages() {
        auto u = Parsers::parseOperationProgress("Updating and loading repositories:", false, 0.0);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.08);

        u = Parsers::parseOperationProgress("[1/2] Installing ripgrep-14.1.1-1.fc45.x86_64", false, 0.50);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.80);
        QVERIFY(u.detail.contains("ripgrep"));

        // Build progress including ANSI codes and Cargo/Ninja/rpmbuild steps
        u = Parsers::parseOperationProgress("Executing(%build): /bin/sh -e /var/tmp/rpm-tmp", true, 0.32);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.48);

        u = Parsers::parseOperationProgress("   Compiling eframe v0.37.0 (https://example.org/egui.git)", true, 0.50);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.50);
        QCOMPARE(u.detail, QString("Compiling eframe v0.37.0"));

        u = Parsers::parseOperationProgress("[5/10] Building CXX object foo.cpp.o", true, 0.50);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.60 && u.progress < 0.65);

        u = Parsers::parseOperationProgress("Wrote: /tmp/RPMS/x86_64/demo-1.0-1.x86_64.rpm", true, 0.78);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.88);

        QCOMPARE(Parsers::formatByteSize(512), QString("512 B"));
        QCOMPARE(Parsers::formatByteSize(2048), QString("2.0 KiB"));
        QCOMPARE(Parsers::formatByteSize(5 * 1024 * 1024), QString("5.00 MiB"));
        QCOMPARE(Parsers::formatByteSize(2048, true), QString("+2.0 KiB"));
        QCOMPARE(Parsers::formatByteSize(-2048, true), QString("-2.0 KiB"));
    }

    void localPackageFileParserHandlesAppImagesAndArchPackages() {
        auto ai = Parsers::parseLocalPackageFile("/home/user/Downloads/artcraft-launcher-0.20.5-linux-x86_64.AppImage");
        QVERIFY(ai.valid);
        QCOMPARE(ai.kind, QString("appimage"));
        QCOMPARE(ai.name, QString("artcraft-launcher"));
        QCOMPARE(ai.displayName, QString("artcraft-launcher"));
        QCOMPARE(ai.version, QString("0.20.5"));
        QCOMPARE(ai.id, QString("local:artcraft-launcher"));

        auto ai2 = Parsers::parseLocalPackageFile("/tmp/Obsidian-1.8.4.AppImage");
        QVERIFY(ai2.valid);
        QCOMPARE(ai2.kind, QString("appimage"));
        QCOMPARE(ai2.name, QString("obsidian"));
        QCOMPARE(ai2.displayName, QString("Obsidian"));
        QCOMPARE(ai2.version, QString("1.8.4"));

        auto ai3 = Parsers::parseLocalPackageFile("/tmp/MyTool-x86_64.appimage");
        QVERIFY(ai3.valid);
        QCOMPARE(ai3.kind, QString("appimage"));
        QCOMPARE(ai3.name, QString("mytool"));
        QCOMPARE(ai3.version, QString());

        auto pkg = Parsers::parseLocalPackageFile("/home/user/Downloads/parcel-0.1.0-1-x86_64.pkg.tar.zst");
        QVERIFY(pkg.valid);
        QCOMPARE(pkg.kind, QString("pkg"));
        QCOMPARE(pkg.name, QString("parcel"));
        QCOMPARE(pkg.version, QString("0.1.0-1"));
        QCOMPARE(pkg.id, QString("repo:parcel"));

        auto sig = Parsers::parseLocalPackageFile("/home/user/Downloads/parcel-0.1.0-1-x86_64.pkg.tar.zst.sig");
        QVERIFY(!sig.valid);

        auto other = Parsers::parseLocalPackageFile("/home/user/Downloads/notes.pdf");
        QVERIFY(!other.valid);
    }

    void backendDiscoversAndInstallsLocalAppImageFromDownloads() {
        QTemporaryDir homeDir;
        QTemporaryDir dataDir;
        const QString dlDir = homeDir.path() + "/Downloads";
        QVERIFY(QDir().mkpath(dlDir));

        const QString aiPath = dlDir + "/demo-tool-1.2.3-linux-x86_64.AppImage";
        write(aiPath, "#!/bin/sh\necho demo\n");
        write(dlDir + "/readme.txt", "ignore me");
        write(dlDir + "/foo-1.0-1-x86_64.pkg.tar.zst", "fake-pkg");

        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", homeDir.path().toUtf8());
        const auto restoreHome = qScopeGuard([&]() { qputenv("HOME", oldHome); });

        Backend backend(dataDir.path(), false, nullptr, dlDir);
        QCOMPARE(backend.downloadsCount(), 2);

        QVariantMap appImageItem;
        for (const QVariant &v : backend.downloadPackages()) {
            const QVariantMap m = v.toMap();
            if (m.value("kind").toString() == "appimage")
                appImageItem = m;
        }
        QVERIFY(!appImageItem.isEmpty());
        QCOMPARE(appImageItem.value("id").toString(), QString("local:demo-tool"));
        QCOMPARE(appImageItem.value("version").toString(), QString("1.2.3"));

        backend.installApp(appImageItem);
        QTRY_VERIFY(!backend.busy());
        QVERIFY(backend.errorMessage().isEmpty());
        QCOMPARE(backend.installedCount(), 1);

        const auto installed = backend.manifest().find("local:demo-tool");
        QVERIFY(installed.has_value());
        QCOMPARE(installed->source, QString("local"));
        QCOMPARE(installed->repository, QString("appimage"));
        QCOMPARE(installed->installedVersion, QString("1.2.3"));
        QVERIFY(QFileInfo::exists(installed->binaryPath));
        QVERIFY(QFileInfo(installed->binaryPath).isExecutable());
        QVERIFY(QFileInfo::exists(installed->symlinkPath));
        QVERIFY(QFileInfo::exists(installed->desktopPath));
        // Original file in Downloads must remain untouched.
        QVERIFY(QFileInfo::exists(aiPath));

        // Uninstall cleanly removes managed copy, symlink, desktop entry, and manifest record.
        const QString binPath = installed->binaryPath;
        const QString linkPath = installed->symlinkPath;
        const QString desktopPath = installed->desktopPath;
        backend.uninstallApp("local:demo-tool");
        QTRY_VERIFY(!backend.busy());
        QCOMPARE(backend.installedCount(), 0);
        QVERIFY(!QFileInfo::exists(binPath));
        QVERIFY(!QFileInfo::exists(linkPath));
        QVERIFY(!QFileInfo::exists(desktopPath));
        QVERIFY(QFileInfo::exists(aiPath));
    }

    void askpassServerRoundTrip() {
        AskpassServer server;
        QString err;
        QVERIFY2(server.start("s3cret-pass", &err), qPrintable(err));
        const QString sockPath = server.socketPath();
        QVERIFY(!sockPath.isEmpty());

        QLocalSocket client;
        client.connectToServer(sockPath, QIODevice::ReadOnly);
        QVERIFY(client.waitForConnected(1000));
        QTRY_VERIFY(client.bytesAvailable() > 0);
        QCOMPARE(QString::fromUtf8(client.readAll()).trimmed(), QString("s3cret-pass"));

        server.stop();
        QVERIFY(!QFile::exists(sockPath));
    }

    void backendUninstallsGithubAppCleanly() {
        QTemporaryDir dir;
        const QString appDir = dir.path() + "/apps/demo";
        QVERIFY(QDir().mkpath(appDir));
        const QString binPath = appDir + "/Demo.AppImage";
        const QString linkPath = dir.path() + "/demo-link";
        const QString desktopPath = dir.path() + "/parcel-demo.desktop";
        write(binPath, "fake-appimage");
        write(linkPath, "fake-link");
        write(desktopPath, "[Desktop Entry]\n");

        Manifest manifest(dir.path());
        ParcelApp app;
        app.id = "github:example/demo";
        app.name = "demo";
        app.displayName = "Demo";
        app.source = "github";
        app.repository = "example/demo";
        app.installedVersion = "v1.0.0";
        app.latestVersion = "v1.0.0";
        app.binaryPath = binPath;
        app.symlinkPath = linkPath;
        app.desktopPath = desktopPath;
        manifest.upsert(app);
        QVERIFY(manifest.save());

        Backend backend(dir.path(), false);
        QCOMPARE(backend.installedCount(), 1);
        backend.uninstallApp("github:example/demo");
        QCOMPARE(backend.installedCount(), 0);
        QVERIFY(!QFile::exists(binPath));
        QVERIFY(!QFile::exists(linkPath));
        QVERIFY(!QFile::exists(desktopPath));
    }

    void backendCancelsRunningProcessWithoutCrashing() {
        QTemporaryDir dir;
        const QString binDir = dir.path() + "/bin";
        QVERIFY(QDir().mkpath(binDir));

        const QString fakeSudo = binDir + "/sudo";
        write(fakeSudo,
              "#!/bin/sh\n"
              "if [ \"$1\" = \"-n\" ]; then exit 0; fi\n"
              "if [ \"$1\" = \"-A\" ]; then shift; fi\n"
              "exec \"$@\"\n");
        QVERIFY(QFile::setPermissions(fakeSudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString childPidFile = dir.path() + "/child.pid";
        const QString fakeDnf5 = binDir + "/dnf5";
        write(fakeDnf5,
              "#!/bin/sh\n"
              "sleep 30 &\n"
              "echo $! > '" + childPidFile.toUtf8() + "'\n"
              "wait\n");
        QVERIFY(QFile::setPermissions(fakeDnf5, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", binDir.toUtf8() + ":" + oldPath);
        const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

        Backend backend(dir.path(), false);
        QVariantMap item;
        item.insert("id", "repo:demo");
        item.insert("name", "demo");
        item.insert("displayName", "Demo");
        item.insert("source", "repo");
        backend.installApp(item);

        QTRY_VERIFY(QFile::exists(childPidFile));
        QFile pidFile(childPidFile);
        QVERIFY(pidFile.open(QIODevice::ReadOnly));
        const qint64 childPid = QString::fromUtf8(pidFile.readAll()).trimmed().toLongLong();
        QVERIFY(childPid > 0);
        QVERIFY(backend.busy());

        backend.cancelOperation();

        QVERIFY(!backend.busy());
        QVERIFY(backend.errorMessage().isEmpty());
        QTRY_VERIFY(::kill(static_cast<pid_t>(childPid), 0) != 0);
    }

    void dnfOptionsBuildFlagsAndPersist() {
        QTemporaryDir dir;
        {
            Backend backend(dir.path(), false);
            QCOMPARE(backend.plainTextLog(), true);

            const QStringList defaultArgs = backend.buildDnfArgs("install", {"ripgrep"});
            QVERIFY(defaultArgs.contains("install"));
            QVERIFY(defaultArgs.contains("-y"));
            QVERIFY(defaultArgs.contains("ripgrep"));

            backend.setPlainTextLog(false);
            backend.setSkipFlatpakUpdates(true);
            backend.setSkipAppImageUpdates(true);
            backend.setDnfBestAvailable(true);
            backend.setDnfSkipBroken(true);

            const QStringList customArgs = backend.buildDnfArgs("upgrade", {"ripgrep"});
            QVERIFY(customArgs.contains("--best"));
            QVERIFY(customArgs.contains("--skip-broken"));
            QVERIFY(!customArgs.contains("--setopt=color=never"));
        }

        // Reload in a fresh Backend instance to confirm settings.json persistence.
        Backend reloaded(dir.path(), false);
        QCOMPARE(reloaded.plainTextLog(), false);
        QCOMPARE(reloaded.skipFlatpakUpdates(), true);
        QCOMPARE(reloaded.skipAppImageUpdates(), true);
        QCOMPARE(reloaded.dnfBestAvailable(), true);
        QCOMPARE(reloaded.dnfSkipBroken(), true);

        reloaded.resetOptions();
        QCOMPARE(reloaded.plainTextLog(), true);
        QCOMPARE(reloaded.skipFlatpakUpdates(), false);
        QCOMPARE(reloaded.dnfBestAvailable(), true);
        QCOMPARE(reloaded.dnfSkipBroken(), false);
    }

    void dnfProcessReceivesConfiguredFlagsClosedStdinAndStripsAnsi() {
        QTemporaryDir dir;
        const QString binDir = dir.path() + "/bin";
        QVERIFY(QDir().mkpath(binDir));

        const QString fakeSudo = binDir + "/sudo";
        write(fakeSudo,
              "#!/bin/sh\n"
              "if [ \"$1\" = \"-n\" ]; then exit 0; fi\n"
              "if [ \"$1\" = \"-A\" ]; then shift; fi\n"
              "exec \"$@\"\n");
        QVERIFY(QFile::setPermissions(fakeSudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString fakeRpm = binDir + "/rpm";
        write(fakeRpm, "#!/bin/sh\necho 'demo\t1.0.0-1.fc45'\n");
        QVERIFY(QFile::setPermissions(fakeRpm, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString argsFile = dir.path() + "/dnf_args.txt";
        const QString fakeDnf5 = binDir + "/dnf5";
        write(fakeDnf5,
              "#!/bin/sh\n"
              "if [ \"$1\" != \"install\" ]; then exit 0; fi\n"
              "printf '%s\\n' \"$@\" > '" + argsFile.toUtf8() + "'\n"
              "printf '\\033[1m[1/1] Installing demo-1.0.0-1.fc45.x86_64\\033[0m\\n'\n"
              "read line || true\n"
              "exit 0\n");
        QVERIFY(QFile::setPermissions(fakeDnf5, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", binDir.toUtf8() + ":" + oldPath);
        const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

        Backend backend(dir.path(), false);
        QVariantMap item;
        item.insert("id", "repo:demo");
        item.insert("name", "demo");
        item.insert("displayName", "Demo");
        item.insert("source", "repo");
        backend.installApp(item);

        QTRY_VERIFY(!backend.busy());
        QVERIFY2(backend.errorMessage().isEmpty(), qPrintable(backend.errorMessage()));
        QVERIFY(QFile::exists(argsFile));
        QFile f(argsFile);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString recorded = QString::fromUtf8(f.readAll());
        QVERIFY(recorded.contains("install\n"));
        QVERIFY(recorded.contains("-y\n"));
        QVERIFY(recorded.contains("demo\n"));
        QVERIFY(backend.activityLog().contains("[1/1] Installing demo-1.0.0-1.fc45.x86_64"));
        QVERIFY(!backend.activityLog().contains("\x1b["));
    }

    void themeModernRustPresetsAndIconProvider() {
        QTemporaryDir dir;
        const QByteArray oldCfg = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        const auto restoreCfg = qScopeGuard([&]() { qputenv("XDG_CONFIG_HOME", oldCfg); });

        Theme theme;
        QVERIFY(!theme.accent().isEmpty());
        QVERIFY(theme.accent().startsWith('#'));
        const QStringList presets = theme.availablePresets();
        QVERIFY(presets.contains("fluent-light"));
        QVERIFY(presets.contains("fluent-dark"));
        QVERIFY(presets.contains("cosmo"));
        QVERIFY(presets.contains("darkly"));
        QVERIFY(presets.contains("cyborg"));
        QVERIFY(presets.contains("minty"));
        QVERIFY(presets.contains("dracula"));
        QVERIFY(presets.contains("obsidian-paper"));

        for (const QString &p : presets) {
            QVERIFY(theme.presetSwatch(p).startsWith('#'));
            QVERIFY(!theme.presetDisplayName(p).isEmpty());
        }

        ModernIconProvider provider;
        QSize sz;
        const QImage img = provider.requestImage("package?fg=%23f5f5f5&accent=%2360cdff", &sz, QSize(32, 32));
        QVERIFY(!img.isNull());
        QCOMPARE(img.size(), QSize(32, 32));
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Install").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Install": "Instalar", "Search": "Pesquisar"})");
        write(dir.path() + "/pt-BR.json", R"({"Search": "Buscar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Search"), QString("Buscar"));
        QCOMPARE(translator.translate("Main", "Install"), QString("Instalar"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n apps": {"one": "%n app", "other": "%n apps"}})");
        write(dir.path() + "/ru.json", R"({"%n apps": {"one": "%n приложение", "few": "%n приложения", "many": "%n приложений", "other": "%n приложения"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n apps", nullptr, 21), QString("%n приложение"));
        QCOMPARE(translator.translate("Main", "%n apps", nullptr, 22), QString("%n приложения"));
        QCOMPARE(translator.translate("Main", "%n apps", nullptr, 25), QString("%n приложений"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

    void menuManagerCategoryInferenceAndEntries() {
        QCOMPARE(MenuManager::inferMenuCategory("Obsidian", "Markdown knowledge base"), QString("Office"));
        QCOMPARE(MenuManager::inferMenuCategory("Antigravity IDE", "Agentic developer workspace"), QString("Development"));
        QCOMPARE(MenuManager::inferMenuCategory("Mailcraft", "Email client"), QString("Network"));
        QCOMPARE(MenuManager::inferMenuCategory("RandomTool", "Does things", "TextEditor;"), QString("Utility"));
        QCOMPARE(MenuManager::inferMenuCategory("RandomTool", "", "Game;ActionGame;"), QString("Game"));
        QCOMPARE(MenuManager::inferMenuCategory("Obsidian", "", "", "Science"), QString("Science"));

        QCOMPARE(MenuManager::normalizeCategoriesLine("TextEditor;Office;Utility;", "Development"),
                 QString("Development;TextEditor;"));

        QTemporaryDir homeDir;
        const QString appsDir = homeDir.path() + "/.local/share/applications";
        const auto res = MenuManager::ensureMenuEntry(
            "UpNote", "upnote", "Auto (Recommended)", "appimage", "upnote",
            "Notes app", "\"/tmp/upnote\" %U", "upnote", {}, appsDir, false);
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.category, QString("Office"));
        QVERIFY(QFileInfo::exists(res.desktopPath));
        QVERIFY(MenuManager::isUserDesktopEntry(res.desktopPath, appsDir));

        const auto parsed = MenuManager::parseDesktopFile(res.desktopPath);
        QCOMPARE(parsed.value("Name"), QString("UpNote"));
        QCOMPARE(parsed.value("Categories"), QString("Office;"));
        QVERIFY(MenuManager::removeMenuEntry(res.desktopPath, appsDir, false));
        QVERIFY(!QFileInfo::exists(res.desktopPath));
    }

    void flathubWebAndOnlineUpdateParsers() {
        const QByteArray fhJson =
            "{\"hits\":[{\"app_id\":\"md.obsidian.Obsidian\",\"name\":\"Obsidian\",\"summary\":\"Markdown notes\",\"arches\":[\"x86_64\",\"aarch64\"],\"installs_last_month\":50000}]}";
        QString err;
        const auto fhRes = Parsers::parseFlathubSearchJson(fhJson, "x86_64", &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(fhRes.size(), 1);
        QCOMPARE(fhRes[0].id, QString("flatpak:md.obsidian.Obsidian"));
        QCOMPARE(fhRes[0].displayName, QString("Obsidian"));
        QCOMPARE(fhRes[0].kind, QString("flatpak"));

        const auto fpList = Parsers::parseFlatpakListOutput("md.obsidian.Obsidian\tObsidian\t1.8.4\tflathub\tuser\n");
        QCOMPARE(fpList.size(), 1);
        QCOMPARE(fpList[0].appId, QString("md.obsidian.Obsidian"));
        QCOMPARE(fpList[0].systemScope, false);

        const auto fpUpd = Parsers::parseFlatpakUpdatesOutput("md.obsidian.Obsidian\t1.8.9\n");
        QCOMPARE(fpUpd.value("md.obsidian.Obsidian"), QString("1.8.9"));
        QCOMPARE(Parsers::parseFlatpakRefAppId("[Flatpak Ref]\nName=org.videolan.VLC\n"), QString("org.videolan.VLC"));

        // DuckDuckGo HTML + webpage download link scanner
        const QString ddgHtml =
            "<div class=\"result\"><a class=\"result__a\" href=\"//duckduckgo.com/l/?uddg=https%3A%2F%2Fexample.org%2Fdownload\">Example App</a><a class=\"result__snippet\">Download for Linux</a></div>"
            "<div class=\"result\"><a class=\"result__a\" href=\"https://example.org/files/Tool-2.0.0-x86_64.AppImage\">Direct</a><div class=\"result__snippet\">AppImage</div></div>";
        const auto webRes = Parsers::parseDuckDuckGoHtml(ddgHtml, "x86_64", 10);
        QCOMPARE(webRes.size(), 2);
        QCOMPARE(webRes[0].kind, QString("webpage"));
        QCOMPARE(webRes[0].url, QString("https://example.org/download"));
        QCOMPARE(webRes[1].kind, QString("appimage"));
        QCOMPARE(webRes[1].downloadUrl, QString("https://example.org/files/Tool-2.0.0-x86_64.AppImage"));

        const QString pageHtml =
            "<a href=\"/dl/app-3.1.0-linux-x86_64.tar.gz\">Linux Tarball</a>"
            "<a href=\"/dl/app-3.1.0-x86_64.AppImage\">AppImage</a>"
            "<a href=\"/dl/app-3.1.0-win64.exe\">Windows</a>";
        const auto pageLinks = Parsers::parseWebpageLinuxDownloads(pageHtml, "https://example.org/downloads/", "x86_64");
        QCOMPARE(pageLinks.size(), 2);
        QCOMPARE(pageLinks[0].kind, QString("appimage"));
        QCOMPARE(pageLinks[0].downloadUrl, QString("https://example.org/dl/app-3.1.0-x86_64.AppImage"));
        QCOMPARE(pageLinks[1].kind, QString("archive"));

        // Electron update manifest (YAML + JSON)
        const QString yml = "version: 2.4.0\nfiles:\n  - url: Demo-2.4.0-x86_64.AppImage\n  - url: Demo-2.4.0-arm64.AppImage\n";
        const auto mf = Parsers::parseElectronUpdateManifest(yml, "https://cdn.example.org/releases/latest-linux.yml", "x86_64");
        QVERIFY(mf.valid);
        QCOMPARE(mf.version, QString("2.4.0"));
        QCOMPARE(mf.downloadUrl, QString("https://cdn.example.org/releases/Demo-2.4.0-x86_64.AppImage"));

        // Manual online source parsing
        const auto sGh = Parsers::parseManualOnlineSource("owner/cool-app");
        QVERIFY(sGh.valid);
        QCOMPARE(sGh.githubRepo, QString("owner/cool-app"));
        const auto sUrl = Parsers::parseManualOnlineSource("https://updates.example.org/latest-linux.yml");
        QVERIFY(sUrl.valid);
        QCOMPARE(sUrl.updateFeedUrl, QString("https://updates.example.org/latest-linux.yml"));
        const auto sClear = Parsers::parseManualOnlineSource("   ");
        QVERIFY(sClear.valid && sClear.cleared);
        const auto sBad = Parsers::parseManualOnlineSource("not a valid source");
        QVERIFY(!sBad.valid);

        // Extended local file types
        QCOMPARE(Parsers::parseLocalPackageFile("/tmp/upnote_9.0.0_amd64.deb").kind, QString("deb"));
        QCOMPARE(Parsers::parseLocalPackageFile("/tmp/myide-1.4.2-linux-x86_64.tar.gz").kind, QString("archive"));
        QCOMPARE(Parsers::parseLocalPackageFile("/tmp/org.gimp.GIMP.flatpakref").kind, QString("flatpakref"));
        QCOMPARE(Parsers::parseLocalPackageFile("/tmp/install-tool.sh").kind, QString("script"));
    }

    void asarArchiveAndDebInspectionAndLocalInstall() {
        QTemporaryDir td;
        QTemporaryDir homeDir;

        // 1. Build a real .tar.gz containing Electron product.json, app-update.yml, app.asar (with icon.png), executable, and chrome-sandbox.
        const QString srcRoot = td.path() + "/DemoApp-1.2.3";
        QVERIFY(QDir().mkpath(srcRoot + "/resources/app"));
        QVERIFY(QDir().mkpath(srcRoot + "/bin"));
        write(srcRoot + "/demoapp", "#!/bin/sh\necho demo\n");
        QFile::setPermissions(srcRoot + "/demoapp", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(srcRoot + "/bin/demoapp", "#!/bin/sh\nexec ../demoapp \"$@\"\n");
        QFile::setPermissions(srcRoot + "/bin/demoapp", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(srcRoot + "/chrome-sandbox", "sandbox-bin");
        write(srcRoot + "/resources/app-update.yml", "provider: generic\nurl: https://cdn.example.org/demo\n");
        write(srcRoot + "/resources/app/product.json",
              "{\"nameLong\":\"Demo Studio\",\"ideVersion\":\"2.1.0\",\"urlProtocol\":\"demostudio\",\"applicationName\":\"demo-studio\",\"homepageUrl\":\"https://demo.example.org/docs\"}");

        // Construct a real binary ASAR with package.json and icon.png.
        const QByteArray asarPkg = "{\"description\":\"Great demo IDE\"}";
        const QByteArray asarIcon = "\x89PNG\r\n\x1a\nFAKEPNGDATA";
        const QByteArray hdrJson = QString(
            "{\"files\":{\"package.json\":{\"size\":%1,\"offset\":\"0\"},\"icon.png\":{\"size\":%2,\"offset\":\"%1\"}}}")
            .arg(asarPkg.size()).arg(asarIcon.size()).toUtf8();
        QByteArray asarBytes;
        auto appendLe32 = [&](quint32 v) {
            quint32 le = qToLittleEndian(v);
            asarBytes.append(reinterpret_cast<const char *>(&le), 4);
        };
        const quint32 jsonLen = static_cast<quint32>(hdrJson.size());
        const quint32 paddedJsonLen = (jsonLen + 3u) & ~3u;
        const quint32 headerSize = paddedJsonLen + 8u;
        appendLe32(4u);
        appendLe32(headerSize);
        appendLe32(paddedJsonLen + 4u);
        appendLe32(jsonLen);
        asarBytes.append(hdrJson);
        asarBytes.append(QByteArray(static_cast<int>(paddedJsonLen - jsonLen), '\0'));
        asarBytes.append(asarPkg);
        asarBytes.append(asarIcon);
        write(srcRoot + "/resources/app.asar", asarBytes);

        const QString tarPath = td.path() + "/DemoApp-2.1.0-linux-x86_64.tar.gz";
        QProcess tarProc;
        tarProc.setWorkingDirectory(td.path());
        tarProc.start("tar", {"-czf", tarPath, "DemoApp-1.2.3"});
        QVERIFY(tarProc.waitForFinished(10000) && tarProc.exitCode() == 0);

        const auto arcMeta = PackageInspector::inspectArchive(tarPath);
        QVERIFY2(arcMeta.valid, qPrintable(arcMeta.error));
        QCOMPARE(arcMeta.appName, QString("Demo Studio"));
        QCOMPARE(arcMeta.slug, QString("demo-studio"));
        QCOMPARE(arcMeta.version, QString("2.1.0"));
        QCOMPARE(arcMeta.mainExecutable, QString("demoapp"));
        QCOMPARE(arcMeta.cliExecutable, QString("bin/demoapp"));
        QCOMPARE(arcMeta.hasChromeSandbox, true);
        QCOMPARE(arcMeta.urlScheme, QString("demostudio"));
        QCOMPARE(arcMeta.updateFeedUrl, QString("https://cdn.example.org/demo"));
        QCOMPARE(arcMeta.asarIconEntry, QString("icon.png"));

        const QString spec = PackageInspector::generateRpmSpecFromArchive("DemoApp.tar.gz", arcMeta, "Development");
        QVERIFY(spec.contains("Name:           demo-studio"));
        QVERIFY(spec.contains("chmod 4755"));

        const auto arcInst = PackageInspector::installArchiveLocal(tarPath, arcMeta, true, "Development", {}, homeDir.path());
        QVERIFY2(arcInst.ok, qPrintable(arcInst.error));
        QVERIFY(QFileInfo::exists(arcInst.installPath + "/demoapp"));
        QVERIFY(QFileInfo::exists(arcInst.symlinkPath));
        QVERIFY(QFileInfo::exists(arcInst.desktopPath));
        QVERIFY(QFileInfo::exists(homeDir.path() + "/.local/share/icons/hicolor/512x512/apps/demo-studio.png"));

        const auto dirHints = PackageInspector::inspectInstalledDirMetadata(arcInst.installPath);
        QCOMPARE(dirHints.updateFeedUrl, QString("https://cdn.example.org/demo"));

        PackageInspector::uninstallLocalOptDir(arcMeta.slug, arcInst.installPath, homeDir.path());
        QVERIFY(!QDir(arcInst.installPath).exists());
        QVERIFY(!QFileInfo::exists(arcInst.symlinkPath));

        // 2. Build a real .deb (Unix ar archive containing control.tar.gz + data.tar.gz) and test inspectDeb + installDebLocal.
        const QString debWork = td.path() + "/debwork";
        QVERIFY(QDir().mkpath(debWork + "/ctrl"));
        QVERIFY(QDir().mkpath(debWork + "/data/opt/NoteBox"));
        QVERIFY(QDir().mkpath(debWork + "/data/usr/bin"));
        QVERIFY(QDir().mkpath(debWork + "/data/usr/share/applications"));
        write(debWork + "/ctrl/control",
              "Package: notebox\nVersion: 1:3.4.5-1\nArchitecture: amd64\nHomepage: https://github.com/example/notebox\nDescription: Markdown notebook app\n");
        write(debWork + "/data/opt/NoteBox/chrome-sandbox", "sandbox");
        write(debWork + "/data/usr/bin/notebox", "#!/bin/sh\necho notebox\n");
        QFile::setPermissions(debWork + "/data/usr/bin/notebox", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(debWork + "/data/usr/share/applications/notebox.desktop",
              "[Desktop Entry]\nName=NoteBox\nExec=/opt/NoteBox/notebox %U\nType=Application\n");

        QProcess pCtrl;
        pCtrl.setWorkingDirectory(debWork + "/ctrl");
        pCtrl.start("tar", {"-czf", debWork + "/control.tar.gz", "control"});
        QVERIFY(pCtrl.waitForFinished(10000) && pCtrl.exitCode() == 0);

        QProcess pData;
        pData.setWorkingDirectory(debWork + "/data");
        pData.start("tar", {"-czf", debWork + "/data.tar.gz", "opt", "usr"});
        QVERIFY(pData.waitForFinished(10000) && pData.exitCode() == 0);

        write(debWork + "/debian-binary", "2.0\n");
        const QString debPath = td.path() + "/notebox_3.4.5_amd64.deb";
        QProcess pAr;
        pAr.setWorkingDirectory(debWork);
        pAr.start("ar", {"rcs", debPath, "debian-binary", "control.tar.gz", "data.tar.gz"});
        QVERIFY(pAr.waitForFinished(10000) && pAr.exitCode() == 0);

        const auto debMeta = PackageInspector::inspectDeb(debPath);
        QVERIFY2(debMeta.valid, qPrintable(debMeta.error));
        QCOMPARE(debMeta.packageName, QString("notebox"));
        QCOMPARE(debMeta.version, QString("3.4.5"));
        QCOMPARE(debMeta.hasChromeSandbox, true);
        QCOMPARE(debMeta.homepage, QString("https://github.com/example/notebox"));

        const auto debInst = PackageInspector::installDebLocal(debPath, debMeta, true, "Auto (Recommended)", {}, homeDir.path());
        QVERIFY2(debInst.ok, qPrintable(debInst.error));
        QCOMPARE(debInst.menuCategory, QString("Office"));
        QVERIFY(QFileInfo::exists(debInst.desktopPath));
        const auto debDf = MenuManager::parseDesktopFile(debInst.desktopPath);
        QVERIFY(debDf.value("Exec").contains("--no-sandbox"));
        QVERIFY(debDf.value("Exec").contains(homeDir.path() + "/.local/opt/notebox/opt/NoteBox/notebox"));

        PackageInspector::uninstallLocalOptDir(debMeta.slug, debInst.installPath, homeDir.path());
        QVERIFY(!QDir(debInst.installPath).exists());
    }

    void backendDiscoversAppsManagesMenuAndForget() {
        QTemporaryDir homeDir;
        QTemporaryDir dataDir;
        QVERIFY(QDir().mkpath(homeDir.path() + "/Applications"));
        QVERIFY(QDir().mkpath(homeDir.path() + "/.local/opt/my-editor"));
        write(homeDir.path() + "/Applications/Mailcraft-0.16.0-linux-x86_64.AppImage", "#!/bin/sh\necho mail\n");
        write(homeDir.path() + "/.local/opt/my-editor/app-update.yml", "provider: github\nowner: acme\nrepo: my-editor\n");

        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", homeDir.path().toUtf8());
        const auto restoreHome = qScopeGuard([&]() { qputenv("HOME", oldHome); });

        Backend backend(dataDir.path(), false, nullptr, homeDir.path() + "/Downloads");
        const int added = backend.discoverInstalledApps();
        QVERIFY(added >= 2);
        QVERIFY(backend.manifest().contains("local:mailcraft"));
        QVERIFY(backend.manifest().contains("archive:my-editor"));
        QCOMPARE(backend.manifest().find("archive:my-editor")->githubRepo, QString("acme/my-editor"));

        backend.addOrUpdateMenuEntry("local:mailcraft", "Network");
        const auto mail = backend.manifest().find("local:mailcraft");
        QVERIFY(mail.has_value());
        QVERIFY(mail->inMenu);
        QCOMPARE(mail->menuCategory, QString("Network"));
        QVERIFY(backend.canRemoveMenuEntry("local:mailcraft"));

        backend.removeMenuEntry("local:mailcraft");
        QVERIFY(!backend.manifest().find("local:mailcraft")->inMenu);

        backend.forgetApp("local:mailcraft");
        QVERIFY(!backend.manifest().contains("local:mailcraft"));
        // File must still exist after forget.
        QVERIFY(QFileInfo::exists(homeDir.path() + "/Applications/Mailcraft-0.16.0-linux-x86_64.AppImage"));
    }

    void rpmAndAppImageSpecGeneration() {
        const auto rpmInfo = Parsers::parseLocalPackageFile("/tmp/super-app-2.4.1-1.x86_64.rpm");
        QVERIFY(rpmInfo.valid);
        QCOMPARE(rpmInfo.kind, QString("rpm"));
        QCOMPARE(rpmInfo.name, QString("super-app"));
        QCOMPARE(rpmInfo.version, QString("2.4.1"));

        const QString appImgSpec = PackageInspector::generateRpmSpecFromAppImage(
            "NotesApp-1.5.0-x86_64.AppImage", "notesapp", "NotesApp", "1.5.0",
            "Markdown notes", "https://github.com/acme/notesapp", "Office");
        QVERIFY(appImgSpec.contains("Name:           notesapp"));
        QVERIFY(appImgSpec.contains("--appimage-extract"));
        QVERIFY(appImgSpec.contains("/opt/notesapp/AppRun"));
        QVERIFY(appImgSpec.contains("Categories=Office;"));
    }

    void searchResultRankingAndInstallability() {
        SearchResult fedoraRepo;
        fedoraRepo.name = "obsidian";
        fedoraRepo.displayName = "obsidian";
        fedoraRepo.source = "repo";
        fedoraRepo.kind = "repo";
        fedoraRepo.repository = "fedora";

        SearchResult coprPkg;
        coprPkg.name = "obsidian";
        coprPkg.displayName = "obsidian";
        coprPkg.source = "copr";
        coprPkg.kind = "copr";
        coprPkg.repository = "copr:user/obsidian";

        SearchResult flatpak;
        flatpak.name = "Obsidian";
        flatpak.displayName = "Obsidian";
        flatpak.source = "flatpak";
        flatpak.kind = "flatpak";

        SearchResult webPage;
        webPage.name = "Obsidian Download";
        webPage.displayName = "Obsidian Download";
        webPage.source = "web";
        webPage.kind = "webpage";

        SearchResult wrongArch;
        wrongArch.name = "obsidian";
        wrongArch.displayName = "Obsidian";
        wrongArch.source = "github";
        wrongArch.kind = "appimage";
        wrongArch.assetName = (Parsers::hostArch() == "x86_64")
                                  ? "Obsidian-1.6.0-arm64.AppImage"
                                  : "Obsidian-1.6.0-x86_64.AppImage";

        SearchResult missingCopr;
        missingCopr.name = "obsidian";
        missingCopr.displayName = "obsidian";
        missingCopr.source = "copr";
        missingCopr.kind = "copr";

        Parsers::evaluateAndRankSearchResult(fedoraRepo, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(coprPkg, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(flatpak, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(webPage, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(wrongArch, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(missingCopr, "obsidian", false, true, true);

        QVERIFY(fedoraRepo.installable);
        QVERIFY(coprPkg.installable);
        QVERIFY(flatpak.installable);
        QVERIFY(webPage.installable);
        QVERIFY(!wrongArch.installable);
        QVERIFY(!wrongArch.unavailableReason.isEmpty());
        QVERIFY(!missingCopr.installable);
        QVERIFY(missingCopr.unavailableReason.contains("copr"));

        QVERIFY(fedoraRepo.installScore > coprPkg.installScore);
        QVERIFY(coprPkg.installScore > flatpak.installScore);
        QVERIFY(flatpak.installScore > webPage.installScore);
        QVERIFY(webPage.installScore > wrongArch.installScore);
        QVERIFY(wrongArch.installScore < 0);
    }

    void previousVersionPromptUninstallsOlderAppMenuAndDownload() {
        QTemporaryDir homeDir;
        QTemporaryDir dataDir;
        const QString dlDir = homeDir.path() + "/Downloads";
        QVERIFY(QDir().mkpath(dlDir));

        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", homeDir.path().toUtf8());
        const auto restoreHome = qScopeGuard([&]() { qputenv("HOME", oldHome); });

        // 1. Install older version 1.0.0 as a local AppImage from Downloads.
        const QString oldAppImg = dlDir + "/CraftTool-1.0.0-x86_64.AppImage";
        write(oldAppImg, "#!/bin/sh\necho craft 1.0.0\n");

        Backend backend(dataDir.path(), false, nullptr, dlDir);
        backend.installLocalFile(oldAppImg);
        QTRY_VERIFY(!backend.busy());
        QVERIFY(backend.manifest().contains("local:crafttool"));
        QVERIFY(!backend.previousVersionPromptPending());
        const QString oldDesktop = backend.manifest().find("local:crafttool")->desktopPath;
        QVERIFY(QFileInfo::exists(oldDesktop));

        // 2. Build a newer 2.0.0 Linux archive in Downloads (different install path & manifest ID: archive:crafttool).
        QTemporaryDir srcStage;
        QVERIFY(QDir().mkpath(srcStage.path() + "/crafttool-2.0.0/bin"));
        write(srcStage.path() + "/crafttool-2.0.0/package.json",
              R"({"name":"crafttool","productName":"CraftTool","version":"2.0.0","description":"Craft Tool"})");
        write(srcStage.path() + "/crafttool-2.0.0/bin/crafttool", "#!/bin/sh\necho craft 2.0.0\n");
        QVERIFY(QFile::setPermissions(srcStage.path() + "/crafttool-2.0.0/bin/crafttool",
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QString newArchive = dlDir + "/crafttool-2.0.0-linux-x86_64.tar.gz";
        QProcess tarProc;
        tarProc.start("tar", {"-czf", newArchive, "-C", srcStage.path(), "crafttool-2.0.0"});
        QVERIFY(tarProc.waitForFinished(10000));
        QCOMPARE(tarProc.exitCode(), 0);

        // Give the older AppImage a distinct desktop path so we verify old menu entry removal vs new menu retention.
        ParcelApp oldEntry = *backend.manifest().find("local:crafttool");
        const QString legacyDesktop = homeDir.path() + "/.local/share/applications/legacy-crafttool.desktop";
        QVERIFY(QFile::copy(oldDesktop, legacyDesktop));
        oldEntry.desktopPath = legacyDesktop;
        // Re-save through manifest by writing the JSON via a helper Backend reload.
        {
            Manifest m(dataDir.path());
            QVERIFY(m.load());
            m.upsert(oldEntry);
            QVERIFY(m.save());
        }
        Backend backend2(dataDir.path(), false, nullptr, dlDir);
        QVERIFY(backend2.manifest().contains("local:crafttool"));

        // Install newer 2.0.0 archive locally.
        backend2.installLocalFile(newArchive);
        QTRY_VERIFY(!backend2.busy());
        QVERIFY(backend2.manifest().contains("archive:crafttool"));

        // Prompt must appear for the non-overwritten older version + old download!
        QVERIFY(backend2.previousVersionPromptPending());
        QVERIFY2(backend2.previousVersionPromptTitle().contains("crafttool", Qt::CaseInsensitive),
                 qPrintable(backend2.previousVersionPromptTitle()));
        QVERIFY2(backend2.previousVersionPromptBody().contains("1.0.0"),
                 qPrintable(backend2.previousVersionPromptBody()));
        QVERIFY2(backend2.previousVersionPromptBody().contains("CraftTool-1.0.0-x86_64.AppImage"),
                 qPrintable(backend2.previousVersionPromptBody()));

        // Confirm removal -> old version uninstalled, old menu entry removed, old download deleted, new version intact!
        backend2.confirmRemovePreviousVersion();
        QTRY_VERIFY(!backend2.busy());
        QVERIFY(!backend2.previousVersionPromptPending());
        QVERIFY(!backend2.manifest().contains("local:crafttool"));
        QVERIFY(backend2.manifest().contains("archive:crafttool"));
        QVERIFY(!QFileInfo::exists(legacyDesktop));
        QVERIFY(!QFileInfo::exists(oldAppImg));
        QVERIFY(QFileInfo::exists(newArchive));
        QVERIFY(QFileInfo::exists(backend2.manifest().find("archive:crafttool")->desktopPath));
    }

    void menuManagerDetectsAndDeduplicatesBrokenAndDuplicateEntries() {
        QTemporaryDir sysDir;
        QTemporaryDir userDir;

        // Valid system launcher + valid user override (same filename -> NOT a duplicate!).
        write(sysDir.filePath("artcraft-launcher.desktop"),
              "[Desktop Entry]\nType=Application\nName=ArtCraft Launcher\nExec=/bin/sh\nStartupWMClass=ai.storyteller.artcraft-launcher\nCategories=Graphics;\n");
        write(userDir.filePath("artcraft-launcher.desktop"),
              "[Desktop Entry]\nType=Application\nName=ArtCraft Launcher\nExec=/bin/sh\nStartupWMClass=ai.storyteller.artcraft-launcher\nCategories=Utility;\n");

        // Two broken legacy entries + one valid duplicate with a different filename.
        write(userDir.filePath("ai.storyteller.artcraft-launcher.desktop"),
              "[Desktop Entry]\nType=Application\nName=ArtCraft Launcher\nExec=\"/nonexistent/artcraft-0.20.5.AppImage\"\nStartupWMClass=ai.storyteller.artcraft-launcher\nCategories=Utility;\n");
        write(userDir.filePath("parcel-artcraft-launcher-bin.desktop"),
              "[Desktop Entry]\nType=Application\nName=artcraft-launcher-bin\nExec=artcraft-launcher-bin-does-not-exist %U\nCategories=Utility;\n");
        write(userDir.filePath("parcel-artcraft-launcher.desktop"),
              "[Desktop Entry]\nType=Application\nName=ArtCraft Launcher\nExec=/bin/sh\nStartupWMClass=ai.storyteller.artcraft-launcher\nCategories=Utility;\n");

        const auto found = MenuManager::scanDuplicateAndBrokenEntries(userDir.path(), {sysDir.path()});
        QCOMPARE(found.size(), 3);
        QStringList flaggedNames;
        for (const auto &e : found)
            flaggedNames.append(e.fileName);
        QVERIFY(flaggedNames.contains("ai.storyteller.artcraft-launcher.desktop"));
        QVERIFY(flaggedNames.contains("parcel-artcraft-launcher-bin.desktop"));
        QVERIFY(flaggedNames.contains("parcel-artcraft-launcher.desktop"));
        QVERIFY(!flaggedNames.contains("artcraft-launcher.desktop"));

        // ensureMenuEntry must automatically deduplicate extra user entries while keeping the canonical one.
        const auto res = MenuManager::ensureMenuEntry(
            "ArtCraft Launcher", "artcraft-launcher", "Utility", "appimage", "artcraft-launcher",
            "Craft launcher", "/bin/sh", "artcraft-launcher",
            userDir.filePath("artcraft-launcher.desktop"), userDir.path(), false);
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.removedDuplicates.size(), 3);
        QVERIFY(QFileInfo::exists(userDir.filePath("artcraft-launcher.desktop")));
        QVERIFY(!QFileInfo::exists(userDir.filePath("ai.storyteller.artcraft-launcher.desktop")));
        QVERIFY(!QFileInfo::exists(userDir.filePath("parcel-artcraft-launcher-bin.desktop")));
        QVERIFY(!QFileInfo::exists(userDir.filePath("parcel-artcraft-launcher.desktop")));
        QCOMPARE(MenuManager::scanDuplicateAndBrokenEntries(userDir.path(), {sysDir.path()}).size(), 0);
    }

    void elfDepsChecksumAndLint() {
        // 1. ELF dependency detection on a real Fedora binary + RPM spec Requires injection.
        if (!QStandardPaths::findExecutable("readelf").isEmpty() && QFileInfo::exists("/usr/bin/true")) {
            QTemporaryDir elfDir;
            QVERIFY(QFile::copy("/usr/bin/true", elfDir.filePath("true")));
            const auto rep = PackageInspector::detectElfDependencies(elfDir.path());
            QVERIFY(rep.scanned);
            QCOMPARE(rep.elfFileCount, 1);
            QVERIFY(rep.rpmDepends.contains("glibc"));

            const QString rawSpec = "Name: demo\nVersion: 1.0\nLicense: MIT\n%description\nDemo\n";
            const QString withDeps = PackageInspector::injectRequiresIntoRpmSpec(rawSpec, rep.rpmDepends);
            QVERIFY(withDeps.contains("Requires:       glibc"));
        }

        // 2. SHA-256 verification (neutral -> verified -> mismatch).
        QTemporaryDir csDir;
        const QString pkgFile = csDir.filePath("sample-1.0.0.AppImage");
        write(pkgFile, "hello-parcel-checksum-test");
        const auto noSibling = PackageInspector::verifyFileSha256(pkgFile);
        QVERIFY(noSibling.ok);
        QVERIFY(!noSibling.verified);
        QVERIFY(!noSibling.mismatch);
        QCOMPARE(noSibling.actualSha256.size(), 64);

        write(csDir.filePath("SHA256SUMS"), (noSibling.actualSha256 + "  sample-1.0.0.AppImage\n").toUtf8());
        const auto verified = PackageInspector::verifyFileSha256(pkgFile);
        QVERIFY(verified.ok);
        QVERIFY(verified.verified);
        QVERIFY(!verified.mismatch);
        QCOMPARE(verified.checksumSource, QString("SHA256SUMS"));

        write(csDir.filePath("sample-1.0.0.AppImage.sha256"),
              "0000000000000000000000000000000000000000000000000000000000000000  sample-1.0.0.AppImage\n");
        const auto mismatch = PackageInspector::verifyFileSha256(pkgFile);
        QVERIFY(!mismatch.ok);
        QVERIFY(!mismatch.verified);
        QVERIFY(mismatch.mismatch);

        // 3. Built-in Fedora RPM .spec linter.
        QTemporaryDir lintDir;
        const QString badSpec = lintDir.filePath("bad.spec");
        write(badSpec, "Name: bad\nExec=\"/opt/bad/app\" %%U\n");
        const auto badLint = PackageInspector::lintRpmPackage(badSpec);
        QVERIFY(!badLint.ok);
        QVERIFY(!badLint.errors.isEmpty());
    }

    void fedoraDnfCoprHistoryVersionlockAndFwupdParsers() {
        // 1. dnf5 repoquery TSV parser
        const QString rqOut =
            "ripgrep\t14.1.1-2.fc45\tx86_64\tfedora\tLine oriented search tool\thttps://github.com/BurntSushi/ripgrep\n"
            "vlc\t3.0.21-3.fc45\tx86_64\trpmfusion-free\tCross-platform media player\thttps://www.videolan.org\n";
        const auto rq = Parsers::parseDnfRepoquery(rqOut);
        QCOMPARE(rq.size(), 2);
        QCOMPARE(rq[0].id, QString("repo:ripgrep"));
        QCOMPARE(rq[0].version, QString("14.1.1-2.fc45"));
        QCOMPARE(rq[0].repository, QString("fedora"));
        QCOMPARE(rq[0].url, QString("https://github.com/BurntSushi/ripgrep"));
        QCOMPARE(rq[1].repository, QString("rpmfusion-free"));

        // 2. Fedora COPR API v3 search JSON parser
        const QByteArray coprJson =
            R"({"items":[{"full_name":"atim/starship","name":"starship","ownername":"atim","description":"Cross-shell prompt","homepage":"https://starship.rs"}]})";
        QString err;
        const auto copr = Parsers::parseCoprSearchJson(coprJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(copr.size(), 1);
        QCOMPARE(copr[0].source, QString("copr"));
        QCOMPARE(copr[0].id, QString("copr:atim/starship"));
        QCOMPARE(copr[0].repository, QString("copr:atim/starship"));

        // 3. rpm -qa TSV parser
        const auto rpms = Parsers::parseRpmInstalled("ripgrep\t14.1.0-1.fc45\nfirefox\t134.0-1.fc45\n");
        QCOMPARE(rpms.value("ripgrep"), QString("14.1.0-1.fc45"));
        QCOMPARE(rpms.value("firefox"), QString("134.0-1.fc45"));

        // 4. dnf check-upgrade parser
        const auto upds = Parsers::parseDnfCheckUpgrade(
            "ripgrep.x86_64    14.1.1-2.fc45    updates\n"
            "firefox.x86_64    135.0-1.fc45     updates\n");
        QCOMPARE(upds.value("ripgrep"), QString("14.1.1-2.fc45"));
        QCOMPARE(upds.value("firefox"), QString("135.0-1.fc45"));

        // 5. dnf repolist --all parser
        const auto repos = Parsers::parseDnfRepolist(
            "repo id                                   repo name                                      status\n"
            "fedora                                    Fedora 45 - x86_64                             enabled\n"
            "rpmfusion-free                            RPM Fusion for Fedora 45 - Free                enabled\n"
            "copr:copr.fedorainfracloud.org:atim:starship Copr repo for starship                      disabled\n");
        QCOMPARE(repos.size(), 3);
        QCOMPARE(repos[0].id, QString("fedora"));
        QCOMPARE(repos[0].enabled, true);
        QCOMPARE(repos[1].isRpmFusion, true);
        QCOMPARE(repos[2].isCopr, true);
        QCOMPARE(repos[2].enabled, false);

        // 6. dnf history list parser
        const auto hist = Parsers::parseDnfHistoryList(
            "ID Command line                         Date and time       Action(s) Altered\n"
            "12 dnf5 install -y ripgrep              2026-12-11 10:15:00 Install         1\n"
            "11 dnf5 upgrade -y                      2026-12-10 08:00:00 Upgrade         4\n");
        QCOMPARE(hist.size(), 2);
        QCOMPARE(hist[0].id, 12);
        QVERIFY(hist[0].commandLine.contains("ripgrep"));
        QCOMPARE(hist[0].alteredCount, 1);

        // 7. dnf versionlock list parser
        const auto locks = Parsers::parseVersionlockList(
            "# Added locks on 2026-12-11\n"
            "Package name: firefox\n"
            "evr = 134.0-1.fc45\n"
            "0:ripgrep-14.1.0-1.fc45.*\n");
        QVERIFY(locks.contains("firefox"));
        QVERIFY(locks.contains("ripgrep"));

        // 8. downgrade candidate parser
        const auto cands = Parsers::parseDowngradeCandidates(
            "firefox\t134.0-1.fc45\tx86_64\tfedora\tfirefox-134.0-1.fc45.x86_64\n"
            "firefox\t133.0-1.fc45\tx86_64\tfedora\tfirefox-133.0-1.fc45.x86_64\n"
            "firefox\t135.0-1.fc45\tx86_64\tupdates\tfirefox-135.0-1.fc45.x86_64\n",
            "134.0-1.fc45");
        QCOMPARE(cands.size(), 1);
        QCOMPARE(cands[0].version, QString("133.0-1.fc45"));

        // 9. fwupdmgr JSON parser
        const QByteArray fwJson =
            R"({"Devices":[{"DeviceId":"dev123","Name":"System Firmware","Vendor":"Lenovo","Version":"1.10","Plugin":"uefi_capsule","Flags":["updatable"],"Releases":[{"Version":"1.12","Description":"Security fix"}]}]})";
        const auto devs = Parsers::parseFwupdDevicesJson(fwJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(devs.size(), 1);
        QCOMPARE(devs[0].name, QString("System Firmware"));
        QCOMPARE(devs[0].currentVersion, QString("1.10"));
        QCOMPARE(devs[0].latestVersion, QString("1.12"));
        QCOMPARE(devs[0].updateAvailable, true);
    }

    void fedoraRpmSpecGenerationAndLinting() {
        const QString aiSpec = PackageInspector::generateRpmSpecFromAppImage(
            "Notes-1.5.0-x86_64.AppImage", "notes", "Notes", "1.5.0",
            "Markdown notes", "https://example.org/notes", "Office");
        QVERIFY(aiSpec.contains("Name:           notes"));
        QVERIFY(aiSpec.contains("Version:        1.5.0"));
        QVERIFY(aiSpec.contains("--appimage-extract"));
        QVERIFY(aiSpec.contains("Categories=Office;"));

        const QString withReqs = PackageInspector::injectRequiresIntoRpmSpec(aiSpec, {"glibc", "gtk3"});
        QVERIFY(withReqs.contains("Requires:       glibc"));
        QVERIFY(withReqs.contains("Requires:       gtk3"));

        QTemporaryDir td;
        const QString goodSpec = td.filePath("notes.spec");
        write(goodSpec, withReqs.toUtf8());
        const auto goodLint = PackageInspector::lintRpmPackage(goodSpec);
        QVERIFY2(goodLint.ok, qPrintable(goodLint.errors.join("; ")));

        const QString badSpec = td.filePath("bad.spec");
        write(badSpec, "Name: bad\nExec=\"/opt/bad/app\" %%U\n");
        const auto badLint = PackageInspector::lintRpmPackage(badSpec);
        QVERIFY(!badLint.ok);
        QVERIFY(!badLint.errors.isEmpty());
    }

    void fedoraConfigDiffsScanner() {
        QTemporaryDir etcDir;
        QVERIFY(QDir().mkpath(etcDir.path() + "/dnf"));
        write(etcDir.path() + "/dnf/dnf.conf", "[main]\nmax_parallel_downloads=10\n");
        write(etcDir.path() + "/dnf/dnf.conf.rpmnew", "[main]\nmax_parallel_downloads=3\n");
        write(etcDir.path() + "/hosts", "127.0.0.1 localhost\n");
        write(etcDir.path() + "/hosts.rpmsave", "127.0.0.1 localhost old\n");

        const auto diffs = FedoraTools::scanRpmConfigDiffs(etcDir.path(), 20);
        QCOMPARE(diffs.size(), 2);
        QStringList kinds;
        for (const auto &d : diffs) {
            kinds.append(d.kind);
            QVERIFY(!d.diffText.isEmpty());
        }
        QVERIFY(kinds.contains("rpmnew"));
        QVERIFY(kinds.contains("rpmsave"));
    }

    void themePresetsAndRadiusPersistence() {
        QTemporaryDir cfgDir;
        const QByteArray oldCfg = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", cfgDir.path().toUtf8());
        const auto restoreCfg = qScopeGuard([&]() { qputenv("XDG_CONFIG_HOME", oldCfg); });

        {
            Theme t;
            t.setPreset("fluent-light");
            QCOMPARE(t.preset(), QString("fluent-light"));
            QCOMPARE(t.isDark(), false);
            QCOMPARE(t.accent(), QString("#0067c0"));
            QVERIFY(QColor(t.bg()).lightness() > 200);
            QVERIFY(QColor(t.surface()).lightness() > 200);
            QVERIFY(QColor(t.card()).lightness() > 200);
            QVERIFY(QColor(t.inputBg()).lightness() > 200);
            QVERIFY(QColor(t.text()).lightness() < 60);
            QVERIFY(QColor(t.dangerBg()).lightness() > 200);
            QVERIFY(QColor(t.successBg()).lightness() > 200);

            t.setPreset("dracula");
            QCOMPARE(t.isDark(), true);
            QCOMPARE(t.accent(), QString("#bd93f9"));
            QVERIFY(QColor(t.bg()).lightness() < 60);
            QVERIFY(QColor(t.surface()).lightness() < 60);
            QVERIFY(QColor(t.card()).lightness() < 60);
            QVERIFY(QColor(t.inputBg()).lightness() < 60);
            QVERIFY(QColor(t.text()).lightness() > 180);

            // Light / dark switch toggles to fluent-light and restores previous dark preset
            t.toggleDarkMode();
            QCOMPARE(t.isDark(), false);
            QCOMPARE(t.preset(), QString("fluent-light"));

            t.toggleDarkMode();
            QCOMPARE(t.isDark(), true);
            QCOMPARE(t.preset(), QString("dracula"));

            t.setRadius(12);
            QCOMPARE(t.radius(), 12);
        }

        // Reload persisted theme config from XDG_CONFIG_HOME/parcel/theme.json
        Theme reloaded;
        QCOMPARE(reloaded.preset(), QString("dracula"));
        QCOMPARE(reloaded.radius(), 12);

        // Persisted light mode survives reload and remembers last dark preset
        reloaded.setDarkMode(false);
        QCOMPARE(reloaded.isDark(), false);
        QCOMPARE(reloaded.preset(), QString("fluent-light"));

        Theme reloadedLight;
        QCOMPARE(reloadedLight.isDark(), false);
        QCOMPARE(reloadedLight.preset(), QString("fluent-light"));
        reloadedLight.toggleDarkMode();
        QCOMPARE(reloadedLight.isDark(), true);
        QCOMPARE(reloadedLight.preset(), QString("dracula"));
    }

    void menuManagerLaunchOptionsRoundTrip() {
        QTemporaryDir dfDir;
        const QString dfPath = dfDir.filePath("demo.desktop");
        write(dfPath, "[Desktop Entry]\nType=Application\nName=Demo\nExec=\"/opt/demo/app\" %U\nCategories=Utility;\n");

        const auto res = MenuManager::setLaunchOptions(
            dfPath, "QT_SCALE_FACTOR=1.25 MESA_VK_DEVICE_SELECT=1", "--disable-gpu",
            dfDir.path(), false);
        QVERIFY2(res.ok, qPrintable(res.error));
        const auto parsed = MenuManager::parseDesktopFile(dfPath);
        QVERIFY(parsed.value("Exec").startsWith("env QT_SCALE_FACTOR=1.25 MESA_VK_DEVICE_SELECT=1 "));
        QVERIFY(parsed.value("Exec").contains("--disable-gpu"));
        QVERIFY(parsed.value("Exec").endsWith("%U"));

        // Clearing options restores clean base Exec
        const auto cleared = MenuManager::setLaunchOptions(dfPath, "", "", dfDir.path(), false);
        QVERIFY2(cleared.ok, qPrintable(cleared.error));
        QCOMPARE(MenuManager::parseDesktopFile(dfPath).value("Exec"), QString("\"/opt/demo/app\" %U"));
    }

    void selectiveBatchUpdatesAndExplicitFilter() {
        QTemporaryDir dataDir;
        Manifest m(dataDir.path());

        ParcelApp a1;
        a1.id = "repo:ripgrep";
        a1.name = "ripgrep";
        a1.source = "repo";
        a1.installedVersion = "14.1.0-1.fc45";
        a1.latestVersion = "14.1.1-2.fc45";
        a1.updateAvailable = true;
        a1.selectedForUpdate = true;
        a1.explicitInstall = true;

        ParcelApp a2;
        a2.id = "repo:helper-dep";
        a2.name = "helper-dep";
        a2.source = "repo";
        a2.installedVersion = "1.0-1.fc45";
        a2.latestVersion = "1.1-1.fc45";
        a2.updateAvailable = true;
        a2.selectedForUpdate = true;
        a2.explicitInstall = false;

        m.upsert(a1);
        m.upsert(a2);
        QVERIFY(m.save());

        Backend backend(dataDir.path(), false);
        QCOMPARE(backend.installedCount(), 2);
        QCOMPARE(backend.selectedUpdateCount(), 2);

        backend.toggleAppUpdateSelected("repo:helper-dep", false);
        QCOMPARE(backend.selectedUpdateCount(), 1);

        backend.selectAllUpdates(false);
        QCOMPARE(backend.selectedUpdateCount(), 0);

        backend.selectAllUpdates(true);
        QCOMPARE(backend.selectedUpdateCount(), 2);

        backend.setExplicitOnlyFilter(true);
        QCOMPARE(backend.installedApps().size(), 1);
        QCOMPARE(backend.installedApps().first().toMap().value("id").toString(), QString("repo:ripgrep"));
    }

    void developerModeDefaultsOffPersistsAndCoprCredentialsRoundTrip() {
        QTemporaryDir dataDir;
        QTemporaryDir homeDir;

        // 1. Developer Mode defaults to OFF and remembers user toggle across restarts.
        {
            Backend b(dataDir.path(), false);
            QCOMPARE(b.developerMode(), false);
            b.setDeveloperMode(true);
            QCOMPARE(b.developerMode(), true);
        }
        {
            Backend reloaded(dataDir.path(), false);
            QCOMPARE(reloaded.developerMode(), true);
            reloaded.setDeveloperMode(false);
            QCOMPARE(reloaded.developerMode(), false);
        }
        {
            Backend reloadedOff(dataDir.path(), false);
            QCOMPARE(reloadedOff.developerMode(), false);
        }

        // 2. Parse pasted ~/.config/copr block from copr.fedorainfracloud.org/api/
        const QString iniBlock =
            "[copr-cli]\n"
            "login = abc123login\n"
            "username = fedoradev\n"
            "token = secret-token-xyz\n"
            "copr_url = https://copr.fedorainfracloud.org/\n";
        const CoprProfile parsed = CoprPublisher::parseCoprConfigText(iniBlock);
        QVERIFY(parsed.hasCredentials());
        QCOMPARE(parsed.username, QString("fedoradev"));
        QCOMPARE(parsed.login, QString("abc123login"));
        QCOMPARE(parsed.token, QString("secret-token-xyz"));
        QCOMPARE(parsed.normalizedCoprUrl(), QString("https://copr.fedorainfracloud.org"));
        QCOMPARE(CoprPublisher::basicAuthHeader(parsed),
                 QByteArray("Basic ") + QByteArray("abc123login:secret-token-xyz").toBase64());

        // 3. Save credentials -> writes mode 0600 ~/.config/copr + copr_profile.json + auto-loads on fresh dir
        CoprProfile toSave = parsed;
        toSave.defaultProject = "my-fedora-apps";
        toSave.chroots = {"fedora-45-x86_64", "fedora-rawhide-x86_64"};
        toSave.maintainerName = "Fedora Dev";
        toSave.maintainerEmail = "dev@example.org";
        QString err;
        QVERIFY2(CoprPublisher::saveProfile(dataDir.path(), toSave, &err, homeDir.path()), qPrintable(err));

        const QString coprIniPath = CoprPublisher::defaultCoprConfigPath(homeDir.path());
        QVERIFY(QFileInfo::exists(coprIniPath));
        const auto iniPerms = QFile::permissions(coprIniPath);
        QVERIFY(iniPerms.testFlag(QFile::ReadOwner));
        QVERIFY(iniPerms.testFlag(QFile::WriteOwner));
        QVERIFY(!iniPerms.testFlag(QFile::ReadOther));

        // Fresh Parcel dataDir auto-detects existing ~/.config/copr!
        QTemporaryDir freshDataDir;
        const CoprProfile autoDetected = CoprPublisher::loadProfile(freshDataDir.path(), homeDir.path());
        QVERIFY(autoDetected.hasCredentials());
        QCOMPARE(autoDetected.username, QString("fedoradev"));
        QCOMPARE(autoDetected.token, QString("secret-token-xyz"));

        // 4. Portable export & import round-trip
        QTemporaryDir transferDir;
        const QString backupFile = transferDir.filePath("copr-backup.json");
        QVERIFY2(CoprPublisher::exportCredentialsBundle(toSave, backupFile, &err), qPrintable(err));
        QVERIFY(!QFile::permissions(backupFile).testFlag(QFile::ReadOther));

        QTemporaryDir home2;
        QTemporaryDir data2;
        const auto imported = CoprPublisher::importCredentialsBundle(backupFile, data2.path(), home2.path());
        QVERIFY2(imported.ok, qPrintable(imported.error));
        QCOMPARE(imported.profile.username, QString("fedoradev"));
        QCOMPARE(imported.profile.defaultProject, QString("my-fedora-apps"));
        QCOMPARE(imported.profile.chroots, QStringList({"fedora-45-x86_64", "fedora-rawhide-x86_64"}));
        QVERIFY(QFileInfo::exists(CoprPublisher::defaultCoprConfigPath(home2.path())));
    }

    void flatpakBundleInspectionLocalExtractAndRpmConversion() {
        // 1. Filename classification, local parsing, and arch validation
        QCOMPARE(Parsers::classifyFilename("org.example.SuperApp-2.4.1.flatpak"), QString("flatpakbundle"));
        QVERIFY(Parsers::isLinuxAssetName("org.example.SuperApp-2.4.1-x86_64.flatpak", "x86_64"));
        QVERIFY(!Parsers::isLinuxAssetName("org.example.SuperApp-2.4.1-aarch64.flatpak", "x86_64"));

        const auto parsed = Parsers::parseLocalPackageFile("/tmp/org.example.SuperApp-2.4.1.flatpak");
        QVERIFY(parsed.valid);
        QCOMPARE(parsed.kind, QString("flatpakbundle"));
        QCOMPARE(parsed.name, QString("org.example.SuperApp"));
        QCOMPARE(parsed.version, QString("2.4.1"));
        QCOMPARE(parsed.id, QString("flatpak:org.example.SuperApp"));

        // 2. .flatpakref inspection
        QTemporaryDir refTmp;
        const QString refPath = refTmp.filePath("org.gimp.GIMP.flatpakref");
        write(refPath,
              "[Flatpak Ref]\n"
              "Title=GIMP\n"
              "Name=org.gimp.GIMP\n"
              "Branch=stable\n"
              "Url=https://dl.flathub.org/repo/\n"
              "RuntimeRepo=https://dl.flathub.org/repo/flathub.flatpakrepo\n"
              "Comment=GNU Image Manipulation Program\n"
              "Homepage=https://www.gimp.org\n");
        const auto refMeta = PackageInspector::inspectFlatpakRef(refPath);
        QVERIFY2(refMeta.valid, qPrintable(refMeta.error));
        QVERIFY(refMeta.isRef);
        QCOMPARE(refMeta.appId, QString("org.gimp.GIMP"));
        QCOMPARE(refMeta.appName, QString("GIMP"));
        QCOMPARE(refMeta.slug, QString("gimp"));
        QCOMPARE(refMeta.branch, QString("stable"));
        QCOMPARE(refMeta.homepage, QString("https://www.gimp.org"));

        // 3. Real .flatpak bundle creation, inspection, local extraction, Backend discovery, and RPM build
        const QString flatpakBin = QStandardPaths::findExecutable("flatpak");
        if (flatpakBin.isEmpty())
            return;

        QTemporaryDir work;
        const QString bdir = work.filePath("build");
        const QString rdir = work.filePath("repo");
        const QString dlDir = work.filePath("downloads");
        QVERIFY(QDir().mkpath(bdir + "/files/bin"));
        QVERIFY(QDir().mkpath(bdir + "/files/share/applications"));
        QVERIFY(QDir().mkpath(bdir + "/files/share/icons/hicolor/scalable/apps"));
        QVERIFY(QDir().mkpath(dlDir));

        write(bdir + "/metadata",
              "[Application]\n"
              "name=org.example.SuperApp\n"
              "runtime=org.freedesktop.Platform/x86_64/24.08\n"
              "command=super-app\n");
        const QString binPath = bdir + "/files/bin/super-app";
        write(binPath, "#!/bin/sh\necho \"hello-from-superapp\"\n");
        QFile::setPermissions(binPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                           QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
        write(bdir + "/files/share/applications/org.example.SuperApp.desktop",
              "[Desktop Entry]\n"
              "Name=Super App\n"
              "Comment=Awesome Flatpak utility\n"
              "Exec=super-app %U\n"
              "Icon=org.example.SuperApp\n"
              "Type=Application\n"
              "Categories=Utility;\n");
        write(bdir + "/files/share/icons/hicolor/scalable/apps/org.example.SuperApp.svg",
              "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\"></svg>\n");

        auto runOk = [&](const QString &prog, const QStringList &args) {
            QProcess p;
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(prog, args);
            const bool fin = p.waitForFinished(30000);
            if (!fin || p.exitCode() != 0)
                qWarning("Command failed (%s %s): %s", qPrintable(prog), qPrintable(args.join(' ')),
                         p.readAllStandardOutput().constData());
            return fin && p.exitCode() == 0;
        };

        QVERIFY(runOk(flatpakBin, {"build-finish", bdir}));
        QVERIFY(runOk(flatpakBin, {"build-export", rdir, bdir}));
        const QString bundlePath = dlDir + "/org.example.SuperApp-2.4.1.flatpak";
        QVERIFY(runOk(flatpakBin, {"build-bundle", "--runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo",
                                   rdir, bundlePath, "org.example.SuperApp"}));

        // 3a. Pure C++ header inspection
        const auto meta = PackageInspector::inspectFlatpakBundle(bundlePath);
        QVERIFY2(meta.valid, qPrintable(meta.error));
        QVERIFY(!meta.isRef);
        QCOMPARE(meta.appId, QString("org.example.SuperApp"));
        QCOMPARE(meta.slug, QString("superapp"));
        QCOMPARE(meta.version, QString("2.4.1"));
        QCOMPARE(meta.command, QString("super-app"));
        QCOMPARE(meta.runtime, QString("org.freedesktop.Platform/x86_64/24.08"));
        QCOMPARE(meta.runtimeRepo, QString("https://dl.flathub.org/repo/flathub.flatpakrepo"));

        // 3b. Local extraction to ~/.local/opt/<slug> + runnable wrapper + icon + desktop + clean uninstall
        QTemporaryDir fakeHome;
        const auto localOut = PackageInspector::installFlatpakLocal(
            bundlePath, meta, true, QStringLiteral("Utility"), {}, fakeHome.path());
        QVERIFY2(localOut.ok, qPrintable(localOut.error));
        QVERIFY(QFileInfo::exists(localOut.installPath + "/bin/super-app"));
        QVERIFY(QFileInfo::exists(localOut.symlinkPath));
        QVERIFY(QFileInfo::exists(localOut.desktopPath));
        QVERIFY(QFileInfo::exists(fakeHome.path() + "/.local/share/icons/hicolor/scalable/apps/org.example.SuperApp.svg"));

        QProcess runProc;
        runProc.start(localOut.symlinkPath, {});
        QVERIFY(runProc.waitForFinished(5000));
        QCOMPARE(runProc.exitCode(), 0);
        QCOMPARE(QString::fromUtf8(runProc.readAllStandardOutput()).trimmed(), QString("hello-from-superapp"));

        // Cleanup via uninstallLocalOptDir removes ~/.local/opt, CLI symlink, and user icon
        const QStringList extraDfs = PackageInspector::uninstallLocalOptDir(meta.slug, localOut.installPath, fakeHome.path());
        QVERIFY(extraDfs.contains("org.example.SuperApp.desktop"));
        QVERIFY(!QDir(localOut.installPath).exists());
        QVERIFY(!QFileInfo::exists(localOut.symlinkPath));
        QVERIFY(!QFileInfo::exists(fakeHome.path() + "/.local/share/icons/hicolor/scalable/apps/org.example.SuperApp.svg"));

        // 3c. Backend Downloads discovery, local inspection, and RPM .spec preview
        QTemporaryDir dataDir;
        Backend backend(dataDir.path(), false, nullptr, dlDir);
        QCOMPARE(backend.downloadsCount(), 1);
        const QVariantMap dlItem = backend.downloadPackages().first().toMap();
        QCOMPARE(dlItem.value("kind").toString(), QString("flatpakbundle"));
        QCOMPARE(dlItem.value("installable").toBool(), true);

        backend.inspectLocalPackage(bundlePath);
        QCOMPARE(backend.inspectedLocalInfo().value("valid").toBool(), true);
        QCOMPARE(backend.inspectedLocalInfo().value("appId").toString(), QString("org.example.SuperApp"));

        const QString spec = backend.previewSpecForItem(dlItem, QStringLiteral("flatpak_pkg"), QStringLiteral("Utility"));
        QVERIFY(spec.contains("Name:           superapp"));
        QVERIFY(spec.contains("Version:        2.4.1"));
        QVERIFY(spec.contains("BuildRequires:  flatpak"));
        QVERIFY(spec.contains("FLATPAK_USER_DIR="));

        // 3d. Lint spec and build actual native Fedora RPM when rpmbuild is available
        const QString rpmbuild = QStandardPaths::findExecutable("rpmbuild");
        if (!rpmbuild.isEmpty()) {
            const QString topDir = work.filePath("rpmbuild");
            for (const QString &sub : {QStringLiteral("BUILD"), QStringLiteral("BUILDROOT"),
                                       QStringLiteral("RPMS"), QStringLiteral("SOURCES"), QStringLiteral("SPECS")}) {
                QVERIFY(QDir().mkpath(topDir + "/" + sub));
            }
            QVERIFY(QFile::copy(bundlePath, topDir + "/SOURCES/" + QFileInfo(bundlePath).fileName()));
            const QString specFile = topDir + "/SPECS/superapp.spec";
            write(specFile, spec.toUtf8());

            const auto lint = PackageInspector::lintRpmPackage(specFile);
            QVERIFY2(lint.ok, qPrintable(lint.errors.join("; ")));

            QVERIFY(runOk(rpmbuild, {"-bb", "--define", "_topdir " + topDir, specFile}));
            QString builtRpm;
            QDirIterator it(topDir + "/RPMS", {"*.rpm"}, QDir::Files, QDirIterator::Subdirectories);
            if (it.hasNext())
                builtRpm = it.next();
            QVERIFY(!builtRpm.isEmpty());

            QProcess qpl;
            qpl.start("rpm", {"-qpl", builtRpm});
            QVERIFY(qpl.waitForFinished(5000));
            const QString files = QString::fromUtf8(qpl.readAllStandardOutput());
            QVERIFY(files.contains("/opt/superapp/bin/super-app"));
            QVERIFY(files.contains("/usr/bin/superapp"));
            QVERIFY(files.contains("/usr/share/applications/org.example.SuperApp.desktop"));
            QVERIFY(files.contains("/usr/share/icons/hicolor/scalable/apps/org.example.SuperApp.svg"));

            // 3e. End-to-end Backend conversion saves the completed .rpm into Downloads!
            const QString fakeBin = work.filePath("fakebin");
            QVERIFY(QDir().mkpath(fakeBin));
            const QString sudoLog = work.filePath("sudo-args.txt");
            const QString fakeSudo = fakeBin + "/sudo";
            write(fakeSudo,
                  "#!/bin/sh\n"
                  "if [ \"$1\" = \"-n\" ] && [ \"$2\" = \"true\" ]; then exit 0; fi\n"
                  "printf '%s\\n' \"$@\" > \"" + sudoLog.toUtf8() + "\"\n"
                  "exit 0\n");
            QFile::setPermissions(fakeSudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                                QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);

            const QByteArray oldPath = qgetenv("PATH");
            qputenv("PATH", fakeBin.toUtf8() + ":" + oldPath);
            const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

            QSignalSpy opDone(&backend, &Backend::operationFinished);
            backend.installAppWithOptions(dlItem, QStringLiteral("flatpak_pkg"), true, QStringLiteral("Utility"));
            QTRY_COMPARE_WITH_TIMEOUT(opDone.count(), 1, 30000);

            const QFileInfoList savedRpms = QDir(dlDir).entryInfoList({"superapp-2.4.1-*.rpm"}, QDir::Files);
            QCOMPARE(savedRpms.size(), 1);
            QVERIFY(savedRpms.first().size() > 0);
            QVERIFY(backend.activityLog().contains("Saved converted RPM to Downloads:"));

            QFile slf(sudoLog);
            QVERIFY(slf.open(QIODevice::ReadOnly));
            const QString capturedSudo = QString::fromUtf8(slf.readAll());
            QVERIFY(capturedSudo.contains(savedRpms.first().absoluteFilePath()));
        }
    }

    void discoverRelevanceCategoriesAndWebsiteDeepScan() {
        // 1. Relevance filtering drops noisy Flathub fuzzy hits, tutorial blogs, -devel RPMs, and companion helper repos
        SearchResult unrelatedFlatpak;
        unrelatedFlatpak.source = "flatpak";
        unrelatedFlatpak.kind = "flatpak";
        unrelatedFlatpak.name = "dev.geopjr.Calligraphy";
        unrelatedFlatpak.displayName = "Calligraphy";
        unrelatedFlatpak.packageId = "dev.geopjr.Calligraphy";
        unrelatedFlatpak.description = "Turn your text into ASCII banners";
        QVERIFY(!Parsers::isSearchResultRelevant(unrelatedFlatpak, "artcraft"));

        SearchResult realFlatpak;
        realFlatpak.source = "flatpak";
        realFlatpak.kind = "flatpak";
        realFlatpak.name = "md.obsidian.Obsidian";
        realFlatpak.displayName = "Obsidian";
        realFlatpak.packageId = "md.obsidian.Obsidian";
        realFlatpak.description = "Markdown knowledge base";
        QVERIFY(Parsers::isSearchResultRelevant(realFlatpak, "obsidian"));

        SearchResult tutorialBlog;
        tutorialBlog.source = "web";
        tutorialBlog.kind = "webpage";
        tutorialBlog.displayName = "How to Extract tar.gz Files in Linux";
        tutorialBlog.url = "https://linuxize.com/post/how-to-extract-tar-gz/";
        tutorialBlog.description = "Learn how to extract artcraft tar.gz";
        QVERIFY(!Parsers::isSearchResultRelevant(tutorialBlog, "artcraft"));

        SearchResult clickbaitSite;
        clickbaitSite.source = "web";
        clickbaitSite.kind = "webpage";
        clickbaitSite.displayName = "ArtCraft Launcher [OFFICIAL 2026]";
        clickbaitSite.url = "https://artcraftlauncher.com/";
        QVERIFY(!Parsers::isSearchResultRelevant(clickbaitSite, "artcraft"));

        SearchResult officialSite;
        officialSite.source = "web";
        officialSite.kind = "webpage";
        officialSite.displayName = "Linux Package Repositories - Flatpak, RPM";
        officialSite.url = "https://getartcraft.com/linux";
        officialSite.description = "Install ArtCraft on Linux";
        QVERIFY(Parsers::isSearchResultRelevant(officialSite, "artcraft"));

        SearchResult develRpm;
        develRpm.source = "repo";
        develRpm.kind = "repo";
        develRpm.name = "artcraft-devel";
        develRpm.displayName = "artcraft-devel";
        QVERIFY(!Parsers::isSearchResultRelevant(develRpm, "artcraft"));
        QVERIFY(Parsers::isSearchResultRelevant(develRpm, "artcraft devel"));

        SearchResult helperRepo;
        helperRepo.source = "github";
        helperRepo.kind = "appimage";
        helperRepo.name = "artcraft-skills";
        helperRepo.repository = "someone/artcraft-skills";
        QVERIFY(!Parsers::isSearchResultRelevant(helperRepo, "artcraft"));

        // 2. Category classification
        SearchResult directFlatpak;
        directFlatpak.source = "web";
        directFlatpak.kind = "flatpakbundle";
        directFlatpak.assetName = "artcraft-0.41.1-linux-x86_64.flatpak";
        directFlatpak.downloadUrl = "https://github.com/storytold/artcraft/releases/download/v0.41.1/artcraft-0.41.1-linux-x86_64.flatpak";
        Parsers::evaluateAndRankSearchResult(directFlatpak, "artcraft", true, true, true);
        QCOMPARE(directFlatpak.category, QString("flatpak"));
        QCOMPARE(directFlatpak.categoryLabel, QString("Flatpak & Flathub"));

        SearchResult directRpm = directFlatpak;
        directRpm.kind = "rpm";
        directRpm.assetName = "artcraft-0.41.1-linux-x86_64.rpm";
        Parsers::evaluateAndRankSearchResult(directRpm, "artcraft", true, true, true);
        QCOMPARE(directRpm.category, QString("native"));

        SearchResult directAppImg = directFlatpak;
        directAppImg.kind = "appimage";
        directAppImg.assetName = "artcraft-0.41.1-linux-x86_64.AppImage";
        Parsers::evaluateAndRankSearchResult(directAppImg, "artcraft", true, true, true);
        QCOMPARE(directAppImg.category, QString("portable"));

        // 3. Direct URL detection, subpage discovery, and embedded flatpak/flatpakref link extraction
        QCOMPARE(Parsers::parseDirectWebUrl("getartcraft.com"), QString("https://getartcraft.com"));
        QCOMPARE(Parsers::parseDirectWebUrl("https://getartcraft.com/download"), QString("https://getartcraft.com/download"));
        QCOMPARE(Parsers::parseDirectWebUrl("artcraft"), QString());
        QCOMPARE(Parsers::parseDirectWebUrl("storytold/artcraft"), QString());

        const QString landingHtml =
            "<a href=\"/download\">Download</a>"
            "<a href=\"/linux\">Linux Repos</a>"
            "<a href=\"/about\">About</a>"
            "<code>flatpak install --user https://getartcraft.com/apps/pdfcraft/pdfcraft-oci.flatpakref</code>";
        const QStringList subpages = Parsers::extractSubpageDownloadLinks(landingHtml, "https://getartcraft.com/", 3);
        QVERIFY(subpages.contains("https://getartcraft.com/download"));
        QVERIFY(subpages.contains("https://getartcraft.com/linux"));
        QVERIFY(!subpages.contains("https://getartcraft.com/about"));

        const auto embeddedLinks = Parsers::parseWebpageLinuxDownloads(landingHtml, "https://getartcraft.com/linux", "x86_64");
        QCOMPARE(embeddedLinks.size(), 1);
        QCOMPARE(embeddedLinks[0].kind, QString("flatpakref"));
        QCOMPARE(embeddedLinks[0].downloadUrl, QString("https://getartcraft.com/apps/pdfcraft/pdfcraft-oci.flatpakref"));

        // 4. Multi-format GitHub release asset surfacing (1 best asset per format: rpm, flatpakbundle, appimage, deb)
        const QByteArray multiRelJson =
            "{\"tag_name\":\"v0.41.1\","
            "\"html_url\":\"https://github.com/storytold/artcraft/releases/tag/v0.41.1\","
            "\"assets\":["
            "{\"name\":\"artcraft-0.41.1-linux-x86_64.rpm\",\"browser_download_url\":\"https://example.com/a.rpm\",\"size\":50000000},"
            "{\"name\":\"artcraft-0.41.1-linux-x86_64.flatpak\",\"browser_download_url\":\"https://example.com/a.flatpak\",\"size\":60000000},"
            "{\"name\":\"artcraft-0.41.1-linux-x86_64.AppImage\",\"browser_download_url\":\"https://example.com/a.AppImage\",\"size\":55000000},"
            "{\"name\":\"artcraft-0.41.1-linux-x86_64.deb\",\"browser_download_url\":\"https://example.com/a.deb\",\"size\":48000000},"
            "{\"name\":\"artcraft-0.41.1-linux-aarch64.flatpak\",\"browser_download_url\":\"https://example.com/arm.flatpak\",\"size\":60000000}"
            "]}";
        const auto multiAssets = Parsers::parseGithubReleaseAssets(
            multiRelJson, "storytold/artcraft", "artcraft", "Crafting engine", 40000, "x86_64");
        QCOMPARE(multiAssets.size(), 4);
        QStringList kinds;
        for (const auto &a : multiAssets)
            kinds.append(a.kind);
        QVERIFY(kinds.contains("rpm"));
        QVERIFY(kinds.contains("flatpakbundle"));
        QVERIFY(kinds.contains("appimage"));
        QVERIFY(kinds.contains("deb"));
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }
};

QTEST_MAIN(ParcelTests)
#include "parcel_tests.moc"
