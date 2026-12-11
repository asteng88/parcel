#include "theme.h"

#include <QColor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace {

constexpr int kRoundingPollMs = 500;
constexpr int kRoundingTimeoutMs = 1000;

QString defaultThemeDir() {
    const QString omarchy = QDir::homePath() + "/.config/omarchy/current/theme";
    return QDir(omarchy).exists() ? omarchy : QString();
}

} // namespace

Theme::Theme(const QString &currentDirectory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(currentDirectory.isEmpty() ? defaultThemeDir() : currentDirectory),
      m_hyprctl(hyprctl.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctl) {
    loadUserConfig();
    readDesktopPortal();

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    if (!m_directory.isEmpty() && QDir(m_directory).exists()) {
        m_watcher.addPath(m_directory);
        const QString colors = m_directory + "/colors.toml";
        if (QFileInfo::exists(colors))
            m_watcher.addPath(colors);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    }

    if (!m_hyprctl.isEmpty()) {
        m_roundingTimeout.setSingleShot(true);
        m_roundingTimeout.setInterval(kRoundingTimeoutMs);
        connect(&m_roundingTimeout, &QTimer::timeout, this, [this]() {
            if (m_roundingProcess.state() != QProcess::NotRunning)
                m_roundingProcess.kill();
        });
        connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            m_roundingTimeout.stop();
            if (status != QProcess::NormalExit || code != 0 || m_hasCustomRadius)
                return;
            const QJsonDocument doc = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput());
            if (!doc.isObject())
                return;
            const int r = std::clamp(doc.object().value("int").toInt(0), 0, 16);
            if (r != m_radius) {
                m_radius = r;
                emit changed();
            }
        });
        m_roundingPoll.setInterval(kRoundingPollMs);
        connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
        if (!currentDirectory.isEmpty() || !hyprctl.isEmpty()) {
            m_radius = 0;
            refreshRounding();
            m_roundingPoll.start();
        }
    }

    reload();
}

Theme::~Theme() {
    m_roundingPoll.stop();
    m_roundingTimeout.stop();
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(300);
    }
}

QStringList Theme::availablePresets() const {
    return {
        QStringLiteral("system"),
        QStringLiteral("fedora-dark"),
        QStringLiteral("fedora-light"),
        QStringLiteral("tokyo-night"),
        QStringLiteral("catppuccin"),
        QStringLiteral("nord"),
        QStringLiteral("dracula"),
    };
}

QString Theme::presetDisplayName(const QString &p) const {
    if (p == "system") return tr("System (Desktop Portal)");
    if (p == "fedora-dark") return tr("Fedora Blue Dark");
    if (p == "fedora-light") return tr("Fedora Light");
    if (p == "tokyo-night") return tr("Tokyo Night");
    if (p == "catppuccin") return tr("Catppuccin Mocha");
    if (p == "nord") return tr("Nord");
    if (p == "dracula") return tr("Dracula");
    return p;
}

QString Theme::configPath() const {
    if (!qEnvironmentVariableIsEmpty("PARCEL_DATA_DIR"))
        return qEnvironmentVariable("PARCEL_DATA_DIR") + "/theme.json";
    return QDir::homePath() + "/.config/parcel/theme.json";
}

void Theme::loadUserConfig() {
    QFile f(configPath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const QString savedPreset = obj.value("preset").toString();
    if (availablePresets().contains(savedPreset))
        m_preset = savedPreset;
    if (obj.contains("radius")) {
        m_radius = std::clamp(obj.value("radius").toInt(6), 0, 16);
        m_hasCustomRadius = true;
    }
}

void Theme::saveUserConfig() const {
    const QString path = configPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject obj;
    obj["preset"] = m_preset;
    if (m_hasCustomRadius)
        obj["radius"] = m_radius;
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

void Theme::setPreset(const QString &preset) {
    if (!availablePresets().contains(preset) || m_preset == preset)
        return;
    m_preset = preset;
    saveUserConfig();
    applyPalette();
    emit changed();
}

void Theme::setRadius(int radius) {
    const int clamped = std::clamp(radius, 0, 16);
    if (m_radius == clamped && m_hasCustomRadius)
        return;
    m_radius = clamped;
    m_hasCustomRadius = true;
    saveUserConfig();
    emit changed();
}

void Theme::readDesktopPortal() {
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen")
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.Settings"),
        QStringLiteral("Read"));
    msg << QStringLiteral("org.freedesktop.appearance")
        << QStringLiteral("color-scheme");

    // Asynchronous non-blocking call with short 1.5s timeout so missing/slow portals (e.g. WSL) never stall startup.
    QDBusPendingCall pending = bus.asyncCall(msg, 1500);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher]() {
        watcher->deleteLater();
        QDBusPendingReply<QVariant> reply = *watcher;
        if (!reply.isValid())
            return;
        QVariant inner = reply.value();
        if (inner.canConvert<QDBusVariant>())
            inner = inner.value<QDBusVariant>().variant();
        const uint val = inner.toUInt();
        const bool darkNow = (val != 2);
        if (darkNow != m_portalDark) {
            m_portalDark = darkNow;
            if (m_preset == "system") {
                applyPalette();
                emit changed();
            }
        }
    });
}

void Theme::applyPalette() {
    QString effective = m_preset;
    if (effective == "system")
        effective = m_portalDark ? QStringLiteral("fedora-dark") : QStringLiteral("fedora-light");

    if (effective == "fedora-light") {
        m_isDark = false;
        m_bg = "#f4f6fb";
        m_surface = "#ffffff";
        m_surfaceAlt = "#eaEEF7";
        m_card = "#ffffff";
        m_border = "#d1d9e8";
        m_text = "#161c28";
        m_textMuted = "#4d5a73";
        m_textFaint = "#76839b";
        m_accent = "#3c6eb4";
        m_success = "#1f8f54";
        m_warning = "#b87a00";
        m_danger = "#c93848";
    } else if (effective == "tokyo-night") {
        m_isDark = true;
        m_bg = "#1a1b26";
        m_surface = "#16161e";
        m_surfaceAlt = "#24283b";
        m_card = "#1f2335";
        m_border = "#333952";
        m_text = "#c0caf5";
        m_textMuted = "#9aa5ce";
        m_textFaint = "#6c769d";
        m_accent = "#7aa2f7";
        m_success = "#9ece6a";
        m_warning = "#e0af68";
        m_danger = "#f7768e";
    } else if (effective == "catppuccin") {
        m_isDark = true;
        m_bg = "#1e1e2e";
        m_surface = "#181825";
        m_surfaceAlt = "#313244";
        m_card = "#242538";
        m_border = "#45475a";
        m_text = "#cdd6f4";
        m_textMuted = "#a6adc8";
        m_textFaint = "#7f849c";
        m_accent = "#89b4fa";
        m_success = "#a6e3a1";
        m_warning = "#f9e2af";
        m_danger = "#f38ba8";
    } else if (effective == "nord") {
        m_isDark = true;
        m_bg = "#2e3440";
        m_surface = "#272c36";
        m_surfaceAlt = "#3b4252";
        m_card = "#343b49";
        m_border = "#4c566a";
        m_text = "#eceff4";
        m_textMuted = "#d8dee9";
        m_textFaint = "#94a0b8";
        m_accent = "#88c0d0";
        m_success = "#a3be8c";
        m_warning = "#ebcb8b";
        m_danger = "#bf616a";
    } else if (effective == "dracula") {
        m_isDark = true;
        m_bg = "#282a36";
        m_surface = "#21222c";
        m_surfaceAlt = "#343746";
        m_card = "#2d303e";
        m_border = "#44475a";
        m_text = "#f8f8f2";
        m_textMuted = "#bdbfd4";
        m_textFaint = "#8a92b8";
        m_accent = "#bd93f9";
        m_success = "#50fa7b";
        m_warning = "#f1fa8c";
        m_danger = "#ff5555";
    } else {
        // fedora-dark (default)
        m_isDark = true;
        m_bg = "#101319";
        m_surface = "#151922";
        m_surfaceAlt = "#1c2230";
        m_card = "#171c26";
        m_border = "#2a3346";
        m_text = "#eef2fb";
        m_textMuted = "#9ca7be";
        m_textFaint = "#707c96";
        m_accent = "#51a2da";
        m_success = "#57d18c";
        m_warning = "#f2c14e";
        m_danger = "#f26d7d";
    }

    if (m_preset == "system" && !m_portalAccent.isEmpty())
        m_accent = m_portalAccent;

    // Optional colors.toml override when an explicit theme directory was supplied in system mode.
    if (m_preset == "system" && !m_directory.isEmpty()) {
        QString fromToml = readAccent(m_directory + "/theme/colors.toml");
        if (fromToml.isEmpty())
            fromToml = readAccent(m_directory + "/colors.toml");
        if (!fromToml.isEmpty())
            m_accent = fromToml;
    }
}

QString Theme::accentForeground() const {
    const QColor c(m_accent);
    if (!c.isValid())
        return QStringLiteral("#101319");
    auto lin = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    const double lum = 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
    return lum > 0.36 ? QStringLiteral("#101319") : QStringLiteral("#f8fafc");
}

QString Theme::readAccent(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    static const QRegularExpression accentRe(R"(^\s*accent\s*=\s*["'](#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8}))["'])");
    QTextStream in(&file);
    while (!in.atEnd()) {
        const auto m = accentRe.match(in.readLine());
        if (m.hasMatch())
            return m.captured(1);
    }
    return {};
}

void Theme::reload() {
    applyPalette();
    emit changed();
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingTimeout.start();
    m_roundingProcess.start(m_hyprctl, {"getoption", "decoration:rounding", "-j"});
}
