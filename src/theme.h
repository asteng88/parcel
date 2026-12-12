#pragma once

#include <QObject>
#include <QStringList>

// ModernRust-inspired Windows 11 Fluent Design & semantic palette system for Parcel on Fedora.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString preset READ preset WRITE setPreset NOTIFY changed)
    Q_PROPERTY(QStringList availablePresets READ availablePresets CONSTANT)
    Q_PROPERTY(bool isDark READ isDark WRITE setDarkMode NOTIFY changed)

    // Surfaces & elevation
    Q_PROPERTY(QString bg READ bg NOTIFY changed)
    Q_PROPERTY(QString surface READ surface NOTIFY changed)
    Q_PROPERTY(QString surfaceAlt READ surfaceAlt NOTIFY changed)
    Q_PROPERTY(QString surfaceHover READ surfaceHover NOTIFY changed)
    Q_PROPERTY(QString surfaceActive READ surfaceActive NOTIFY changed)
    Q_PROPERTY(QString card READ card NOTIFY changed)
    Q_PROPERTY(QString cardSelected READ cardSelected NOTIFY changed)
    Q_PROPERTY(QString inputBg READ inputBg NOTIFY changed)
    Q_PROPERTY(QString inputBorder READ inputBorder NOTIFY changed)

    // Borders & dividers
    Q_PROPERTY(QString border READ border NOTIFY changed)
    Q_PROPERTY(QString borderStrong READ borderStrong NOTIFY changed)
    Q_PROPERTY(QString divider READ divider NOTIFY changed)

    // Typography
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString textMuted READ textMuted NOTIFY changed)
    Q_PROPERTY(QString textFaint READ textFaint NOTIFY changed)
    Q_PROPERTY(QString disabledBg READ disabledBg NOTIFY changed)
    Q_PROPERTY(QString disabledText READ disabledText NOTIFY changed)

    // Semantic roles (ModernRust Role::Primary..Danger)
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentHover READ accentHover NOTIFY changed)
    Q_PROPERTY(QString accentActive READ accentActive NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString accentBg READ accentBg NOTIFY changed)
    Q_PROPERTY(QString accentBorder READ accentBorder NOTIFY changed)
    Q_PROPERTY(QString secondary READ secondary NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(QString infoBg READ infoBg NOTIFY changed)
    Q_PROPERTY(QString infoBorder READ infoBorder NOTIFY changed)
    Q_PROPERTY(QString success READ success NOTIFY changed)
    Q_PROPERTY(QString successBg READ successBg NOTIFY changed)
    Q_PROPERTY(QString successBorder READ successBorder NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QString warningBg READ warningBg NOTIFY changed)
    Q_PROPERTY(QString warningBorder READ warningBorder NOTIFY changed)
    Q_PROPERTY(QString danger READ danger NOTIFY changed)
    Q_PROPERTY(QString dangerBg READ dangerBg NOTIFY changed)
    Q_PROPERTY(QString dangerHover READ dangerHover NOTIFY changed)
    Q_PROPERTY(QString dangerBorder READ dangerBorder NOTIFY changed)
    Q_PROPERTY(QString dangerSolid READ dangerSolid NOTIFY changed)
    Q_PROPERTY(QString dangerSolidHover READ dangerSolidHover NOTIFY changed)
    Q_PROPERTY(QString dangerSolidForeground READ dangerSolidForeground NOTIFY changed)
    Q_PROPERTY(QString scrim READ scrim NOTIFY changed)

    // Fluent geometry tokens
    Q_PROPERTY(int radius READ radius WRITE setRadius NOTIFY changed)
    Q_PROPERTY(int radiusSm READ radiusSm NOTIFY changed)
    Q_PROPERTY(int radiusMd READ radiusMd NOTIFY changed)
    Q_PROPERTY(int radiusLg READ radiusLg NOTIFY changed)

public:
    explicit Theme(QObject *parent = nullptr);
    ~Theme() override = default;

    QString preset() const { return m_preset; }
    QStringList availablePresets() const;
    bool isDark() const { return m_isDark; }

    QString bg() const { return m_bg; }
    QString surface() const { return m_surface; }
    QString surfaceAlt() const { return m_surfaceAlt; }
    QString surfaceHover() const { return m_surfaceHover; }
    QString surfaceActive() const { return m_surfaceActive; }
    QString card() const { return m_card; }
    QString cardSelected() const { return m_cardSelected; }
    QString inputBg() const { return m_inputBg; }
    QString inputBorder() const { return m_inputBorder; }
    QString border() const { return m_border; }
    QString borderStrong() const { return m_borderStrong; }
    QString divider() const { return m_divider; }
    QString text() const { return m_text; }
    QString textMuted() const { return m_textMuted; }
    QString textFaint() const { return m_textFaint; }
    QString disabledBg() const { return m_disabledBg; }
    QString disabledText() const { return m_disabledText; }
    QString accent() const { return m_accent; }
    QString accentHover() const { return m_accentHover; }
    QString accentActive() const { return m_accentActive; }
    QString accentForeground() const;
    QString accentBg() const { return m_accentBg; }
    QString accentBorder() const { return m_accentBorder; }
    QString secondary() const { return m_secondary; }
    QString info() const { return m_info; }
    QString infoBg() const { return m_infoBg; }
    QString infoBorder() const { return m_infoBorder; }
    QString success() const { return m_success; }
    QString successBg() const { return m_successBg; }
    QString successBorder() const { return m_successBorder; }
    QString warning() const { return m_warning; }
    QString warningBg() const { return m_warningBg; }
    QString warningBorder() const { return m_warningBorder; }
    QString danger() const { return m_danger; }
    QString dangerBg() const { return m_dangerBg; }
    QString dangerHover() const { return m_dangerHover; }
    QString dangerBorder() const { return m_dangerBorder; }
    QString dangerSolid() const { return m_dangerSolid; }
    QString dangerSolidHover() const { return m_dangerSolidHover; }
    QString dangerSolidForeground() const { return m_dangerSolidForeground; }
    QString scrim() const { return m_scrim; }

    int radius() const { return m_radius; }
    int radiusSm() const { return m_radius == 0 ? 0 : std::max(4, m_radius - 2); }
    int radiusMd() const { return m_radius; }
    int radiusLg() const { return m_radius == 0 ? 0 : std::min(16, m_radius + 4); }

    Q_INVOKABLE void setPreset(const QString &preset);
    Q_INVOKABLE void setDarkMode(bool dark);
    Q_INVOKABLE void toggleDarkMode();
    Q_INVOKABLE void setRadius(int radius);
    Q_INVOKABLE QString presetDisplayName(const QString &preset) const;
    Q_INVOKABLE QString presetSwatch(const QString &preset) const;
    Q_INVOKABLE QString iconUrl(const QString &name, const QString &fgHex = {}, const QString &accentHex = {}) const;

signals:
    void changed();

private:
    void loadUserConfig();
    void saveUserConfig() const;
    QString configPath() const;
    void applyPalette();
    void readDesktopPortal();

    QString m_preset = QStringLiteral("system");
    QString m_lastDarkPreset = QStringLiteral("fluent-dark");
    QString m_lastLightPreset = QStringLiteral("fluent-light");
    bool m_isDark = true;
    bool m_portalDark = true;
    QString m_portalAccent;
    int m_radius = 8;

    QString m_bg;
    QString m_surface;
    QString m_surfaceAlt;
    QString m_surfaceHover;
    QString m_surfaceActive;
    QString m_card;
    QString m_cardSelected;
    QString m_inputBg;
    QString m_inputBorder;
    QString m_border;
    QString m_borderStrong;
    QString m_divider;
    QString m_text;
    QString m_textMuted;
    QString m_textFaint;
    QString m_disabledBg;
    QString m_disabledText;
    QString m_accent;
    QString m_accentHover;
    QString m_accentActive;
    QString m_accentBg;
    QString m_accentBorder;
    QString m_secondary;
    QString m_info;
    QString m_infoBg;
    QString m_infoBorder;
    QString m_success;
    QString m_successBg;
    QString m_successBorder;
    QString m_warning;
    QString m_warningBg;
    QString m_warningBorder;
    QString m_danger;
    QString m_dangerBg;
    QString m_dangerHover;
    QString m_dangerBorder;
    QString m_dangerSolid;
    QString m_dangerSolidHover;
    QString m_dangerSolidForeground;
    QString m_scrim;
};
