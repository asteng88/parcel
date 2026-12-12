import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Rectangle {
    id: pane
    color: theme.surface

    property var app: null
    property string selectedCategory: "Auto (Recommended)"

    signal setOnlineSourceRequested(var app)
    signal inspectSpecRequested(var app)
    signal downgradeRequested(var app)
    signal publishCoprRequested(var app)
    signal forgetRequested(var app)
    signal uninstallRequested(var app)

    function isNativeManaged(a) {
        if (!a) return true
        if (a.installMode === "flatpak_pkg" || a.installMode === "flatpak_local")
            return false
        return ((a.source === "repo" || a.source === "copr") &&
                a.installMode !== "archive_pkg" && a.installMode !== "deb_pkg" &&
                a.installMode !== "rpm_pkg" && a.installMode !== "appimage_pkg" &&
                a.installMode !== "flatpak_pkg")
               || a.source === "flatpak"
               || a.kind === "flatpak"
    }

    onAppChanged: {
        if (app && app.menuCategory && backend.menuCategoryChoices.indexOf(app.menuCategory) >= 0)
            selectedCategory = app.menuCategory
        else
            selectedCategory = "Auto (Recommended)"
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: theme.divider
    }

    Item {
        visible: !pane.app
        anchors.fill: parent

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: 10

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                radius: 22
                color: theme.accentBg

                ModernIcon {
                    anchors.centerIn: parent
                    name: "package"
                    size: 20
                    color: theme.accent
                }
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Select an installed app")
                color: theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Manage updates, online tracking source, app launcher category, version locks, or uninstall.")
                color: theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }

    Flickable {
        visible: Boolean(pane.app)
        anchors.fill: parent
        anchors.margins: 18
        contentWidth: width
        contentHeight: col.implicitHeight
        clip: true
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: col
            width: parent.width - 4
            spacing: 14

            // Header & badges
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: pane.app ? (pane.app.displayName || pane.app.name || "") : ""
                    color: theme.text
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    ModernBadge {
                        text: pane.app ? ((pane.app.kind || pane.app.source || "").toUpperCase()) : ""
                        role: "primary"
                    }

                    ModernBadge {
                        visible: Boolean(pane.app && pane.app.installedVersion)
                        text: pane.app ? (pane.app.installedVersion || "") : ""
                        role: "neutral"
                    }

                    ModernBadge {
                        visible: Boolean(pane.app && pane.app.inMenu)
                        text: qsTr("In Launcher (%1)").arg(pane.app ? (pane.app.menuCategory || "Utility") : "")
                        role: "success"
                        iconName: "circle_check"
                    }

                    ModernBadge {
                        visible: Boolean(pane.app && pane.app.versionLocked)
                        text: qsTr("Locked")
                        role: "warning"
                        iconName: "lock"
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: Boolean(pane.app && pane.app.description)
                    text: pane.app ? (pane.app.description || "") : ""
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                }
            }

            // Update status & Online source card
            SectionCard {
                Layout.fillWidth: true
                title: qsTr("Updates & Source")
                iconName: "refresh"
                badgeText: (pane.app && pane.app.updateAvailable)
                           ? qsTr("Update: %1").arg(pane.app.latestVersion || qsTr("new"))
                           : qsTr("Up to date")
                badgeRole: (pane.app && pane.app.updateAvailable) ? "warning" : "success"
                border.color: (pane.app && pane.app.updateAvailable) ? theme.warningBorder : theme.border

                Label {
                    Layout.fillWidth: true
                    color: theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    text: {
                        if (!pane.app) return ""
                        if (pane.app.updateSourceLabel) {
                            const detail = pane.app.updateFeedUrl || pane.app.githubRepo || pane.app.url || ""
                            return qsTr("Online source: %1").arg(pane.app.updateSourceLabel) +
                                   (detail && pane.app.updateSourceLabel.indexOf(detail) < 0 ? (" (" + detail + ")") : "")
                        }
                        if (pane.isNativeManaged(pane.app))
                            return qsTr("Online source: %1").arg(pane.app.repository || pane.app.source || "")
                        return qsTr("Online source: Auto-detect on check, or set a custom URL / GitHub repo.")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ModernButton {
                        Layout.fillWidth: true
                        text: (pane.app && pane.app.updateAvailable) ? qsTr("Update Now") : qsTr("Check Update")
                        variant: (pane.app && pane.app.updateAvailable) ? "filled" : "outline"
                        role: (pane.app && pane.app.updateAvailable) ? "primary" : "secondary"
                        iconName: (pane.app && pane.app.updateAvailable) ? "arrow_down" : "refresh"
                        enabled: !backend.busy && Boolean(pane.app) && !pane.app.missingFromSystem
                        onClicked: {
                            if (!pane.app) return
                            if (pane.app.updateAvailable)
                                backend.updateApp(pane.app.id)
                            else
                                backend.checkSingleAppUpdate(pane.app.id)
                        }
                    }

                    ModernButton {
                        visible: Boolean(pane.app && !pane.isNativeManaged(pane.app))
                        text: qsTr("Set Source…")
                        variant: "outline"
                        iconName: "external_link"
                        enabled: !backend.busy
                        onClicked: pane.setOnlineSourceRequested(pane.app)
                    }
                }
            }

            // App Launcher / Menu Entry management card
            SectionCard {
                Layout.fillWidth: true
                title: qsTr("App Launcher Entry")
                iconName: "layers"

                Label {
                    Layout.fillWidth: true
                    text: (pane.app && pane.app.desktopPath)
                          ? pane.app.desktopPath
                          : qsTr("Not in app launcher yet")
                    color: (pane.app && pane.app.inMenu) ? theme.success : theme.warning
                    font.pixelSize: 11
                    font.family: (pane.app && pane.app.desktopPath) ? "monospace" : ""
                    elide: Text.ElideMiddle
                }

                ComboBox {
                    Layout.fillWidth: true
                    model: backend.menuCategoryChoices
                    currentIndex: Math.max(0, backend.menuCategoryChoices.indexOf(pane.selectedCategory))
                    onActivated: pane.selectedCategory = currentText
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ModernButton {
                        Layout.fillWidth: true
                        text: (pane.app && pane.app.inMenu) ? qsTr("Update Launcher") : qsTr("Add to Launcher")
                        variant: "outline"
                        compact: true
                        enabled: !backend.busy && Boolean(pane.app)
                        onClicked: backend.addOrUpdateMenuEntry(pane.app.id, pane.selectedCategory)
                    }

                    ModernButton {
                        property bool canRemove: Boolean(pane.app && backend.canRemoveMenuEntry(pane.app.id))
                        visible: canRemove
                        text: qsTr("Remove")
                        variant: "outline"
                        role: "danger"
                        compact: true
                        enabled: !backend.busy && canRemove
                        onClicked: backend.removeMenuEntry(pane.app.id)
                    }

                    ModernButton {
                        text: qsTr("Deduplicate")
                        variant: "ghost"
                        compact: true
                        enabled: !backend.busy && Boolean(pane.app)
                        onClicked: backend.removeDuplicateMenuEntriesForApp(pane.app.id)
                    }
                }
            }

            // Fedora RPM Package Controls Card
            SectionCard {
                visible: Boolean(pane.app && (pane.app.source === "repo" || pane.app.source === "copr" || pane.app.specPath || pane.app.previousPkgPath))
                Layout.fillWidth: true
                title: (pane.app && pane.app.specPath)
                       ? qsTr("Converted Fedora RPM · Spec & Rollback")
                       : qsTr("Fedora RPM Package Controls")
                iconName: "package"

                RowLayout {
                    visible: Boolean(pane.app && (pane.app.source === "repo" || pane.app.source === "copr") && !pane.app.missingFromSystem)
                    Layout.fillWidth: true
                    spacing: 8

                    ModernButton {
                        Layout.fillWidth: true
                        text: qsTr("Downgrade…")
                        variant: "outline"
                        iconName: "rotate_ccw"
                        compact: true
                        enabled: !backend.busy
                        onClicked: pane.downgradeRequested(pane.app)
                    }

                    ModernButton {
                        Layout.fillWidth: true
                        text: (pane.app && pane.app.versionLocked) ? qsTr("Unlock Version") : qsTr("Lock Version")
                        variant: "outline"
                        role: (pane.app && pane.app.versionLocked) ? "warning" : "secondary"
                        iconName: "lock"
                        compact: true
                        enabled: !backend.busy
                        onClicked: {
                            if (!pane.app) return
                            backend.toggleVersionLock(pane.app.packageId || pane.app.name, !pane.app.versionLocked)
                        }
                    }
                }

                ModernButton {
                    visible: Boolean(pane.app && pane.app.specPath)
                    Layout.fillWidth: true
                    text: qsTr("Inspect / Lint .spec")
                    variant: "outline"
                    iconName: "file_code"
                    compact: true
                    enabled: !backend.busy
                    onClicked: pane.inspectSpecRequested(pane.app)
                }

                ModernButton {
                    visible: Boolean(pane.app && pane.app.previousPkgPath && !pane.app.missingFromSystem)
                    Layout.fillWidth: true
                    text: qsTr("Roll Back to Previous (%1)").arg(pane.app && pane.app.previousVersion ? pane.app.previousVersion : qsTr("saved"))
                    variant: "outline"
                    role: "warning"
                    iconName: "undo"
                    compact: true
                    enabled: !backend.busy && Boolean(pane.app)
                    onClicked: backend.rollbackApp(pane.app.id)
                }
            }

            // Developer Mode: Register & Publish to Fedora COPR RPM Repository
            SectionCard {
                visible: backend.developerMode && Boolean(pane.app && !pane.app.missingFromSystem)
                Layout.fillWidth: true
                title: qsTr("Fedora COPR RPM Repo (Developer)")
                iconName: "sparkles"
                badgeText: (pane.app && pane.app.coprPublishedProject) ? qsTr("Published") : qsTr("Dev Mode")
                badgeRole: (pane.app && pane.app.coprPublishedProject) ? "success" : "primary"
                border.color: (pane.app && pane.app.coprPublishedProject) ? theme.successBorder : theme.accentBorder

                Label {
                    Layout.fillWidth: true
                    color: theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    text: (pane.app && pane.app.coprPublishedProject)
                          ? qsTr("Published to %1 (v%2). Other Fedora users can enable this COPR repo via DNF.")
                                .arg(pane.app.coprPublishedProject)
                                .arg(pane.app.coprPublishedVersion || pane.app.installedVersion || "")
                          : qsTr("Build an SRPM and publish %1 to your Fedora COPR RPM repository so other Fedora users can install it via DNF.")
                                .arg(pane.app ? (pane.app.displayName || pane.app.name || "") : "")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ModernButton {
                        Layout.fillWidth: true
                        text: (pane.app && pane.app.coprPublishedProject) ? qsTr("Republish to COPR…") : qsTr("Publish to COPR…")
                        variant: "filled"
                        role: "primary"
                        iconName: "package"
                        compact: true
                        enabled: !backend.busy && Boolean(pane.app)
                        onClicked: pane.publishCoprRequested(pane.app)
                    }

                    ModernButton {
                        visible: Boolean(pane.app && pane.app.coprBuildUrl)
                        text: qsTr("View Build")
                        variant: "outline"
                        iconName: "external_link"
                        compact: true
                        onClicked: backend.openExternalUrl(pane.app.coprBuildUrl)
                    }
                }
            }

            // Launch Environment & Arguments Card
            SectionCard {
                visible: Boolean(pane.app && (pane.app.kind === "appimage" || pane.app.source === "local" || pane.app.source === "github") && pane.app.inMenu)
                Layout.fillWidth: true
                title: qsTr("Launch Environment & Arguments")
                iconName: "terminal"

                TextField {
                    id: launchEnvField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Env vars (e.g. QT_SCALE_FACTOR=1.25)")
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.text
                    text: pane.app ? (pane.app.launchEnv || "") : ""
                }

                TextField {
                    id: launchArgsField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Extra CLI flags (e.g. --disable-gpu)")
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.text
                    text: pane.app ? (pane.app.launchArgs || "") : ""
                }

                ModernButton {
                    Layout.fillWidth: true
                    text: qsTr("Save Launch Options")
                    variant: "outline"
                    iconName: "check"
                    compact: true
                    enabled: !backend.busy && Boolean(pane.app)
                    onClicked: backend.saveAppLaunchOptions(pane.app.id, launchEnvField.text, launchArgsField.text)
                }
            }

            // Launch + Open Web/Folder
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ModernButton {
                    Layout.fillWidth: true
                    text: qsTr("Launch App")
                    variant: "filled"
                    role: "primary"
                    iconName: "play"
                    enabled: Boolean(pane.app && !pane.app.missingFromSystem)
                    onClicked: backend.launchApp(pane.app.id)
                }

                ModernButton {
                    visible: Boolean(pane.app && (pane.app.url || pane.app.binaryPath || pane.app.localPath))
                    text: (pane.app && pane.app.url) ? qsTr("Web") : qsTr("Folder")
                    variant: "outline"
                    iconName: (pane.app && pane.app.url) ? "external_link" : "folder"
                    onClicked: {
                        if (!pane.app) return
                        if (pane.app.url)
                            backend.openExternalUrl(pane.app.url)
                        else
                            backend.openLocalFolder(pane.app.binaryPath || pane.app.localPath)
                    }
                }
            }

            // Remove from List + Uninstall
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ModernButton {
                    text: qsTr("Remove from List")
                    variant: "outline"
                    enabled: !backend.busy && Boolean(pane.app)
                    onClicked: pane.forgetRequested(pane.app)
                }

                ModernButton {
                    Layout.fillWidth: true
                    text: (pane.app && pane.app.missingFromSystem) ? qsTr("Forget") : qsTr("Uninstall")
                    variant: "outline"
                    role: "danger"
                    iconName: "trash"
                    enabled: !backend.busy && Boolean(pane.app)
                    onClicked: pane.uninstallRequested(pane.app)
                }
            }
        }
    }
}
