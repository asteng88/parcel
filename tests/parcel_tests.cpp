#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "askpass.h"
#include "backend.h"
#include "manifest.h"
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

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }
};

QTEST_MAIN(ParcelTests)
#include "parcel_tests.moc"
