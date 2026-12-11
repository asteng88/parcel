// Theme watching and token resolution follow Omarchy UI (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace {

struct TomlTable {
    // section ("" for root) -> key -> raw trimmed value (quotes stripped if quoted)
    QHash<QString, QHash<QString, QString>> sections;

    QString value(const QString &section, const QString &key) const {
        return sections.value(section).value(key);
    }

    bool contains(const QString &section, const QString &key) const {
        return sections.value(section).contains(key);
    }
};

QString stripInlineComment(const QString &line) {
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar ch = line.at(i);
        if (ch == '\'' && !inDouble) {
            inSingle = !inSingle;
        } else if (ch == '"' && !inSingle) {
            inDouble = !inDouble;
        } else if (ch == '#' && !inSingle && !inDouble) {
            return line.left(i);
        }
    }
    return line;
}

QString unquote(QString v) {
    v = v.trimmed();
    if (v.size() >= 2 && ((v.startsWith('"') && v.endsWith('"')) || (v.startsWith('\'') && v.endsWith('\''))))
        return v.mid(1, v.size() - 2);
    return v;
}

TomlTable parseSimpleToml(const QString &path) {
    TomlTable table;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return table;

    QString section;
    const QString text = QString::fromUtf8(file.readAll());
    const QStringList lines = text.split('\n');
    for (const QString &rawLine : lines) {
        const QString line = stripInlineComment(rawLine).trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith('[') && line.endsWith(']')) {
            section = line.mid(1, line.size() - 2).trimmed();
            continue;
        }
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString val = unquote(line.mid(eq + 1));
        if (!key.isEmpty())
            table.sections[section].insert(key, val);
    }
    return table;
}

void mergeToml(TomlTable &base, const TomlTable &overlay) {
    for (auto secIt = overlay.sections.cbegin(); secIt != overlay.sections.cend(); ++secIt) {
        auto &dest = base.sections[secIt.key()];
        for (auto kvIt = secIt.value().cbegin(); kvIt != secIt.value().cend(); ++kvIt)
            dest.insert(kvIt.key(), kvIt.value());
    }
}

QColor parseSingleColorLiteral(const QString &raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return {};
    if (s.compare(QLatin1String("transparent"), Qt::CaseInsensitive) == 0)
        return QColor(0, 0, 0, 0);

    // #rrggbbaa (CSS/Hyprland order: RGBA, whereas QColor(QString) interprets #aarrggbb)
    static const QRegularExpression hex8(QStringLiteral("^#([0-9a-fA-F]{8})$"));
    if (const auto m = hex8.match(s); m.hasMatch()) {
        const QString h = m.captured(1);
        return QColor(h.mid(0, 2).toInt(nullptr, 16),
                      h.mid(2, 2).toInt(nullptr, 16),
                      h.mid(4, 2).toInt(nullptr, 16),
                      h.mid(6, 2).toInt(nullptr, 16));
    }

    // #rrggbb or #rgb
    static const QRegularExpression hex63(QStringLiteral("^#([0-9a-fA-F]{6}|[0-9a-fA-F]{3})$"));
    if (hex63.match(s).hasMatch())
        return QColor(s);

    // rgba(rrggbbaa)
    static const QRegularExpression rgbaHex(QStringLiteral("^rgba\\(([0-9a-fA-F]{8})\\)$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rgbaHex.match(s); m.hasMatch()) {
        const QString h = m.captured(1);
        return QColor(h.mid(0, 2).toInt(nullptr, 16),
                      h.mid(2, 2).toInt(nullptr, 16),
                      h.mid(4, 2).toInt(nullptr, 16),
                      h.mid(6, 2).toInt(nullptr, 16));
    }

    // rgb(rrggbb)
    static const QRegularExpression rgbHex(QStringLiteral("^rgb\\(([0-9a-fA-F]{6})\\)$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rgbHex.match(s); m.hasMatch())
        return QColor(QStringLiteral("#") + m.captured(1));

    // rgba(r, g, b, a)
    static const QRegularExpression rgbaDec(QStringLiteral("^rgba\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*([0-9.]+)\\s*\\)$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rgbaDec.match(s); m.hasMatch()) {
        const double a = qBound(0.0, m.captured(4).toDouble(), 1.0);
        return QColor(qBound(0, m.captured(1).toInt(), 255),
                      qBound(0, m.captured(2).toInt(), 255),
                      qBound(0, m.captured(3).toInt(), 255),
                      qRound(a * 255.0));
    }

    // rgb(r, g, b)
    static const QRegularExpression rgbDec(QStringLiteral("^rgb\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*\\)$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rgbDec.match(s); m.hasMatch()) {
        return QColor(qBound(0, m.captured(1).toInt(), 255),
                      qBound(0, m.captured(2).toInt(), 255),
                      qBound(0, m.captured(3).toInt(), 255));
    }

    // 0xaarrggbb
    static const QRegularExpression argbHex(QStringLiteral("^0x([0-9a-fA-F]{8})$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = argbHex.match(s); m.hasMatch()) {
        const QString h = m.captured(1);
        return QColor(h.mid(2, 2).toInt(nullptr, 16),
                      h.mid(4, 2).toInt(nullptr, 16),
                      h.mid(6, 2).toInt(nullptr, 16),
                      h.mid(0, 2).toInt(nullptr, 16));
    }

    return {};
}

QColor applyAlphaMultiplier(QColor c, double alpha) {
    if (!c.isValid())
        return c;
    c.setAlphaF(qBound(0.0, c.alphaF() * alpha, 1.0));
    return c;
}

QColor mixColors(const QColor &a, const QColor &b, double t) {
    const double u = qBound(0.0, t, 1.0);
    return QColor(
        qRound(a.red() + (b.red() - a.red()) * u),
        qRound(a.green() + (b.green() - a.green()) * u),
        qRound(a.blue() + (b.blue() - a.blue()) * u),
        qRound(a.alpha() + (b.alpha() - a.alpha()) * u)
    );
}

int parseBorderWidth(const QString &raw, int fallback) {
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return fallback;
    bool ok = false;
    const int direct = s.toInt(&ok);
    if (ok)
        return qMax(0, direct);
    const QStringList parts = s.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return fallback;
    int maxW = 0;
    for (const QString &p : parts) {
        bool pOk = false;
        const int v = p.toInt(&pOk);
        if (pOk)
            maxW = qMax(maxW, qMax(0, v));
    }
    return maxW;
}

double parseDoubleOr(const QString &raw, double fallback) {
    bool ok = false;
    const double v = raw.trimmed().toDouble(&ok);
    return ok ? v : fallback;
}

int parseIntOr(const QString &raw, int fallback) {
    bool ok = false;
    const int v = raw.trimmed().toInt(&ok);
    return ok ? v : fallback;
}

bool parseBoolOr(const QString &raw, bool fallback) {
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("true") || s == QLatin1String("1"))
        return true;
    if (s == QLatin1String("false") || s == QLatin1String("0"))
        return false;
    return fallback;
}

QColor firstPaletteColor(const QHash<QString, QString> &root, const QStringList &keys, const QColor &fallback) {
    for (const QString &k : keys) {
        if (root.contains(k)) {
            const QColor c = parseSingleColorLiteral(root.value(k));
            if (c.isValid())
                return c;
        }
    }
    return fallback;
}

} // namespace

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_explicitDirectory(!directory.isEmpty()) {
    const QString envThemeDir = qEnvironmentVariable("OMARCHY_UI_THEME_DIR").trimmed();
    if (!m_explicitDirectory && !envThemeDir.isEmpty()) {
        m_directory = envThemeDir;
        m_envThemeDir = true;
    } else if (m_explicitDirectory) {
        m_directory = directory;
    } else {
        m_directory = QDir::homePath() + QStringLiteral("/.local/state/omarchy/current");
        m_userShellPath = QDir::homePath() + QStringLiteral("/.config/omarchy/shell.toml");
    }

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Optional deterministic overrides from Omarchy UI spec/tokens.md
    if (qEnvironmentVariableIsSet("OMARCHY_UI_ROUNDING")) {
        bool ok = false;
        const int r = qEnvironmentVariable("OMARCHY_UI_ROUNDING").trimmed().toInt(&ok);
        if (ok && r >= 0) {
            m_radius = r;
            m_roundingOverridden = true;
        }
    }
    if (qEnvironmentVariableIsSet("OMARCHY_UI_REDUCE_MOTION")) {
        m_reduceMotion = parseBoolOr(qEnvironmentVariable("OMARCHY_UI_REDUCE_MOTION"), false);
        m_reduceMotionOverridden = true;
    }

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : (!m_explicitDirectory && !m_envThemeDir && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
                  ? QStandardPaths::findExecutable(QStringLiteral("hyprctl")) : QString();

    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        if (m_roundingOverridden)
            return;
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value(QStringLiteral("int"));
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });

    m_motionTimeout.setSingleShot(true);
    m_motionTimeout.setInterval(500);
    connect(&m_motionTimeout, &QTimer::timeout, &m_motionProcess, &QProcess::kill);
    connect(&m_motionProcess, &QProcess::errorOccurred, this, [this] { m_motionTimeout.stop(); });
    connect(&m_motionProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_motionTimeout.stop();
        if (m_reduceMotionOverridden)
            return;
        const auto value = QJsonDocument::fromJson(m_motionProcess.readAllStandardOutput()).object().value(QStringLiteral("int"));
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble())
            return;
        const bool reduced = (value.toInt() == 0);
        if (reduced != m_reduceMotion) {
            m_reduceMotion = reduced;
            emit changed();
        }
    });

    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, [this] {
        refreshRounding();
        if (!m_explicitDirectory)
            refreshReduceMotion();
    });
    if (!m_hyprctl.isEmpty() && !m_roundingOverridden)
        m_roundingPoll.start();

    reload();
}

Theme::~Theme() {
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
    if (m_motionProcess.state() != QProcess::NotRunning) {
        m_motionProcess.kill();
        m_motionProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_roundingOverridden || m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("decoration:rounding")});
    m_roundingTimeout.start();
}

void Theme::refreshReduceMotion() {
    if (m_reduceMotionOverridden || m_hyprctl.isEmpty() || m_motionProcess.state() != QProcess::NotRunning)
        return;
    m_motionProcess.start(m_hyprctl, {QStringLiteral("-j"), QStringLiteral("getoption"), QStringLiteral("animations:enabled")});
    m_motionTimeout.start();
}

void Theme::resolveFontFamily() {
    const QString envFamily = qEnvironmentVariable("OMARCHY_UI_FONT_FAMILY").trimmed();
    if (!envFamily.isEmpty()) {
        m_fontFamily = envFamily;
        return;
    }
    const QString fcMatch = QStandardPaths::findExecutable(QStringLiteral("fc-match"));
    if (!fcMatch.isEmpty()) {
        QProcess proc;
        proc.start(fcMatch, {QStringLiteral("-f"), QStringLiteral("%{family[0]}"), QStringLiteral("monospace")});
        if (proc.waitForFinished(300) && proc.exitCode() == 0) {
            const QString resolved = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            if (!resolved.isEmpty()) {
                m_fontFamily = resolved;
                return;
            }
        }
    }
    m_fontFamily = QStringLiteral("monospace");
}

QString Theme::resolveThemeDir() const {
    if (m_envThemeDir)
        return m_directory;

    const QString primary = m_directory + QStringLiteral("/theme");
    if (QFileInfo::exists(primary + QStringLiteral("/colors.toml")) || QFileInfo::exists(primary))
        return primary;

    // Compatibility fallback for Omarchy 2/3 setups storing current/theme under ~/.config/omarchy/
    if (!m_explicitDirectory) {
        const QString legacy = QDir::homePath() + QStringLiteral("/.config/omarchy/current/theme");
        if (QFileInfo::exists(legacy + QStringLiteral("/colors.toml")))
            return legacy;
    }

    return primary;
}

QString Theme::readAccent(const QString &path) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QRegularExpression expression(R"re(^\s*accent\s*=\s*["'](#[0-9a-fA-F]{6})["'])re",
                                            QRegularExpression::MultilineOption);
        const auto match = expression.match(QString::fromUtf8(file.readAll()));
        if (match.hasMatch())
            return match.captured(1);
    }
    return QStringLiteral("#FFD60A");
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? QStringLiteral("black") : QStringLiteral("white");
}

int Theme::space(int px) const {
    return qMax(1, qRound(px * m_spacingScale));
}

QColor Theme::withAlpha(const QColor &color, double alpha) const {
    return applyAlphaMultiplier(color, alpha);
}

QColor Theme::mix(const QColor &a, const QColor &b, double t) const {
    return mixColors(a, b, t);
}

void Theme::reload() {
    refreshRounding();
    if (!m_explicitDirectory)
        refreshReduceMotion();

    // Re-arm file watchers (a theme switch swaps the theme directory/symlink).
    const auto oldPaths = m_watcher.files() + m_watcher.directories();
    if (!oldPaths.isEmpty())
        m_watcher.removePaths(oldPaths);

    const QString themeDir = resolveThemeDir();
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != QLatin1String("/"))
        ancestor = QFileInfo(ancestor).absolutePath();

    QStringList candidates{
        ancestor,
        QFileInfo(ancestor).absolutePath(),
        m_directory,
        themeDir,
        themeDir + QStringLiteral("/colors.toml"),
        themeDir + QStringLiteral("/shell.toml")
    };
    if (!m_userShellPath.isEmpty()) {
        candidates << QFileInfo(m_userShellPath).absolutePath() << m_userShellPath;
        candidates << (QDir::homePath() + QStringLiteral("/.config/fontconfig"));
        candidates << (QDir::homePath() + QStringLiteral("/.config/fontconfig/fonts.conf"));
    }
    if (!m_explicitDirectory && !m_envThemeDir) {
        const QString legacyBase = QDir::homePath() + QStringLiteral("/.config/omarchy/current");
        candidates << legacyBase << (legacyBase + QStringLiteral("/theme"))
                   << (legacyBase + QStringLiteral("/theme/colors.toml"));
    }
    candidates.removeDuplicates();
    for (const auto &path : candidates) {
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);
    }

    // 1. Parse colors.toml (Omarchy palette)
    const QString colorsPath = themeDir + QStringLiteral("/colors.toml");
    const bool hasColorsFile = QFileInfo::exists(colorsPath);
    const TomlTable colorsTable = parseSimpleToml(colorsPath);
    const auto &c = colorsTable.sections.value(QString());

    const QString nextMode = c.value(QStringLiteral("mode")).toLower() == QLatin1String("light")
        ? QStringLiteral("light")
        : (QFileInfo::exists(themeDir + QStringLiteral("/light.mode")) ? QStringLiteral("light") : QStringLiteral("dark"));
    const bool light = (nextMode == QLatin1String("light"));

    // Defaults from Omarchy UI spec/tokens.md (keeping #FFD60A accent fallback when no theme exists).
    const QColor defaultBg(QStringLiteral("#101315"));
    const QColor defaultFg(QStringLiteral("#cacccc"));
    const QColor defaultAccent(QStringLiteral("#FFD60A"));
    const QColor defaultUrgent(QStringLiteral("#a55555"));
    const QColor defaultSuccess(QStringLiteral("#7f9f6f"));
    const QColor defaultWarning(QStringLiteral("#c0a060"));
    const QColor defaultMuted(QStringLiteral("#707880"));

    const QColor bg = firstPaletteColor(c, {QStringLiteral("background"), QStringLiteral("bg"), QStringLiteral("color0")}, defaultBg);
    const QColor fg = firstPaletteColor(c, {QStringLiteral("foreground"), QStringLiteral("fg"), QStringLiteral("color7")}, defaultFg);
    const QColor accentCol = firstPaletteColor(
        c,
        hasColorsFile ? QStringList{QStringLiteral("accent"), QStringLiteral("color4")} : QStringList{QStringLiteral("accent")},
        defaultAccent);
    const QString nextAccent = (hasColorsFile && c.contains(QStringLiteral("accent")))
        ? c.value(QStringLiteral("accent"))
        : (hasColorsFile && c.contains(QStringLiteral("color4")) ? c.value(QStringLiteral("color4")) : QStringLiteral("#FFD60A"));

    const QColor urgentCol = firstPaletteColor(c, {QStringLiteral("red"), QStringLiteral("color1")}, defaultUrgent);
    const QColor successCol = firstPaletteColor(c, {QStringLiteral("green"), QStringLiteral("color2")}, defaultSuccess);
    const QColor warningCol = firstPaletteColor(c, {QStringLiteral("yellow"), QStringLiteral("color3")}, defaultWarning);
    const QColor mutedCol = firstPaletteColor(c, {QStringLiteral("muted"), QStringLiteral("color8")}, hasColorsFile ? fg : defaultMuted);
    const QColor darkBgCol = firstPaletteColor(
        c,
        {QStringLiteral("dark_background"), QStringLiteral("dark_bg"), QStringLiteral("darker_background"), QStringLiteral("darker_bg")},
        light ? mixColors(bg, fg, 0.05) : bg.darker(118));
    const QColor selCol = firstPaletteColor(c, {QStringLiteral("selection"), QStringLiteral("selection_background")}, applyAlphaMultiplier(fg, 0.20));

    // Semantic roles per spec/tokens.md, with a gentle WCAG contrast floor so
    // secondary/muted text stays legible even on themes whose base03/base04 stops
    // sit very close to background (e.g. Everforest, Catppuccin Latte).
    auto relLum = [](const QColor &col) {
        auto lin = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * lin(col.redF()) + 0.7152 * lin(col.greenF()) + 0.0722 * lin(col.blueF());
    };
    auto contrast = [&](const QColor &a, const QColor &b) {
        const double l1 = relLum(a), l2 = relLum(b);
        return (qMax(l1, l2) + 0.05) / (qMin(l1, l2) + 0.05);
    };
    auto ensureLegible = [&](QColor candidate, double minRatio) {
        if (contrast(candidate, bg) >= minRatio || contrast(fg, bg) <= contrast(candidate, bg))
            return candidate;
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 10; ++i) {
            const double mid = (lo + hi) * 0.5;
            if (contrast(mixColors(candidate, fg, mid), bg) >= minRatio)
                hi = mid;
            else
                lo = mid;
        }
        return mixColors(candidate, fg, hi);
    };

    const QColor fallbackTextDim = light ? mixColors(fg, bg, 1.0 / 3.0) : fg.darker(150);
    const QColor rawTextDim = firstPaletteColor(c, {QStringLiteral("dark_foreground"), QStringLiteral("dark_fg")}, fallbackTextDim);
    const QColor textDimCol = ensureLegible(rawTextDim, 4.2);
    const QColor fallbackTextFaint = light ? mixColors(fg, bg, 0.5) : fg.darker(200);
    const QColor rawTextFaint = firstPaletteColor(c, {QStringLiteral("muted"), QStringLiteral("color8")}, fallbackTextFaint);
    const QColor textFaintCol = ensureLegible(rawTextFaint, 3.0);
    const QColor trackCol = applyAlphaMultiplier(fg, 0.12);

    // 2. Parse shell.toml (theme + optional user override ~/.config/omarchy/shell.toml)
    TomlTable shell = parseSimpleToml(themeDir + QStringLiteral("/shell.toml"));
    if (!m_userShellPath.isEmpty() && QFileInfo::exists(m_userShellPath))
        mergeToml(shell, parseSimpleToml(m_userShellPath));

    auto resolveShellColor = [&](const QString &rawToken, const QColor &fallback, int depth = 0) -> QColor {
        auto impl = [&](auto &&self, const QString &tok, const QColor &fb, int d) -> QColor {
            if (d > 4)
                return fb;
            const QString s = tok.trimmed();
            if (s.isEmpty())
                return fb;
            const QString lower = s.toLower();
            if (lower == QLatin1String("foreground") || lower == QLatin1String("text"))
                return fg;
            if (lower == QLatin1String("background"))
                return bg;
            if (lower == QLatin1String("accent"))
                return accentCol;
            if (lower == QLatin1String("urgent") || lower == QLatin1String("red"))
                return urgentCol;
            if (lower == QLatin1String("muted"))
                return mutedCol;
            if (lower == QLatin1String("transparent"))
                return QColor(0, 0, 0, 0);
            if (lower == QLatin1String("hyprland.active-border")) {
                const QString ref = shell.value(QStringLiteral("hyprland"), QStringLiteral("active-border"));
                return ref.isEmpty() ? accentCol : self(self, ref, accentCol, d + 1);
            }
            if (lower == QLatin1String("hyprland.active-border-foreground")) {
                const QString ref = shell.value(QStringLiteral("hyprland"), QStringLiteral("active-border-foreground"));
                return ref.isEmpty() ? fg : self(self, ref, fg, d + 1);
            }
            // Literal or gradient (first color stop)
            const QColor direct = parseSingleColorLiteral(s);
            if (direct.isValid())
                return direct;
            const QStringList parts = s.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            for (const QString &part : parts) {
                if (part.endsWith(QLatin1String("deg"), Qt::CaseInsensitive))
                    continue;
                const QColor stop = parseSingleColorLiteral(part);
                if (stop.isValid())
                    return stop;
            }
            return fb;
        };
        return impl(impl, rawToken, fallback, depth);
    };

    // Controls section (accepts legacy [style] as fallback)
    auto ctrlVal = [&](const QString &key) -> QString {
        if (shell.contains(QStringLiteral("controls"), key))
            return shell.value(QStringLiteral("controls"), key);
        return shell.value(QStringLiteral("style"), key);
    };

    const QColor normBase = resolveShellColor(ctrlVal(QStringLiteral("normal-color")), fg);
    const double normFillA = parseDoubleOr(ctrlVal(QStringLiteral("normal-fill-alpha")), 0.04);
    const QColor normBorderBase = resolveShellColor(ctrlVal(QStringLiteral("normal-border")), fg);
    const double normBorderA = parseDoubleOr(ctrlVal(QStringLiteral("normal-border-alpha")), 0.40);
    const int normBorderW = parseBorderWidth(ctrlVal(QStringLiteral("normal-border-width")), 1);

    const QColor hoverBase = resolveShellColor(ctrlVal(QStringLiteral("hover-cursor-color")), fg);
    const double hoverFillA = parseDoubleOr(ctrlVal(QStringLiteral("hover-cursor-fill-alpha")), 0.08);
    const QColor hoverBorderBase = resolveShellColor(ctrlVal(QStringLiteral("hover-cursor-border")), fg);
    const double hoverBorderA = parseDoubleOr(ctrlVal(QStringLiteral("hover-cursor-border-alpha")), 0.25);
    const int hoverBorderW = parseBorderWidth(ctrlVal(QStringLiteral("hover-cursor-border-width")), 1);

    const QColor focusBase = resolveShellColor(ctrlVal(QStringLiteral("focus-color")), hoverBase);
    const double focusFillA = parseDoubleOr(ctrlVal(QStringLiteral("focus-fill-alpha")), hoverFillA);
    const QColor focusBorderBase = resolveShellColor(ctrlVal(QStringLiteral("focus-border")), hoverBorderBase);
    const double focusBorderA = parseDoubleOr(ctrlVal(QStringLiteral("focus-border-alpha")), hoverBorderA);
    const int focusBorderW = parseBorderWidth(ctrlVal(QStringLiteral("focus-border-width")), hoverBorderW);

    const QColor selBase = resolveShellColor(ctrlVal(QStringLiteral("selected-color")), fg);
    const double selFillA = parseDoubleOr(ctrlVal(QStringLiteral("selected-fill-alpha")), 0.18);
    const QColor selBorderBase = resolveShellColor(ctrlVal(QStringLiteral("selected-border")), fg);
    const double selBorderA = parseDoubleOr(ctrlVal(QStringLiteral("selected-border-alpha")), 1.0);
    const int selBorderW = parseBorderWidth(ctrlVal(QStringLiteral("selected-border-width")), 0);

    const QColor pressedBase = resolveShellColor(ctrlVal(QStringLiteral("pressed-color")), hoverBase);
    const double pressedFillA = parseDoubleOr(ctrlVal(QStringLiteral("pressed-fill-alpha")), 0.22);

    const QColor selectionBase = resolveShellColor(ctrlVal(QStringLiteral("selection-color")), fg);
    const double selectionFillA = parseDoubleOr(ctrlVal(QStringLiteral("selection-fill-alpha")), 0.35);

    // Surfaces
    const QColor popBgBase = resolveShellColor(shell.value(QStringLiteral("popups"), QStringLiteral("background")), bg);
    const double popBgA = parseDoubleOr(shell.value(QStringLiteral("popups"), QStringLiteral("background-alpha")), 1.0);
    const QColor popBorderBase = resolveShellColor(shell.value(QStringLiteral("popups"), QStringLiteral("border")), accentCol);
    const double popBorderA = parseDoubleOr(shell.value(QStringLiteral("popups"), QStringLiteral("border-alpha")), 1.0);

    const QColor tipBgBase = resolveShellColor(shell.value(QStringLiteral("tooltip"), QStringLiteral("background")), bg);
    const double tipBgA = parseDoubleOr(shell.value(QStringLiteral("tooltip"), QStringLiteral("background-alpha")), 0.97);
    const QColor tipBorderBase = resolveShellColor(shell.value(QStringLiteral("tooltip"), QStringLiteral("border")), fg);
    const double tipBorderA = parseDoubleOr(shell.value(QStringLiteral("tooltip"), QStringLiteral("border-alpha")), 1.0);

    const QColor scrimBase = resolveShellColor(shell.value(QStringLiteral("menu"), QStringLiteral("scrim")), bg);
    const double scrimA = parseDoubleOr(shell.value(QStringLiteral("menu"), QStringLiteral("scrim-alpha")), 0.50);
    const QColor menuSelBgBase = resolveShellColor(shell.value(QStringLiteral("menu"), QStringLiteral("selected-background")), fg);
    const double menuSelBgA = parseDoubleOr(shell.value(QStringLiteral("menu"), QStringLiteral("selected-background-alpha")), 0.08);
    const QColor menuSelBorderBase = resolveShellColor(shell.value(QStringLiteral("menu"), QStringLiteral("selected-border")), fg);
    const double menuSelBorderA = parseDoubleOr(shell.value(QStringLiteral("menu"), QStringLiteral("selected-border-alpha")), 0.25);
    const QColor menuSelText = resolveShellColor(shell.value(QStringLiteral("menu"), QStringLiteral("selected-text")), accentCol);

    // Typography & spacing
    const int baseSize = qMax(8, parseIntOr(shell.value(QStringLiteral("font"), QStringLiteral("base-size")), 12));
    auto fontToken = [&](const QString &key, double mult) -> int {
        const QString pinned = shell.value(QStringLiteral("font"), key);
        if (!pinned.isEmpty())
            return qMax(1, parseIntOr(pinned, qMax(1, qRound(baseSize * mult))));
        return qMax(1, qRound(baseSize * mult));
    };

    const double rawSpacingScale = parseDoubleOr(shell.value(QStringLiteral("spacing"), QStringLiteral("scale")), 1.0);
    const bool scaleWithFont = parseBoolOr(shell.value(QStringLiteral("spacing"), QStringLiteral("scale-with-font")), true);
    const double effectiveScale = qMax(0.5, rawSpacingScale * (scaleWithFont ? (static_cast<double>(baseSize) / 12.0) : 1.0));

    resolveFontFamily();

    // Assign and notify
    m_mode = nextMode;
    m_background = bg;
    m_darkBackground = darkBgCol;
    m_foreground = fg;
    m_accent = nextAccent;
    m_urgent = urgentCol;
    m_success = successCol;
    m_warning = warningCol;
    m_muted = mutedCol;
    m_selection = selCol;

    m_textDim = textDimCol;
    m_textFaint = textFaintCol;
    m_track = trackCol;
    m_scrim = applyAlphaMultiplier(scrimBase, scrimA);

    m_normalFill = applyAlphaMultiplier(normBase, normFillA);
    m_normalBorder = applyAlphaMultiplier(normBorderBase, normBorderA);
    m_normalBorderWidth = normBorderW;
    m_hoverFill = applyAlphaMultiplier(hoverBase, hoverFillA);
    m_hoverBorder = applyAlphaMultiplier(hoverBorderBase, hoverBorderA);
    m_hoverBorderWidth = hoverBorderW;
    m_focusFill = applyAlphaMultiplier(focusBase, focusFillA);
    m_focusBorder = applyAlphaMultiplier(focusBorderBase, focusBorderA);
    m_focusBorderWidth = focusBorderW;
    m_selectedFill = applyAlphaMultiplier(selBase, selFillA);
    m_selectedBorder = applyAlphaMultiplier(selBorderBase, selBorderA);
    m_selectedBorderWidth = selBorderW;
    m_selectedText = menuSelText;
    m_pressedFill = applyAlphaMultiplier(pressedBase, pressedFillA);
    m_selectionFill = applyAlphaMultiplier(selectionBase, selectionFillA);
    m_selectedFillAlpha = selFillA;

    m_popupBackground = applyAlphaMultiplier(popBgBase, popBgA);
    m_popupBorder = applyAlphaMultiplier(popBorderBase, popBorderA);
    m_tooltipBackground = applyAlphaMultiplier(tipBgBase, tipBgA);
    m_tooltipBorder = applyAlphaMultiplier(tipBorderBase, tipBorderA);
    m_menuSelectedBackground = applyAlphaMultiplier(menuSelBgBase, menuSelBgA);
    m_menuSelectedBorder = applyAlphaMultiplier(menuSelBorderBase, menuSelBorderA);

    m_fontBaseSize = baseSize;
    m_fontCaption = fontToken(QStringLiteral("caption"), 0.833);
    m_fontBodySmall = fontToken(QStringLiteral("body-small"), 0.917);
    m_fontBody = fontToken(QStringLiteral("body"), 1.0);
    m_fontSubtitle = fontToken(QStringLiteral("subtitle"), 1.083);
    m_fontTitle = fontToken(QStringLiteral("title"), 1.167);
    m_fontHeading = fontToken(QStringLiteral("heading"), 1.333);
    m_fontDisplay = fontToken(QStringLiteral("display"), 2.0);
    m_spacingScale = effectiveScale;

    emit changed();
}
