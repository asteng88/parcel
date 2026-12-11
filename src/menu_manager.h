#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace MenuManager {

struct MenuStatus {
    bool visible = false;
    QString mainCategory;
};

struct MenuEntryResult {
    bool ok = false;
    QString desktopPath;
    QString category;
    QStringList removedDuplicates;
    QString error;
};

struct DuplicateMenuEntry {
    QString path;
    QString fileName;
    QString name;
    QString exec;
    QString reason;
    bool broken = false;

    QVariantMap toVariantMap() const;
};

QStringList mainCategories();
QStringList categoryChoices();

QString inferMenuCategory(const QString &name,
                          const QString &summary = {},
                          const QString &existingCategories = {},
                          const QString &requested = QStringLiteral("Auto (Recommended)"));

QString normalizeCategoriesLine(const QString &existingCategories, const QString &mainCategory);

QHash<QString, QString> parseDesktopFile(const QString &path);

QString findExistingDesktopFile(const QString &slug,
                                const QString &packageId = {},
                                const QString &kind = {},
                                const QStringList &extraDirs = {});

MenuStatus checkMenuVisibility(const QString &desktopPath);

bool isUserDesktopEntry(const QString &desktopPath, const QString &userAppsDir = {});

MenuEntryResult ensureMenuEntry(const QString &appName,
                                const QString &slug,
                                const QString &requestedCategory = QStringLiteral("Auto (Recommended)"),
                                const QString &kind = {},
                                const QString &packageId = {},
                                const QString &summary = {},
                                const QString &execCmd = {},
                                const QString &iconName = {},
                                const QString &sourceDesktop = {},
                                const QString &userAppsDir = {},
                                bool refreshCache = true);

bool removeMenuEntry(const QString &desktopPath,
                     const QString &userAppsDir = {},
                     bool refreshCache = true);

// Returns true if the Exec= line's binary exists on disk or in PATH.
bool isDesktopExecValid(const QString &execLine);

// Finds duplicate user .desktop entries matching the same app (by normalized slug, Name, or StartupWMClass).
QStringList findDuplicateUserEntries(const QString &keepDesktopPath,
                                     const QString &appName,
                                     const QString &slug,
                                     const QString &wmClass = {},
                                     const QString &userAppsDir = {});

// Removes duplicate user .desktop entries for an app, keeping keepDesktopPath intact.
QStringList deduplicateUserEntries(const QString &keepDesktopPath,
                                   const QString &appName,
                                   const QString &slug,
                                   const QString &wmClass = {},
                                   const QString &userAppsDir = {},
                                   bool refreshCache = true);

// Scans ~/.local/share/applications for broken (missing binary) or duplicate launcher entries.
QVector<DuplicateMenuEntry> scanDuplicateAndBrokenEntries(const QString &userAppsDir = {},
                                                          const QStringList &systemAppsDirs = {});

// Checks whether a .desktop entry already includes native Wayland Ozone flags.
bool isWaylandFlagEnabled(const QString &desktopPath);

// Enables or disables --ozone-platform-hint=auto on a .desktop entry (creating a user override if needed).
MenuEntryResult setWaylandFlag(const QString &desktopPath,
                               bool enabled,
                               const QString &userAppsDir = {},
                               bool refreshCache = true);

// Updates custom environment variables (KEY=VAL ...) and extra launch arguments on a .desktop entry's Exec= line.
MenuEntryResult setLaunchOptions(const QString &desktopPath,
                                 const QString &envVars,
                                 const QString &extraArgs,
                                 const QString &userAppsDir = {},
                                 bool refreshCache = true);

void refreshDesktopCaches();

bool sendDesktopToast(const QString &title,
                      const QString &body,
                      const QString &urgency = QStringLiteral("normal"));

} // namespace MenuManager
