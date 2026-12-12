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
#include <QSaveFile>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace {

QString rgbHex(int r, int g, int b) {
    return QColor(r, g, b).name(QColor::HexRgb);
}

QString blendHex(const QString &baseHex, const QString &tintHex, double alpha) {
    const QColor a(baseHex);
    const QColor b(tintHex);
    if (!a.isValid() || !b.isValid())
        return baseHex;
    const double t = std::clamp(alpha, 0.0, 1.0);
    const double inv = 1.0 - t;
    return QColor(
        static_cast<int>(std::round(a.red() * inv + b.red() * t)),
        static_cast<int>(std::round(a.green() * inv + b.green() * t)),
        static_cast<int>(std::round(a.blue() * inv + b.blue() * t)))
        .name(QColor::HexRgb);
}

QString adjustBrightness(const QString &hex, double delta) {
    if (delta >= 0.0)
        return blendHex(hex, QStringLiteral("#ffffff"), delta);
    return blendHex(hex, QStringLiteral("#000000"), -delta);
}

bool isDarkPresetName(const QString &preset) {
    return preset == "fluent-dark" || preset == "darkly" || preset == "cyborg"
           || preset == "dracula" || preset == "obsidian-paper";
}

bool isLightPresetName(const QString &preset) {
    return preset == "fluent-light" || preset == "cosmo" || preset == "minty";
}

QString migrateLegacyPreset(const QString &saved) {
    if (saved == "fedora-light") return QStringLiteral("fluent-light");
    if (saved == "fedora-dark") return QStringLiteral("fluent-dark");
    if (saved == "tokyo-night" || saved == "catppuccin") return QStringLiteral("darkly");
    if (saved == "nord") return QStringLiteral("obsidian-paper");
    return saved;
}

} // namespace

Theme::Theme(QObject *parent)
    : QObject(parent) {
    loadUserConfig();
    readDesktopPortal();
    applyPalette();
}

QStringList Theme::availablePresets() const {
    return {
        QStringLiteral("system"),
        QStringLiteral("fluent-light"),
        QStringLiteral("fluent-dark"),
        QStringLiteral("cosmo"),
        QStringLiteral("darkly"),
        QStringLiteral("cyborg"),
        QStringLiteral("minty"),
        QStringLiteral("dracula"),
        QStringLiteral("obsidian-paper"),
    };
}

QString Theme::presetDisplayName(const QString &p) const {
    if (p == "system") return tr("System (Portal)");
    if (p == "fluent-light") return tr("Fluent Light");
    if (p == "fluent-dark") return tr("Fluent Dark");
    if (p == "cosmo") return tr("Cosmo");
    if (p == "darkly") return tr("Darkly");
    if (p == "cyborg") return tr("Cyborg");
    if (p == "minty") return tr("Minty");
    if (p == "dracula") return tr("Dracula");
    if (p == "obsidian-paper") return tr("Obsidian Paper");
    return p;
}

QString Theme::presetSwatch(const QString &p) const {
    if (p == "fluent-light") return rgbHex(0, 103, 192);
    if (p == "fluent-dark") return rgbHex(76, 194, 255);
    if (p == "cosmo") return rgbHex(37, 99, 235);
    if (p == "darkly") return rgbHex(59, 130, 246);
    if (p == "cyborg") return rgbHex(6, 182, 212);
    if (p == "minty") return rgbHex(13, 148, 136);
    if (p == "dracula") return rgbHex(189, 147, 249);
    if (p == "obsidian-paper") return rgbHex(59, 130, 246);
    return m_accent;
}

QString Theme::iconUrl(const QString &name, const QString &fgHex, const QString &accentHex) const {
    const QString fg = fgHex.isEmpty() ? m_text : fgHex;
    const QString ac = accentHex.isEmpty() ? m_accent : accentHex;
    return QString("image://modernrust/%1?fg=%2&accent=%3")
        .arg(name,
             QString::fromLatin1(QUrl::toPercentEncoding(fg)),
             QString::fromLatin1(QUrl::toPercentEncoding(ac)));
}

QString Theme::configPath() const {
    if (!qEnvironmentVariableIsEmpty("PARCEL_DATA_DIR"))
        return qEnvironmentVariable("PARCEL_DATA_DIR") + "/theme.json";
    if (!qEnvironmentVariableIsEmpty("XDG_CONFIG_HOME"))
        return qEnvironmentVariable("XDG_CONFIG_HOME") + "/parcel/theme.json";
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
    const QString savedPreset = migrateLegacyPreset(obj.value("preset").toString());
    if (availablePresets().contains(savedPreset))
        m_preset = savedPreset;
    const QString savedDark = migrateLegacyPreset(obj.value("lastDarkPreset").toString());
    if (isDarkPresetName(savedDark))
        m_lastDarkPreset = savedDark;
    else if (isDarkPresetName(m_preset))
        m_lastDarkPreset = m_preset;
    const QString savedLight = migrateLegacyPreset(obj.value("lastLightPreset").toString());
    if (isLightPresetName(savedLight))
        m_lastLightPreset = savedLight;
    else if (isLightPresetName(m_preset))
        m_lastLightPreset = m_preset;
    if (obj.contains("radius"))
        m_radius = std::clamp(obj.value("radius").toInt(8), 0, 14);
}

void Theme::saveUserConfig() const {
    const QString path = configPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject obj;
    obj["preset"] = m_preset;
    if (isDarkPresetName(m_lastDarkPreset))
        obj["lastDarkPreset"] = m_lastDarkPreset;
    if (isLightPresetName(m_lastLightPreset))
        obj["lastLightPreset"] = m_lastLightPreset;
    obj["radius"] = m_radius;
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

void Theme::setPreset(const QString &preset) {
    const QString normalized = migrateLegacyPreset(preset);
    if (!availablePresets().contains(normalized) || m_preset == normalized)
        return;
    m_preset = normalized;
    if (isDarkPresetName(normalized))
        m_lastDarkPreset = normalized;
    else if (isLightPresetName(normalized))
        m_lastLightPreset = normalized;
    saveUserConfig();
    applyPalette();
    emit changed();
}

void Theme::setDarkMode(bool dark) {
    if (dark) {
        if (isLightPresetName(m_preset))
            m_lastLightPreset = m_preset;
        const QString target = isDarkPresetName(m_lastDarkPreset)
                                   ? m_lastDarkPreset
                                   : QStringLiteral("fluent-dark");
        if (m_isDark && m_preset == target)
            return;
        m_preset = target;
    } else {
        if (isDarkPresetName(m_preset))
            m_lastDarkPreset = m_preset;
        const QString target = isLightPresetName(m_lastLightPreset)
                                   ? m_lastLightPreset
                                   : QStringLiteral("fluent-light");
        if (!m_isDark && m_preset == target)
            return;
        m_preset = target;
    }
    saveUserConfig();
    applyPalette();
    emit changed();
}

void Theme::toggleDarkMode() {
    setDarkMode(!m_isDark);
}

void Theme::setRadius(int radius) {
    const int clamped = std::clamp(radius, 0, 14);
    if (m_radius == clamped)
        return;
    m_radius = clamped;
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

    // Asynchronous non-blocking call with short 1.5s timeout so missing/slow portals never stall startup.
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
        effective = m_portalDark ? QStringLiteral("fluent-dark") : QStringLiteral("fluent-light");

    // Exact RGB tokens from asteng88/ModernRust src/theme.rs
    if (effective == "fluent-light") {
        m_isDark = false;
        m_bg = rgbHex(243, 243, 243);
        m_surface = rgbHex(251, 251, 251);
        m_surfaceAlt = rgbHex(240, 240, 240);
        m_surfaceHover = rgbHex(234, 234, 234);
        m_surfaceActive = rgbHex(224, 224, 224);
        m_text = rgbHex(26, 26, 26);
        m_textMuted = rgbHex(92, 92, 92);
        m_textFaint = rgbHex(118, 126, 140);
        m_border = rgbHex(214, 214, 214);
        m_borderStrong = rgbHex(184, 184, 184);
        m_divider = rgbHex(229, 229, 229);
        m_inputBg = rgbHex(255, 255, 255);
        m_inputBorder = rgbHex(209, 213, 219);
        m_accent = rgbHex(0, 103, 192);
        m_secondary = rgbHex(92, 99, 106);
        m_success = rgbHex(21, 128, 61);
        m_info = rgbHex(2, 132, 199);
        m_warning = rgbHex(194, 104, 4);
        m_danger = rgbHex(220, 38, 38);
    } else if (effective == "cosmo") {
        m_isDark = false;
        m_bg = rgbHex(248, 250, 252);
        m_surface = rgbHex(255, 255, 255);
        m_surfaceAlt = rgbHex(241, 245, 249);
        m_surfaceHover = rgbHex(226, 232, 240);
        m_surfaceActive = rgbHex(203, 213, 225);
        m_text = rgbHex(15, 23, 42);
        m_textMuted = rgbHex(71, 85, 105);
        m_textFaint = rgbHex(100, 116, 139);
        m_border = rgbHex(226, 232, 240);
        m_borderStrong = rgbHex(203, 213, 225);
        m_divider = rgbHex(241, 245, 249);
        m_inputBg = rgbHex(255, 255, 255);
        m_inputBorder = rgbHex(203, 213, 225);
        m_accent = rgbHex(37, 99, 235);
        m_secondary = rgbHex(71, 85, 105);
        m_success = rgbHex(22, 163, 74);
        m_info = rgbHex(8, 145, 178);
        m_warning = rgbHex(217, 79, 10);
        m_danger = rgbHex(225, 29, 72);
    } else if (effective == "minty") {
        m_isDark = false;
        m_bg = rgbHex(242, 251, 249);
        m_surface = rgbHex(255, 255, 255);
        m_surfaceAlt = rgbHex(230, 246, 242);
        m_surfaceHover = rgbHex(213, 239, 233);
        m_surfaceActive = rgbHex(191, 229, 220);
        m_text = rgbHex(19, 42, 38);
        m_textMuted = rgbHex(73, 106, 99);
        m_textFaint = rgbHex(104, 138, 131);
        m_border = rgbHex(205, 229, 223);
        m_borderStrong = rgbHex(173, 207, 199);
        m_divider = rgbHex(227, 242, 238);
        m_inputBg = rgbHex(255, 255, 255);
        m_inputBorder = rgbHex(194, 223, 216);
        m_accent = rgbHex(13, 148, 136);
        m_secondary = rgbHex(244, 63, 94);
        m_success = rgbHex(22, 163, 74);
        m_info = rgbHex(2, 132, 199);
        m_warning = rgbHex(194, 118, 6);
        m_danger = rgbHex(220, 38, 38);
    } else if (effective == "darkly") {
        m_isDark = true;
        m_bg = rgbHex(15, 23, 42);
        m_surface = rgbHex(30, 41, 59);
        m_surfaceAlt = rgbHex(39, 53, 73);
        m_surfaceHover = rgbHex(51, 65, 85);
        m_surfaceActive = rgbHex(71, 85, 105);
        m_text = rgbHex(248, 250, 252);
        m_textMuted = rgbHex(148, 163, 184);
        m_textFaint = rgbHex(100, 116, 139);
        m_border = rgbHex(51, 65, 85);
        m_borderStrong = rgbHex(71, 85, 105);
        m_divider = rgbHex(41, 53, 72);
        m_inputBg = rgbHex(22, 32, 50);
        m_inputBorder = rgbHex(51, 65, 85);
        m_accent = rgbHex(59, 130, 246);
        m_secondary = rgbHex(100, 116, 139);
        m_success = rgbHex(16, 185, 129);
        m_info = rgbHex(6, 182, 212);
        m_warning = rgbHex(245, 158, 11);
        m_danger = rgbHex(244, 63, 94);
    } else if (effective == "cyborg") {
        m_isDark = true;
        m_bg = rgbHex(9, 9, 11);
        m_surface = rgbHex(20, 20, 24);
        m_surfaceAlt = rgbHex(31, 31, 38);
        m_surfaceHover = rgbHex(39, 39, 48);
        m_surfaceActive = rgbHex(50, 50, 62);
        m_text = rgbHex(250, 250, 250);
        m_textMuted = rgbHex(161, 161, 170);
        m_textFaint = rgbHex(113, 113, 122);
        m_border = rgbHex(39, 39, 42);
        m_borderStrong = rgbHex(63, 63, 70);
        m_divider = rgbHex(31, 31, 35);
        m_inputBg = rgbHex(18, 18, 22);
        m_inputBorder = rgbHex(46, 46, 54);
        m_accent = rgbHex(6, 182, 212);
        m_secondary = rgbHex(113, 113, 122);
        m_success = rgbHex(34, 197, 94);
        m_info = rgbHex(139, 92, 246);
        m_warning = rgbHex(234, 179, 8);
        m_danger = rgbHex(244, 63, 94);
    } else if (effective == "dracula") {
        m_isDark = true;
        m_bg = rgbHex(40, 42, 54);
        m_surface = rgbHex(48, 51, 66);
        m_surfaceAlt = rgbHex(58, 61, 78);
        m_surfaceHover = rgbHex(68, 71, 90);
        m_surfaceActive = rgbHex(80, 84, 108);
        m_text = rgbHex(248, 248, 242);
        m_textMuted = rgbHex(189, 195, 214);
        m_textFaint = rgbHex(130, 144, 184);
        m_border = rgbHex(68, 71, 90);
        m_borderStrong = rgbHex(98, 114, 164);
        m_divider = rgbHex(56, 59, 76);
        m_inputBg = rgbHex(36, 38, 49);
        m_inputBorder = rgbHex(68, 71, 90);
        m_accent = rgbHex(189, 147, 249);
        m_secondary = rgbHex(98, 114, 164);
        m_success = rgbHex(80, 250, 123);
        m_info = rgbHex(139, 233, 253);
        m_warning = rgbHex(255, 184, 108);
        m_danger = rgbHex(255, 85, 85);
    } else if (effective == "obsidian-paper") {
        m_isDark = true;
        m_bg = rgbHex(22, 24, 29);
        m_surface = rgbHex(31, 34, 41);
        m_surfaceAlt = rgbHex(40, 44, 54);
        m_surfaceHover = rgbHex(49, 54, 66);
        m_surfaceActive = rgbHex(60, 66, 82);
        m_text = rgbHex(242, 244, 248);
        m_textMuted = rgbHex(156, 165, 180);
        m_textFaint = rgbHex(112, 122, 140);
        m_border = rgbHex(54, 59, 72);
        m_borderStrong = rgbHex(78, 86, 104);
        m_divider = rgbHex(44, 48, 58);
        m_inputBg = rgbHex(26, 29, 35);
        m_inputBorder = rgbHex(58, 64, 78);
        m_accent = rgbHex(59, 130, 246);
        m_secondary = rgbHex(107, 114, 128);
        m_success = rgbHex(34, 197, 94);
        m_info = rgbHex(56, 189, 248);
        m_warning = rgbHex(245, 158, 11);
        m_danger = rgbHex(239, 68, 68);
    } else {
        // fluent-dark (default)
        m_isDark = true;
        m_bg = rgbHex(28, 28, 28);
        m_surface = rgbHex(39, 39, 39);
        m_surfaceAlt = rgbHex(50, 50, 50);
        m_surfaceHover = rgbHex(56, 56, 56);
        m_surfaceActive = rgbHex(66, 66, 66);
        m_text = rgbHex(245, 245, 245);
        m_textMuted = rgbHex(163, 163, 163);
        m_textFaint = rgbHex(118, 124, 136);
        m_border = rgbHex(61, 61, 61);
        m_borderStrong = rgbHex(82, 82, 82);
        m_divider = rgbHex(51, 51, 51);
        m_inputBg = rgbHex(36, 36, 36);
        m_inputBorder = rgbHex(69, 69, 69);
        m_accent = rgbHex(76, 194, 255);
        m_secondary = rgbHex(100, 116, 139);
        m_success = rgbHex(34, 197, 94);
        m_info = rgbHex(56, 189, 248);
        m_warning = rgbHex(245, 158, 11);
        m_danger = rgbHex(239, 68, 68);
    }

    if (m_preset == "system" && !m_portalAccent.isEmpty())
        m_accent = m_portalAccent;

    // Fluent card surfaces & ModernRust derived role helpers (role_hover, role_active, role_subtle_bg)
    m_card = m_surface;
    m_cardSelected = blendHex(m_surface, m_accent, m_isDark ? 0.14 : 0.08);
    m_disabledBg = m_surfaceAlt;
    m_disabledText = m_textFaint;

    m_accentHover = adjustBrightness(m_accent, m_isDark ? 0.14 : -0.10);
    m_accentActive = adjustBrightness(m_accent, m_isDark ? -0.08 : -0.20);
    m_accentBg = blendHex(m_surface, m_accent, m_isDark ? 0.18 : 0.12);
    m_accentBorder = blendHex(m_surface, m_accent, m_isDark ? 0.45 : 0.36);

    m_infoBg = blendHex(m_surface, m_info, m_isDark ? 0.18 : 0.12);
    m_infoBorder = blendHex(m_surface, m_info, m_isDark ? 0.42 : 0.34);

    m_successBg = blendHex(m_surface, m_success, m_isDark ? 0.18 : 0.12);
    m_successBorder = blendHex(m_surface, m_success, m_isDark ? 0.42 : 0.35);

    m_warningBg = blendHex(m_surface, m_warning, m_isDark ? 0.18 : 0.12);
    m_warningBorder = blendHex(m_surface, m_warning, m_isDark ? 0.42 : 0.36);

    m_dangerBg = blendHex(m_surface, m_danger, m_isDark ? 0.18 : 0.10);
    m_dangerHover = blendHex(m_surface, m_danger, m_isDark ? 0.30 : 0.18);
    m_dangerBorder = blendHex(m_surface, m_danger, m_isDark ? 0.48 : 0.38);

    m_dangerSolid = m_danger;
    m_dangerSolidHover = adjustBrightness(m_danger, m_isDark ? 0.12 : -0.12);
    m_dangerSolidForeground = QStringLiteral("#ffffff");

    m_scrim = m_isDark ? QStringLiteral("#a8080a10") : QStringLiteral("#5c0f172a");
}

QString Theme::accentForeground() const {
    // Matches ModernRust's contrast_text(bg) perceived luminance threshold
    const QColor c(m_accent);
    if (!c.isValid())
        return QStringLiteral("#ffffff");
    const double lum = 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue();
    return lum > 152.0 ? QStringLiteral("#0f172a") : QStringLiteral("#ffffff");
}
