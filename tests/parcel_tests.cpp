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
#include "aur_publisher.h"
#include "backend.h"
#include "manifest.h"
#include "menu_manager.h"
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

    void pacmanSearchParser() {
        const QString sample =
            "omarchy/hype 1.2.0-1 [installed]\n"
            "    Markdown presentation tool\n"
            "extra/ripgrep 14.1.1-1 (search) [installed: 14.1.0-1]\n"
            "    A search tool that combines the usability of ag with the raw speed of grep\n";
        const auto results = Parsers::parsePacmanSearch(sample);
        QCOMPARE(results.size(), 2);
        QCOMPARE(results[0].id, QString("repo:hype"));
        QCOMPARE(results[0].repository, QString("omarchy"));
        QCOMPARE(results[0].version, QString("1.2.0-1"));
        QCOMPARE(results[0].installedOnSystem, true);
        QCOMPARE(results[0].description, QString("Markdown presentation tool"));

        QCOMPARE(results[1].name, QString("ripgrep"));
        QCOMPARE(results[1].repository, QString("extra"));
        QCOMPARE(results[1].installedOnSystem, true);
    }

    void aurSearchAndInfoParsers() {
        const QByteArray searchJson =
            "{\"version\":5,\"type\":\"search\",\"resultcount\":2,\"results\":["
            "{\"Name\":\"foo-git\",\"Version\":\"0.1-1\",\"Description\":\"Dev build\",\"NumVotes\":2,\"Popularity\":0.1},"
            "{\"Name\":\"foo-bin\",\"Version\":\"1.5.0-1\",\"Description\":\"Prebuilt foo\",\"NumVotes\":140,\"Popularity\":8.4,\"URL\":\"https://example.org/foo\"}"
            "]}";
        QString err;
        const auto results = Parsers::parseAurSearchJson(searchJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(results.size(), 2);
        QCOMPARE(results[0].name, QString("foo-bin"));
        QCOMPARE(results[0].id, QString("aur:foo-bin"));
        QCOMPARE(results[0].votesOrStars, 140);

        const QByteArray infoJson =
            "{\"version\":5,\"type\":\"multiinfo\",\"results\":[{\"Name\":\"foo-bin\",\"Version\":\"1.6.0-1\"}]}";
        const auto versions = Parsers::parseAurInfoVersions(infoJson, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(versions.value("foo-bin"), QString("1.6.0-1"));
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

    void checkupdatesAndVersionComparison() {
        const auto updates = Parsers::parseCheckupdatesOutput("jq 1.8.1-1 -> 1.8.2-1\nripgrep 14.1.0-1 -> 14.1.1-1\n");
        QCOMPARE(updates.value("jq"), QString("1.8.2-1"));
        QCOMPARE(updates.value("ripgrep"), QString("14.1.1-1"));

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

    void operationProgressParserTracksRepoAndAurStages() {
        auto u = Parsers::parseOperationProgress(":: Retrieving packages...", false, 0.15);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.20);

        u = Parsers::parseOperationProgress("Total (1/2)   12.0 MiB  4.0 MiB/s 00:03 [####] 50%", false, 0.20);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.35 && u.progress < 0.40);

        u = Parsers::parseOperationProgress("(1/2) installing ripgrep", false, 0.80);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.85 && u.progress < 0.90);
        QVERIFY(u.detail.contains("ripgrep"));

        // AUR build progress including ANSI codes and Cargo/Ninja steps
        u = Parsers::parseOperationProgress("\x1b[1;32m==>\x1b[0m Starting build()...", true, 0.46);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.50);

        u = Parsers::parseOperationProgress("   Compiling eframe v0.37.0 (https://example.org/egui.git)", true, 0.50);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.50);
        QCOMPARE(u.detail, QString("Compiling eframe v0.37.0"));

        u = Parsers::parseOperationProgress("[5/10] Building CXX object foo.cpp.o", true, 0.50);
        QVERIFY(u.matched);
        QVERIFY(u.progress > 0.60 && u.progress < 0.65);

        u = Parsers::parseOperationProgress("==> Finished making: demo 1.0-1", true, 0.86);
        QVERIFY(u.matched);
        QCOMPARE(u.progress, 0.90);

        u = Parsers::parseOperationProgress("(1/1) installing demo", true, 0.94);
        QVERIFY(u.matched);
        QVERIFY(u.progress >= 0.96);

        QCOMPARE(Parsers::formatByteSize(512), QString("512 B"));
        QCOMPARE(Parsers::formatByteSize(2048), QString("2 KB"));
        QCOMPARE(Parsers::formatByteSize(5 * 1024 * 1024), QString("5.0 MB"));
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
        write(fakeSudo, "#!/bin/sh\nexit 0\n");
        QVERIFY(QFile::setPermissions(fakeSudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString childPidFile = dir.path() + "/child.pid";
        const QString fakeYay = binDir + "/yay";
        write(fakeYay,
              "#!/bin/sh\n"
              "sleep 30 &\n"
              "echo $! > '" + childPidFile.toUtf8() + "'\n"
              "wait\n");
        QVERIFY(QFile::setPermissions(fakeYay, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", binDir.toUtf8() + ":" + oldPath);
        const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

        Backend backend(dir.path(), false);
        QVariantMap item;
        item.insert("id", "aur:demo");
        item.insert("name", "demo");
        item.insert("displayName", "Demo");
        item.insert("source", "aur");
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

    void aurOptionsBuildFlagsAndPersist() {
        QTemporaryDir dir;
        {
            Backend backend(dir.path(), false);
            QCOMPARE(backend.aurCleanBuild(), false);
            QCOMPARE(backend.aurSkipDiff(), true);
            QCOMPARE(backend.aurSkipEdit(), true);
            QCOMPARE(backend.aurSkipUpgradeMenu(), true);
            QCOMPARE(backend.aurKeepMakeDeps(), true);
            QCOMPARE(backend.plainTextLog(), true);

            const QStringList defaultArgs = backend.buildYayArgs("antigravity", true, true);
            QCOMPARE(defaultArgs, QStringList({
                "--sudoflags", "-A",
                "-S", "--noconfirm", "--needed",
                "--answerclean", "None",
                "--answerdiff", "None",
                "--answeredit", "None",
                "--answerupgrade", "None",
                "--noremovemake",
                "--color", "never",
                "--", "aur/antigravity"
            }));

            backend.setAurCleanBuild(true);
            backend.setAurSkipDiff(false);
            backend.setAurSkipEdit(false);
            backend.setAurSkipUpgradeMenu(false);
            backend.setAurKeepMakeDeps(false);
            backend.setPlainTextLog(false);

            const QStringList customArgs = backend.buildYayArgs("antigravity", false, false);
            QCOMPARE(customArgs, QStringList({
                "-S", "--noconfirm",
                "--answerclean", "All",
                "--removemake",
                "--", "aur/antigravity"
            }));
        }

        // Reload in a fresh Backend instance to confirm settings.json persistence.
        Backend reloaded(dir.path(), false);
        QCOMPARE(reloaded.aurCleanBuild(), true);
        QCOMPARE(reloaded.aurSkipDiff(), false);
        QCOMPARE(reloaded.aurSkipEdit(), false);
        QCOMPARE(reloaded.aurSkipUpgradeMenu(), false);
        QCOMPARE(reloaded.aurKeepMakeDeps(), false);
        QCOMPARE(reloaded.plainTextLog(), false);

        reloaded.resetAurOptions();
        QCOMPARE(reloaded.aurCleanBuild(), false);
        QCOMPARE(reloaded.aurSkipDiff(), true);
        QCOMPARE(reloaded.aurSkipEdit(), true);
        QCOMPARE(reloaded.aurSkipUpgradeMenu(), true);
        QCOMPARE(reloaded.aurKeepMakeDeps(), true);
        QCOMPARE(reloaded.plainTextLog(), true);
    }

    void yayProcessReceivesConfiguredFlagsClosedStdinAndStripsAnsi() {
        QTemporaryDir dir;
        const QString binDir = dir.path() + "/bin";
        QVERIFY(QDir().mkpath(binDir));

        const QString fakeSudo = binDir + "/sudo";
        write(fakeSudo, "#!/bin/sh\nexit 0\n");
        QVERIFY(QFile::setPermissions(fakeSudo, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString fakePacman = binDir + "/pacman";
        write(fakePacman, "#!/bin/sh\necho 'demo 1.0.0-1'\n");
        QVERIFY(QFile::setPermissions(fakePacman, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString argsFile = dir.path() + "/yay_args.txt";
        const QString fakeYay = binDir + "/yay";
        write(fakeYay,
              "#!/bin/sh\n"
              "printf '%s\\n' \"$@\" > '" + argsFile.toUtf8() + "'\n"
              "printf '\\033[1m(1/1) Downloaded PKGBUILD: demo\\033[0m\\n'\n"
              // Reading stdin must return immediately (EOF from /dev/null) rather than hanging.
              "read line || true\n"
              "exit 0\n");
        QVERIFY(QFile::setPermissions(fakeYay, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", binDir.toUtf8() + ":" + oldPath);
        const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

        Backend backend(dir.path(), false);
        QVariantMap item;
        item.insert("id", "aur:demo");
        item.insert("name", "demo");
        item.insert("displayName", "Demo");
        item.insert("source", "aur");
        backend.installApp(item);

        QTRY_VERIFY(!backend.busy());
        QVERIFY2(backend.errorMessage().isEmpty(), qPrintable(backend.errorMessage()));
        QVERIFY(QFile::exists(argsFile));
        QFile f(argsFile);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString recorded = QString::fromUtf8(f.readAll());
        QVERIFY(recorded.contains("--answerclean\nNone\n"));
        QVERIFY(recorded.contains("--answerdiff\nNone\n"));
        QVERIFY(recorded.contains("--answeredit\nNone\n"));
        QVERIFY(recorded.contains("--answerupgrade\nNone\n"));
        QVERIFY(recorded.contains("--noremovemake\n"));
        QVERIFY(recorded.contains("--color\nnever\n"));
        QVERIFY(backend.activityLog().contains("(1/1) Downloaded PKGBUILD: demo"));
        QVERIFY(!backend.activityLog().contains("\x1b["));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":6}");
        QTRY_COMPARE(theme.radius(), 6);
    }

    void themeReadsFullOmarchyPaletteAndShellTokens() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\n"
              "background = \"#eff1f5\"\n"
              "dark_background = \"#e3e4e8\"\n"
              "foreground = \"#4c4f69\"\n"
              "dark_foreground = \"#9ca0b0\"\n"
              "muted = \"#acb0be\"\n"
              "accent = \"#1e66f5\"\n"
              "red = \"#d20f39\"\n"
              "green = \"#40a02b\"\n"
              "yellow = \"#df8e1d\"\n");
        write(dir.path() + "/theme/shell.toml",
              "[font]\n"
              "base-size = 14\n"
              "[controls]\n"
              "normal-fill-alpha = 0.06\n"
              "normal-border-width = 2\n"
              "[popups]\n"
              "border = \"accent\"\n");

        Theme theme(dir.path());
        QCOMPARE(theme.mode(), QString("light"));
        QVERIFY(theme.isLight());
        QCOMPARE(theme.background(), QColor("#eff1f5"));
        QCOMPARE(theme.darkBackground(), QColor("#e3e4e8"));
        QCOMPARE(theme.foreground(), QColor("#4c4f69"));
        QVERIFY(theme.textDim().lightness() < theme.background().lightness());
        QVERIFY(theme.textFaint().lightness() < theme.background().lightness());
        QCOMPARE(theme.accent(), QString("#1e66f5"));
        QCOMPARE(theme.urgent(), QColor("#d20f39"));
        QCOMPARE(theme.success(), QColor("#40a02b"));
        QCOMPARE(theme.warning(), QColor("#df8e1d"));
        QCOMPARE(theme.fontBaseSize(), 14);
        QCOMPARE(theme.fontBody(), 14);
        QCOMPARE(theme.normalBorderWidth(), 2);
        QCOMPARE(theme.popupBorder(), QColor("#1e66f5"));
        QVERIFY(theme.spacingScale() > 1.1);
    }

    void themeHonorsEnvOverrides() {
        QTemporaryDir dir;
        write(dir.path() + "/colors.toml",
              "mode = \"dark\"\n"
              "background = \"#1a1b26\"\n"
              "foreground = \"#a9b1d6\"\n"
              "accent = \"#7aa2f7\"\n");

        qputenv("OMARCHY_UI_THEME_DIR", dir.path().toUtf8());
        qputenv("OMARCHY_UI_ROUNDING", "8");
        qputenv("OMARCHY_UI_REDUCE_MOTION", "1");
        qputenv("OMARCHY_UI_FONT_FAMILY", "JetBrains Mono");

        Theme theme;
        QCOMPARE(theme.background(), QColor("#1a1b26"));
        QCOMPARE(theme.foreground(), QColor("#a9b1d6"));
        QCOMPARE(theme.accent(), QString("#7aa2f7"));
        QCOMPARE(theme.radius(), 8);
        QCOMPARE(theme.smallRadius(), 4);
        QVERIFY(theme.reduceMotion());
        QCOMPARE(theme.duration(280), 0);
        QCOMPARE(theme.fontFamily(), QString("JetBrains Mono"));

        qunsetenv("OMARCHY_UI_THEME_DIR");
        qunsetenv("OMARCHY_UI_ROUNDING");
        qunsetenv("OMARCHY_UI_REDUCE_MOTION");
        qunsetenv("OMARCHY_UI_FONT_FAMILY");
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
        const auto sAur = Parsers::parseManualOnlineSource("aur:cool-app-bin");
        QVERIFY(sAur.valid);
        QCOMPARE(sAur.aurPkgbase, QString("cool-app-bin"));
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

        const QString pkgbuild = PackageInspector::generatePkgbuildFromArchive("DemoApp.tar.gz", arcMeta, "Development");
        QVERIFY(pkgbuild.contains("pkgname=demo-studio"));
        QVERIFY(pkgbuild.contains("chmod 4755"));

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

    void rpmAndAppImagePkgbuildGenerationAndAurExport() {
        const auto rpmInfo = Parsers::parseLocalPackageFile("/tmp/super-app-2.4.1-1.x86_64.rpm");
        QVERIFY(rpmInfo.valid);
        QCOMPARE(rpmInfo.kind, QString("rpm"));
        QCOMPARE(rpmInfo.name, QString("super-app"));
        QCOMPARE(rpmInfo.version, QString("2.4.1"));

        RpmMetadata rpmMeta;
        rpmMeta.valid = true;
        rpmMeta.packageName = "Super App";
        rpmMeta.slug = "super-app";
        rpmMeta.version = "2.4.1";
        rpmMeta.summary = "Fast cross-platform tool";
        rpmMeta.architecture = "x86_64";
        rpmMeta.homepage = "https://example.org/super-app";
        rpmMeta.hasChromeSandbox = true;
        rpmMeta.chromeSandboxPaths = {"/opt/SuperApp/chrome-sandbox"};

        const QString rpmPb = PackageInspector::generatePkgbuildFromRpm("super-app-2.4.1-1.x86_64.rpm", rpmMeta);
        QVERIFY(rpmPb.contains("pkgname=super-app"));
        QVERIFY(rpmPb.contains("pkgver=2.4.1"));
        QVERIFY(rpmPb.contains("bsdtar -xf 'super-app-2.4.1-1.x86_64.rpm' -C \"$pkgdir\""));
        QVERIFY(rpmPb.contains("chmod 4755 \"$pkgdir/opt/SuperApp/chrome-sandbox\""));

        const QString appImgPb = PackageInspector::generatePkgbuildFromAppImage(
            "NotesApp-1.5.0-x86_64.AppImage", "notesapp", "NotesApp", "1.5.0",
            "Markdown notes", "https://github.com/acme/notesapp", "Office");
        QVERIFY(appImgPb.contains("pkgname=notesapp"));
        QVERIFY(!appImgPb.contains("depends=('fuse2')"));
        QVERIFY(appImgPb.contains("--appimage-extract"));
        QVERIFY(appImgPb.contains("/opt/notesapp/AppRun"));
        QVERIFY(appImgPb.contains("Exec=\"${_exec}\" %U"));
        QVERIFY(!appImgPb.contains("%%U"));
        QVERIFY(appImgPb.contains("Categories=Office;"));

        QTemporaryDir pbDir;
        QTemporaryDir exportRoot;
        write(pbDir.filePath("PKGBUILD"), appImgPb.toUtf8());
        write(pbDir.filePath("NotesApp-1.5.0-x86_64.AppImage"), "fake-appimage-payload");

        const auto exported = PackageInspector::exportAurPackage(
            pbDir.path(), exportRoot.path(), "notesapp",
            "https://github.com/acme/notesapp/releases/download/v1.5.0/NotesApp-1.5.0-x86_64.AppImage",
            "https://github.com/acme/notesapp");
        QVERIFY2(exported.ok, qPrintable(exported.error));
        QCOMPARE(exported.aurPkgName, QString("notesapp-bin"));
        QVERIFY(QFileInfo::exists(exported.pkgbuildPath));
        QVERIFY(QFileInfo::exists(exported.readmePath));

        QFile pbOut(exported.pkgbuildPath);
        QVERIFY(pbOut.open(QIODevice::ReadOnly));
        const QString pbText = QString::fromUtf8(pbOut.readAll());
        QVERIFY(pbText.contains("pkgname=notesapp-bin"));
        QVERIFY(pbText.contains("provides=('notesapp')"));
        QVERIFY(pbText.contains("https://github.com/acme/notesapp/releases/download/v1.5.0/NotesApp-1.5.0-x86_64.AppImage"));
        QVERIFY(!pbText.contains("sha256sums=('SKIP')"));
        if (!QStandardPaths::findExecutable("makepkg").isEmpty())
            QVERIFY(QFileInfo::exists(exported.srcinfoPath));
    }

    void searchResultRankingAndInstallability() {
        SearchResult omarchyRepo;
        omarchyRepo.name = "obsidian";
        omarchyRepo.displayName = "obsidian";
        omarchyRepo.source = "repo";
        omarchyRepo.kind = "repo";
        omarchyRepo.repository = "omarchy";

        SearchResult aurBin;
        aurBin.name = "obsidian-bin";
        aurBin.displayName = "obsidian-bin";
        aurBin.source = "aur";
        aurBin.kind = "aur";
        aurBin.repository = "aur";
        aurBin.votesOrStars = 120;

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

        SearchResult missingYayAur;
        missingYayAur.name = "obsidian";
        missingYayAur.displayName = "obsidian";
        missingYayAur.source = "aur";
        missingYayAur.kind = "aur";

        Parsers::evaluateAndRankSearchResult(omarchyRepo, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(aurBin, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(flatpak, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(webPage, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(wrongArch, "obsidian", true, true, true);
        Parsers::evaluateAndRankSearchResult(missingYayAur, "obsidian", false, true, true);

        QVERIFY(omarchyRepo.installable);
        QVERIFY(aurBin.installable);
        QVERIFY(flatpak.installable);
        QVERIFY(webPage.installable);
        QVERIFY(!wrongArch.installable);
        QVERIFY(!wrongArch.unavailableReason.isEmpty());
        QVERIFY(!missingYayAur.installable);
        QVERIFY(missingYayAur.unavailableReason.contains("yay"));

        QVERIFY(omarchyRepo.installScore > aurBin.installScore);
        QVERIFY(aurBin.installScore > flatpak.installScore);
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

    void aurAutoSetupAndCredentialsBackupImportRoundTrip() {
        QTemporaryDir home1;
        QTemporaryDir data1;
        // Pre-seed ~/.ssh/config to ensure Parcel preserves unrelated host blocks.
        QVERIFY(QDir().mkpath(home1.path() + "/.ssh"));
        write(home1.path() + "/.ssh/config", "Host github.com\n  User git\n");

        const auto setup = AurPublisher::autoSetupNewAccount(
            data1.path(), "testauruser", "Alex Example", "alex@example.com", home1.path());
        QVERIFY2(setup.ok, qPrintable(setup.error));
        QVERIFY(setup.keyGenerated);
        QVERIFY(setup.sshConfigUpdated);
        QVERIFY(setup.profile.hasKey());
        QVERIFY(setup.profile.sshConfigInstalled);
        QCOMPARE(setup.profile.maintainerHeader(), QString("# Maintainer: Alex Example <alex@example.com>"));
        QVERIFY(QFileInfo::exists(setup.backupFile));

        // Verify ~/.ssh/config kept github.com AND added aur.archlinux.org.
        QFile cfg(home1.path() + "/.ssh/config");
        QVERIFY(cfg.open(QIODevice::ReadOnly));
        const QString cfgText = QString::fromUtf8(cfg.readAll());
        QVERIFY(cfgText.contains("Host github.com"));
        QVERIFY(cfgText.contains("Host aur.archlinux.org"));
        QVERIFY(cfgText.contains("parcel_aur_ed25519"));

        // Export to a custom portable backup file and import into a brand-new machine home/data dir.
        QTemporaryDir transferDir;
        const QString portableFile = transferDir.filePath("my-aur-backup.json");
        QString err;
        QVERIFY2(AurPublisher::exportCredentialsBundle(setup.profile, portableFile, &err), qPrintable(err));
        const auto perms = QFile::permissions(portableFile);
        QVERIFY(perms.testFlag(QFile::ReadOwner));
        QVERIFY(perms.testFlag(QFile::WriteOwner));
        QVERIFY(!perms.testFlag(QFile::ReadOther));

        QTemporaryDir home2;
        QTemporaryDir data2;
        const auto imported = AurPublisher::importCredentialsBundle(portableFile, data2.path(), home2.path());
        QVERIFY2(imported.ok, qPrintable(imported.error));
        QCOMPARE(imported.profile.username, QString("testauruser"));
        QCOMPARE(imported.profile.maintainerName, QString("Alex Example"));
        QCOMPARE(imported.profile.email, QString("alex@example.com"));
        QCOMPARE(imported.profile.publicKey, setup.profile.publicKey);
        QVERIFY(imported.profile.hasKey());
        QVERIFY(imported.profile.sshConfigInstalled);

        // Verify exported AUR PKGBUILD includes the Maintainer header.
        QTemporaryDir pbDir;
        QTemporaryDir expDir;
        const QString rawPb = PackageInspector::generatePkgbuildFromAppImage(
            "Demo-1.0.0-x86_64.AppImage", "demo", "Demo", "1.0.0", "Demo app");
        write(pbDir.filePath("PKGBUILD"), rawPb.toUtf8());
        write(pbDir.filePath("Demo-1.0.0-x86_64.AppImage"), "payload");
        const auto aurExp = PackageInspector::exportAurPackage(
            pbDir.path(), expDir.path(), "demo",
            "https://example.org/Demo-1.0.0-x86_64.AppImage",
            "https://example.org",
            imported.profile.maintainerHeader());
        QVERIFY2(aurExp.ok, qPrintable(aurExp.error));
        QFile pbOut(aurExp.pkgbuildPath);
        QVERIFY(pbOut.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(pbOut.readAll()).startsWith("# Maintainer: Alex Example <alex@example.com>\n"));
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

    void elfDepsChecksumLintAndWaylandToggle() {
        // 1. ELF dependency detection on a real Arch binary + PKGBUILD depends injection.
        if (!QStandardPaths::findExecutable("readelf").isEmpty() && QFileInfo::exists("/usr/bin/true")) {
            QTemporaryDir elfDir;
            QVERIFY(QFile::copy("/usr/bin/true", elfDir.filePath("true")));
            const auto rep = PackageInspector::detectElfDependencies(elfDir.path());
            QVERIFY(rep.scanned);
            QCOMPARE(rep.elfFileCount, 1);
            QVERIFY(rep.archDepends.contains("glibc"));

            const QString rawPb = "pkgname=demo\npkgver=1.0\nlicense=('MIT')\npackage() {\n  true\n}\n";
            const QString withDeps = PackageInspector::injectDependsIntoPkgbuild(rawPb, rep.archDepends);
            QVERIFY(withDeps.contains("depends=("));
            QVERIFY(withDeps.contains("'glibc'"));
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

        // 3. Built-in PKGBUILD linter.
        QTemporaryDir lintDir;
        const QString badPb = lintDir.filePath("PKGBUILD");
        write(badPb, "pkgname=bad\nExec=\"/opt/bad/app\" %%U\n");
        const auto badLint = PackageInspector::lintArchPackage(badPb);
        QVERIFY(!badLint.ok);
        QVERIFY(!badLint.errors.isEmpty());
        QVERIFY(!badLint.warnings.isEmpty());

        // 4. Native Wayland flag toggle on .desktop files.
        QTemporaryDir dfDir;
        const QString dfPath = dfDir.filePath("demo.desktop");
        write(dfPath, "[Desktop Entry]\nType=Application\nName=Demo\nExec=\"/opt/demo/app\" %U\nCategories=Utility;\n");
        QVERIFY(!MenuManager::isWaylandFlagEnabled(dfPath));
        const auto onRes = MenuManager::setWaylandFlag(dfPath, true, dfDir.path(), false);
        QVERIFY2(onRes.ok, qPrintable(onRes.error));
        QVERIFY(MenuManager::isWaylandFlagEnabled(dfPath));
        QCOMPARE(MenuManager::parseDesktopFile(dfPath).value("Exec"),
                 QString("\"/opt/demo/app\" --ozone-platform-hint=auto %U"));

        const auto offRes = MenuManager::setWaylandFlag(dfPath, false, dfDir.path(), false);
        QVERIFY2(offRes.ok, qPrintable(offRes.error));
        QVERIFY(!MenuManager::isWaylandFlagEnabled(dfPath));
        QCOMPARE(MenuManager::parseDesktopFile(dfPath).value("Exec"),
                 QString("\"/opt/demo/app\" %U"));
    }

    void authPromptParsersRecognizeFingerprintAndPasswordPrompts() {
        const auto fp = Parsers::parseAuthPromptLine("Place your right index finger on the fingerprint reader");
        QCOMPARE(fp.kind, AuthPromptEvent::FingerprintPrompt);
        QVERIFY(fp.message.contains("right index finger"));

        const auto swipe = Parsers::parseAuthPromptLine("Swipe your finger across the fingerprint reader");
        QCOMPARE(swipe.kind, AuthPromptEvent::FingerprintPrompt);

        const auto retry = Parsers::parseAuthPromptLine("Failed to match fingerprint");
        QCOMPARE(retry.kind, AuthPromptEvent::FingerprintRetry);

        const auto timeout = Parsers::parseAuthPromptLine("Verification timed out");
        QCOMPARE(timeout.kind, AuthPromptEvent::FingerprintTimeout);

        const auto pwRetry = Parsers::parseAuthPromptLine("Sorry, try again.");
        QCOMPARE(pwRetry.kind, AuthPromptEvent::PasswordRetry);

        const auto pwPrompt = Parsers::parseAuthPromptLine("[sudo] password for asteng88:");
        QCOMPARE(pwPrompt.kind, AuthPromptEvent::PasswordPrompt);

        const auto normal = Parsers::parseAuthPromptLine(":: Synchronizing package databases...");
        QCOMPARE(normal.kind, AuthPromptEvent::None);

        QCOMPARE(Parsers::formatFingerPrompt("right-index-finger"),
                 QString("Place your right index finger on the fingerprint reader"));
        QCOMPARE(Parsers::formatFingerPrompt("any"),
                 QString("Place your finger on the fingerprint reader"));

        QVERIFY(!Parsers::pamConfigHasFprintd("# auth sufficient pam_fprintd.so\nauth include system-auth\n"));
        QVERIFY(Parsers::pamConfigHasFprintd("auth sufficient pam_fprintd.so\nauth include system-auth\n"));
    }

    void interactiveAskpassHandlesMultiplePromptsAndQueuedPasswords() {
        AskpassServer server;
        QString err;
        QVERIFY2(server.startInteractive(&err), qPrintable(err));
        QVERIFY(server.isInteractive());
        const QString sockPath = server.socketPath();

        QStringList prompts;
        int deliveredCount = 0;
        connect(&server, &AskpassServer::passwordRequested, this, [&](const QString &p) {
            prompts.append(p);
        });
        connect(&server, &AskpassServer::passwordDelivered, this, [&]() {
            ++deliveredCount;
        });

        // 1. First on-demand prompt.
        QLocalSocket c1;
        c1.connectToServer(sockPath, QIODevice::ReadWrite);
        QVERIFY(c1.waitForConnected(1000));
        c1.write("[sudo] password for alice:\n");
        c1.flush();
        QTRY_COMPARE(prompts.size(), 1);
        QCOMPARE(prompts.last(), QString("[sudo] password for alice:"));
        QVERIFY(server.hasPendingRequest());

        QVERIFY(server.submitPassword("first-pass"));
        QTRY_VERIFY(c1.bytesAvailable() > 0);
        QCOMPARE(QString::fromUtf8(c1.readAll()).trimmed(), QString("first-pass"));
        QCOMPARE(deliveredCount, 1);

        // 2. Second prompt during the same operation must re-prompt instead of silently failing.
        QLocalSocket c2;
        c2.connectToServer(sockPath, QIODevice::ReadWrite);
        QVERIFY(c2.waitForConnected(1000));
        c2.write("[sudo] password for alice (step 2):\n");
        c2.flush();
        QTRY_COMPARE(prompts.size(), 2);
        QVERIFY(server.submitPassword("second-pass"));
        QTRY_VERIFY(c2.bytesAvailable() > 0);
        QCOMPARE(QString::fromUtf8(c2.readAll()).trimmed(), QString("second-pass"));
        QCOMPARE(deliveredCount, 2);

        // 3. Queued password (submitted while pam_fprintd is active) is delivered one-shot.
        QVERIFY(!server.submitPassword("queued-pass"));
        QVERIFY(server.hasQueuedPassword());

        QLocalSocket c3;
        c3.connectToServer(sockPath, QIODevice::ReadWrite);
        QVERIFY(c3.waitForConnected(1000));
        QTRY_VERIFY(c3.bytesAvailable() > 0);
        QCOMPARE(QString::fromUtf8(c3.readAll()).trimmed(), QString("queued-pass"));
        QVERIFY(!server.hasQueuedPassword());
        QCOMPARE(deliveredCount, 3);

        // 4. Cancellation disconnects pending askpass client with empty output.
        QLocalSocket c4;
        c4.connectToServer(sockPath, QIODevice::ReadWrite);
        QVERIFY(c4.waitForConnected(1000));
        c4.write("password:\n");
        c4.flush();
        QTRY_COMPARE(prompts.size(), 3);
        server.cancelPendingRequests();
        QTRY_COMPARE(c4.state(), QLocalSocket::UnconnectedState);
        QVERIFY(c4.readAll().isEmpty());

        server.stop();
        QVERIFY(!QFile::exists(sockPath));
    }

    void backendPromptsForSecondInstallAuthFingerprintAndPassword() {
        QTemporaryDir dir;
        const QString binDir = dir.path() + "/bin";
        QVERIFY(QDir().mkpath(binDir));

        const QString fakePacman = binDir + "/pacman";
        write(fakePacman, "#!/bin/sh\necho 'demo 1.0.0-1'\n");
        QVERIFY(QFile::setPermissions(fakePacman, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QString step1Gate = dir.path() + "/step1.go";
        const QString step2StartGate = dir.path() + "/step2_start.go";
        const QString step2Gate = dir.path() + "/step2.go";
        const QString pwLog = dir.path() + "/passwords.txt";

        // Tiny helper script simulating SUDO_ASKPASS client over PARCEL_ASKPASS_SOCKET.
        const QString askHelper = binDir + "/ask_helper.py";
        write(askHelper,
              "#!/usr/bin/env python3\n"
              "import os, socket, sys\n"
              "s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)\n"
              "s.connect(os.environ['PARCEL_ASKPASS_SOCKET'])\n"
              "s.sendall((sys.argv[1] + '\\n').encode())\n"
              "data = b''\n"
              "while not data.endswith(b'\\n'):\n"
              "    chunk = s.recv(1024)\n"
              "    if not chunk:\n"
              "        break\n"
              "    data += chunk\n"
              "s.close()\n"
              "sys.stdout.write(data.decode().strip())\n");
        QVERIFY(QFile::setPermissions(askHelper, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        // Fake yay that triggers TWO authentication prompts during one install:
        // Prompt #1: fingerprint prompt -> user queues password -> timeout hands off to askpass.
        // Prompt #2: second fingerprint prompt -> mismatch -> timeout -> live password prompt.
        const QString fakeYay = binDir + "/yay";
        write(fakeYay,
              "#!/bin/sh\n"
              "set -eu\n"
              "echo 'Place your right index finger on the fingerprint reader'\n"
              "while [ ! -f '" + step1Gate.toUtf8() + "' ]; do sleep 0.02; done\n"
              "echo 'Verification timed out'\n"
              "PW1=$(python3 '" + askHelper.toUtf8() + "' '[sudo] password for test (1):')\n"
              "echo \"$PW1\" >> '" + pwLog.toUtf8() + "'\n"
              "echo '==> Finished making: demo 1.0.0-1'\n"
              "while [ ! -f '" + step2StartGate.toUtf8() + "' ]; do sleep 0.02; done\n"
              "echo 'Place your right index finger on the fingerprint reader'\n"
              "while [ ! -f '" + step2Gate.toUtf8() + "' ]; do sleep 0.02; done\n"
              "echo 'Failed to match fingerprint'\n"
              "echo 'Verification timed out'\n"
              "PW2=$(python3 '" + askHelper.toUtf8() + "' '[sudo] password for test (2):')\n"
              "echo \"$PW2\" >> '" + pwLog.toUtf8() + "'\n"
              "echo '(1/1) installing demo'\n"
              "exit 0\n");
        QVERIFY(QFile::setPermissions(fakeYay, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", binDir.toUtf8() + ":" + oldPath);
        const auto restorePath = qScopeGuard([&]() { qputenv("PATH", oldPath); });

        Backend backend(dir.path(), false);
        QVariantMap item;
        item.insert("id", "aur:demo");
        item.insert("name", "demo");
        item.insert("displayName", "Demo");
        item.insert("source", "aur");
        backend.installApp(item);

        // Prompt #1: system asks for fingerprint; user enters password instead while sensor is active.
        QTRY_VERIFY(backend.authPromptPending());
        QVERIFY(backend.authFingerprintActive());
        QVERIFY(backend.authFingerprintMessage().contains("right index finger"));
        const int firstAttempt = backend.authPromptAttempt();

        backend.submitAuthPassword("first-secret");
        QVERIFY(backend.authPasswordQueued());
        write(step1Gate, "go");

        // Queued password is automatically delivered when fingerprint times out, dismissing prompt #1.
        QTRY_VERIFY(!backend.authPromptPending());

        // Advance to Prompt #2: SECOND authentication prompt during the same install MUST also prompt the user!
        write(step2StartGate, "go");
        QTRY_VERIFY(backend.authPromptPending());
        QVERIFY(backend.authFingerprintActive());
        QVERIFY(backend.authPromptAttempt() > firstAttempt);
        write(step2Gate, "go");

        // After fingerprint fails and times out, prompt transitions to password-required mode.
        QTRY_VERIFY(backend.authPasswordRequired());
        QVERIFY(!backend.authFingerprintActive());
        backend.submitAuthPassword("second-secret");

        QTRY_VERIFY(!backend.busy());
        QVERIFY2(backend.errorMessage().isEmpty(), qPrintable(backend.errorMessage()));
        QVERIFY(!backend.authPromptPending());

        QFile logFile(pwLog);
        QVERIFY(logFile.open(QIODevice::ReadOnly));
        const QStringList recorded = QString::fromUtf8(logFile.readAll()).trimmed().split('\n');
        QCOMPARE(recorded, QStringList({"first-secret", "second-secret"}));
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
