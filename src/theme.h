#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

class Theme : public QObject {
    Q_OBJECT

    // Palette (resolved from colors.toml)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(bool isLight READ isLight NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor darkBackground READ darkBackground NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentColor READ accentColor NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor urgent READ urgent NOTIFY changed)
    Q_PROPERTY(QColor success READ success NOTIFY changed)
    Q_PROPERTY(QColor warning READ warning NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)

    // Semantic roles (derived per Omarchy UI spec/tokens.md)
    Q_PROPERTY(QColor textDim READ textDim NOTIFY changed)
    Q_PROPERTY(QColor textFaint READ textFaint NOTIFY changed)
    Q_PROPERTY(QColor track READ track NOTIFY changed)
    Q_PROPERTY(QColor scrim READ scrim NOTIFY changed)

    // Interactive [controls] state tokens (from shell.toml + user override)
    Q_PROPERTY(QColor normalFill READ normalFill NOTIFY changed)
    Q_PROPERTY(QColor normalBorder READ normalBorder NOTIFY changed)
    Q_PROPERTY(int normalBorderWidth READ normalBorderWidth NOTIFY changed)
    Q_PROPERTY(QColor hoverFill READ hoverFill NOTIFY changed)
    Q_PROPERTY(QColor hoverBorder READ hoverBorder NOTIFY changed)
    Q_PROPERTY(int hoverBorderWidth READ hoverBorderWidth NOTIFY changed)
    Q_PROPERTY(QColor focusFill READ focusFill NOTIFY changed)
    Q_PROPERTY(QColor focusBorder READ focusBorder NOTIFY changed)
    Q_PROPERTY(int focusBorderWidth READ focusBorderWidth NOTIFY changed)
    Q_PROPERTY(QColor selectedFill READ selectedFill NOTIFY changed)
    Q_PROPERTY(QColor selectedBorder READ selectedBorder NOTIFY changed)
    Q_PROPERTY(int selectedBorderWidth READ selectedBorderWidth NOTIFY changed)
    Q_PROPERTY(QColor selectedText READ selectedText NOTIFY changed)
    Q_PROPERTY(QColor pressedFill READ pressedFill NOTIFY changed)
    Q_PROPERTY(QColor selectionFill READ selectionFill NOTIFY changed)
    Q_PROPERTY(double selectedFillAlpha READ selectedFillAlpha NOTIFY changed)

    // Surfaces ([popups], [tooltip], [menu])
    Q_PROPERTY(QColor popupBackground READ popupBackground NOTIFY changed)
    Q_PROPERTY(QColor popupBorder READ popupBorder NOTIFY changed)
    Q_PROPERTY(QColor tooltipBackground READ tooltipBackground NOTIFY changed)
    Q_PROPERTY(QColor tooltipBorder READ tooltipBorder NOTIFY changed)
    Q_PROPERTY(QColor menuSelectedBackground READ menuSelectedBackground NOTIFY changed)
    Q_PROPERTY(QColor menuSelectedBorder READ menuSelectedBorder NOTIFY changed)

    // Typography (fontconfig monospace + [font] base-size)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY changed)
    Q_PROPERTY(int fontBaseSize READ fontBaseSize NOTIFY changed)
    Q_PROPERTY(int fontCaption READ fontCaption NOTIFY changed)
    Q_PROPERTY(int fontBodySmall READ fontBodySmall NOTIFY changed)
    Q_PROPERTY(int fontBody READ fontBody NOTIFY changed)
    Q_PROPERTY(int fontSubtitle READ fontSubtitle NOTIFY changed)
    Q_PROPERTY(int fontTitle READ fontTitle NOTIFY changed)
    Q_PROPERTY(int fontHeading READ fontHeading NOTIFY changed)
    Q_PROPERTY(int fontDisplay READ fontDisplay NOTIFY changed)

    // Geometry, spacing & motion
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int smallRadius READ smallRadius NOTIFY changed)
    Q_PROPERTY(double spacingScale READ spacingScale NOTIFY changed)
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString mode() const { return m_mode; }
    bool isLight() const { return m_mode == QLatin1String("light"); }
    QColor background() const { return m_background; }
    QColor darkBackground() const { return m_darkBackground; }
    QColor foreground() const { return m_foreground; }
    QString accent() const { return m_accent; }
    QColor accentColor() const { return QColor(m_accent); }
    QString accentForeground() const;
    QColor urgent() const { return m_urgent; }
    QColor success() const { return m_success; }
    QColor warning() const { return m_warning; }
    QColor muted() const { return m_muted; }
    QColor selection() const { return m_selection; }

    QColor textDim() const { return m_textDim; }
    QColor textFaint() const { return m_textFaint; }
    QColor track() const { return m_track; }
    QColor scrim() const { return m_scrim; }

    QColor normalFill() const { return m_normalFill; }
    QColor normalBorder() const { return m_normalBorder; }
    int normalBorderWidth() const { return m_normalBorderWidth; }
    QColor hoverFill() const { return m_hoverFill; }
    QColor hoverBorder() const { return m_hoverBorder; }
    int hoverBorderWidth() const { return m_hoverBorderWidth; }
    QColor focusFill() const { return m_focusFill; }
    QColor focusBorder() const { return m_focusBorder; }
    int focusBorderWidth() const { return m_focusBorderWidth; }
    QColor selectedFill() const { return m_selectedFill; }
    QColor selectedBorder() const { return m_selectedBorder; }
    int selectedBorderWidth() const { return m_selectedBorderWidth; }
    QColor selectedText() const { return m_selectedText; }
    QColor pressedFill() const { return m_pressedFill; }
    QColor selectionFill() const { return m_selectionFill; }
    double selectedFillAlpha() const { return m_selectedFillAlpha; }

    QColor popupBackground() const { return m_popupBackground; }
    QColor popupBorder() const { return m_popupBorder; }
    QColor tooltipBackground() const { return m_tooltipBackground; }
    QColor tooltipBorder() const { return m_tooltipBorder; }
    QColor menuSelectedBackground() const { return m_menuSelectedBackground; }
    QColor menuSelectedBorder() const { return m_menuSelectedBorder; }

    QString fontFamily() const { return m_fontFamily; }
    int fontBaseSize() const { return m_fontBaseSize; }
    int fontCaption() const { return m_fontCaption; }
    int fontBodySmall() const { return m_fontBodySmall; }
    int fontBody() const { return m_fontBody; }
    int fontSubtitle() const { return m_fontSubtitle; }
    int fontTitle() const { return m_fontTitle; }
    int fontHeading() const { return m_fontHeading; }
    int fontDisplay() const { return m_fontDisplay; }

    int radius() const { return m_radius; }
    int smallRadius() const { return qMin(4, m_radius); }
    double spacingScale() const { return m_spacingScale; }
    bool reduceMotion() const { return m_reduceMotion; }

    Q_INVOKABLE int space(int px) const;
    Q_INVOKABLE int duration(int ms) const { return m_reduceMotion ? 0 : ms; }
    Q_INVOKABLE QColor withAlpha(const QColor &color, double alpha) const;
    Q_INVOKABLE QColor mix(const QColor &a, const QColor &b, double t) const;

    static QString readAccent(const QString &path);

signals:
    void changed();

private:
    void reload();
    void refreshRounding();
    void refreshReduceMotion();
    void resolveFontFamily();
    QString resolveThemeDir() const;

    QString m_directory;
    bool m_explicitDirectory = false;
    bool m_envThemeDir = false;
    QString m_userShellPath;

    QString m_mode = QStringLiteral("dark");
    QColor m_background = QColor(QStringLiteral("#101315"));
    QColor m_darkBackground = QColor(QStringLiteral("#0b0d0f"));
    QColor m_foreground = QColor(QStringLiteral("#cacccc"));
    QString m_accent = QStringLiteral("#FFD60A");
    QColor m_urgent = QColor(QStringLiteral("#a55555"));
    QColor m_success = QColor(QStringLiteral("#7f9f6f"));
    QColor m_warning = QColor(QStringLiteral("#c0a060"));
    QColor m_muted = QColor(QStringLiteral("#707880"));
    QColor m_selection = QColor(QStringLiteral("#262b30"));

    QColor m_textDim = QColor(QStringLiteral("#878888"));
    QColor m_textFaint = QColor(QStringLiteral("#707880"));
    QColor m_track = QColor(202, 204, 204, 31);
    QColor m_scrim = QColor(16, 19, 21, 140);

    QColor m_normalFill;
    QColor m_normalBorder;
    int m_normalBorderWidth = 1;
    QColor m_hoverFill;
    QColor m_hoverBorder;
    int m_hoverBorderWidth = 1;
    QColor m_focusFill;
    QColor m_focusBorder;
    int m_focusBorderWidth = 1;
    QColor m_selectedFill;
    QColor m_selectedBorder;
    int m_selectedBorderWidth = 0;
    QColor m_selectedText;
    QColor m_pressedFill;
    QColor m_selectionFill;
    double m_selectedFillAlpha = 0.18;

    QColor m_popupBackground;
    QColor m_popupBorder;
    QColor m_tooltipBackground;
    QColor m_tooltipBorder;
    QColor m_menuSelectedBackground;
    QColor m_menuSelectedBorder;

    QString m_fontFamily = QStringLiteral("monospace");
    int m_fontBaseSize = 12;
    int m_fontCaption = 10;
    int m_fontBodySmall = 11;
    int m_fontBody = 12;
    int m_fontSubtitle = 13;
    int m_fontTitle = 14;
    int m_fontHeading = 16;
    int m_fontDisplay = 24;

    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    bool m_roundingOverridden = false;
    bool m_reduceMotionOverridden = false;
    int m_radius = 0;
    double m_spacingScale = 1.0;
    bool m_reduceMotion = false;
    QProcess m_roundingProcess;
    QProcess m_motionProcess;
    QTimer m_roundingPoll, m_roundingTimeout, m_motionTimeout;
};
