#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString preset READ preset WRITE setPreset NOTIFY changed)
    Q_PROPERTY(QStringList availablePresets READ availablePresets CONSTANT)
    Q_PROPERTY(bool isDark READ isDark NOTIFY changed)
    Q_PROPERTY(QString bg READ bg NOTIFY changed)
    Q_PROPERTY(QString surface READ surface NOTIFY changed)
    Q_PROPERTY(QString surfaceAlt READ surfaceAlt NOTIFY changed)
    Q_PROPERTY(QString card READ card NOTIFY changed)
    Q_PROPERTY(QString border READ border NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString textMuted READ textMuted NOTIFY changed)
    Q_PROPERTY(QString textFaint READ textFaint NOTIFY changed)
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString success READ success NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QString danger READ danger NOTIFY changed)
    Q_PROPERTY(int radius READ radius WRITE setRadius NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString preset() const { return m_preset; }
    QStringList availablePresets() const;
    bool isDark() const { return m_isDark; }
    QString bg() const { return m_bg; }
    QString surface() const { return m_surface; }
    QString surfaceAlt() const { return m_surfaceAlt; }
    QString card() const { return m_card; }
    QString border() const { return m_border; }
    QString text() const { return m_text; }
    QString textMuted() const { return m_textMuted; }
    QString textFaint() const { return m_textFaint; }
    QString accent() const { return m_accent; }
    QString accentForeground() const;
    QString success() const { return m_success; }
    QString warning() const { return m_warning; }
    QString danger() const { return m_danger; }
    int radius() const { return m_radius; }

    Q_INVOKABLE void setPreset(const QString &preset);
    Q_INVOKABLE void setRadius(int radius);
    Q_INVOKABLE QString presetDisplayName(const QString &preset) const;

    static QString readAccent(const QString &path);

signals:
    void changed();

private:
    void loadUserConfig();
    void saveUserConfig() const;
    QString configPath() const;
    void applyPalette();
    void readDesktopPortal();
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_preset = QStringLiteral("system");
    bool m_isDark = true;
    bool m_portalDark = true;
    QString m_portalAccent;
    bool m_hasCustomRadius = false;

    QString m_bg = QStringLiteral("#101319");
    QString m_surface = QStringLiteral("#151922");
    QString m_surfaceAlt = QStringLiteral("#1b212d");
    QString m_card = QStringLiteral("#171c26");
    QString m_border = QStringLiteral("#293244");
    QString m_text = QStringLiteral("#eef2fb");
    QString m_textMuted = QStringLiteral("#9ca7be");
    QString m_textFaint = QStringLiteral("#6d7890");
    QString m_accent = QStringLiteral("#51a2da");
    QString m_success = QStringLiteral("#57d18c");
    QString m_warning = QStringLiteral("#f2c14e");
    QString m_danger = QStringLiteral("#f26d7d");

    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 6;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
