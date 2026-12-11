// Parcel — search, install, update, and remove apps on Omarchy.

#include <QFileInfo>
#include <QFont>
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
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // When sudo spawns Parcel as SUDO_ASKPASS, fetch the password from the
    // parent Parcel instance over its private 0600 socket and exit.
    if (qEnvironmentVariableIsSet("PARCEL_ASKPASS_SOCKET")) {
        const QString prompt = argc >= 2 ? QString::fromLocal8Bit(argv[1]) : QString();
        return AskpassServer::runAskpassClient(qEnvironmentVariable("PARCEL_ASKPASS_SOCKET"), prompt);
    }

    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i)
        rawArgs.append(QString::fromLocal8Bit(argv[i]));

    const bool cliMode = Cli::isCliCommand(rawArgs);
    if (cliMode) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("QT_QPA_PLATFORMTHEME", "");
    } else if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("parcel");
    app.setApplicationVersion("0.3.0");

    if (cliMode)
        return Cli::run(app.arguments());

    // Matches the window to parcel.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("parcel");
    app.setWindowIcon(QIcon(QStringLiteral(":/parcel.png")));

    QQuickStyle::setStyle("Basic");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    auto applyAppFont = [&app, &theme]() {
        QFont f(theme.fontFamily());
        f.setPixelSize(theme.fontBody());
        app.setFont(f);
    };
    applyAppFont();
    QObject::connect(&theme, &Theme::changed, &app, applyAppFont);

    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Support opening a local .AppImage or .pkg.tar.* file directly (e.g. `parcel foo.AppImage` or `Exec=parcel %f`).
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
