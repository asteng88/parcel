// Parcel — native Fedora software manager for DNF, COPR, Flatpak, GitHub, and local packages.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "askpass.h"
#include "backend.h"
#include "cli.h"
#include "modern_icon_provider.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // When sudo spawns Parcel as SUDO_ASKPASS, return the session password from
    // the parent Parcel instance over its private 0600 socket and exit.
    if (qEnvironmentVariableIsSet("PARCEL_ASKPASS_SOCKET"))
        return AskpassServer::runAskpassClient(qEnvironmentVariable("PARCEL_ASKPASS_SOCKET"));

    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i)
        rawArgs.append(QString::fromLocal8Bit(argv[i]));

    const bool cliMode = Cli::isCliCommand(rawArgs);
    if (cliMode) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QPA_PLATFORMTHEME", "");
    }

    QCoreApplication::setApplicationName("parcel");
    QCoreApplication::setApplicationVersion("0.3.0");
    if (!cliMode) {
        // Set before QGuiApplication initializes platform/portal services so Qt
        // registers the right desktop ID once instead of re-registering later.
        QGuiApplication::setDesktopFileName("parcel");
    }

    QGuiApplication app(argc, argv);

    if (cliMode)
        return Cli::run(app.arguments());

    app.setWindowIcon(QIcon(QStringLiteral(":/parcel.png")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated if the language configuration changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("modernrust"), new ModernIconProvider());
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Support opening a local .rpm, .AppImage, .deb, or archive directly (e.g. `parcel foo.rpm` or `Exec=parcel %f`).
    const QStringList args = app.arguments();
    if (args.size() >= 2 && args[1] != "open") {
        const QString candidate = args[1];
        if (candidate.startsWith("file://") || QFileInfo::exists(candidate)) {
            QMetaObject::invokeMethod(&backend, [&backend, candidate]() {
                backend.installLocalFile(candidate);
            }, Qt::QueuedConnection);
        }
    }

    return app.exec();
}
