import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: pane
    color: "#121217"

    property var app: null
    property string selectedCategory: "Auto (Recommended)"

    signal setOnlineSourceRequested(var app)
    signal publishAurRequested(var app)
    signal inspectPkgbuildRequested(var app)
    signal openAurSetupRequested()
    signal forgetRequested(var app)
    signal uninstallRequested(var app)

    function isNativeManaged(a) {
        if (!a) return true
        return (a.source === "repo" && a.installMode !== "archive_pkg" && a.installMode !== "deb_pkg" &&
                a.installMode !== "rpm_pkg" && a.installMode !== "appimage_pkg")
               || a.source === "aur"
               || a.source === "flatpak"
               || a.kind === "flatpak"
    }

    property string lastAurExportDir: ""
    onAppChanged: {
        lastAurExportDir = ""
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
        color: "#22222c"
    }

    Item {
        visible: !pane.app
        anchors.fill: parent
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 8
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Select an installed app")
                color: "#c8c8d6"
                font.pixelSize: 15
                font.weight: Font.Medium
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Manage updates, online tracking source, app launcher category, or uninstall.")
                color: "#7a7a8e"
                font.pixelSize: 12
                wrapMode: Text.Wrap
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
            width: parent.width
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: pane.app ? (pane.app.displayName || pane.app.name || "") : ""
                color: "#f4f4f8"
                font.pixelSize: 16
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    implicitWidth: srcLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#252736"
                    Label {
                        id: srcLbl
                        anchors.centerIn: parent
                        text: pane.app ? ((pane.app.kind || pane.app.source || "").toUpperCase()) : ""
                        color: theme.accent
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }

                Rectangle {
                    visible: Boolean(pane.app && pane.app.installedVersion)
                    implicitWidth: verLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#1e1e26"
                    Label {
                        id: verLbl
                        anchors.centerIn: parent
                        text: pane.app ? (pane.app.installedVersion || "") : ""
                        color: "#a4a4b8"
                        font.pixelSize: 11
                        font.family: "monospace"
                    }
                }

                Rectangle {
                    visible: Boolean(pane.app && pane.app.inMenu)
                    implicitWidth: menuPillLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#1c2e20"
                    Label {
                        id: menuPillLbl
                        anchors.centerIn: parent
                        text: qsTr("In Launcher (%1)").arg(pane.app ? (pane.app.menuCategory || "Utility") : "")
                        color: "#8ce09b"
                        font.pixelSize: 10
                        font.weight: Font.Medium
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: Boolean(pane.app && pane.app.description)
                text: pane.app ? (pane.app.description || "") : ""
                color: "#a0a0b4"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            // Update status & Online source box
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: updCol.implicitHeight + 20
                radius: theme.radius
                color: (pane.app && pane.app.updateAvailable) ? "#292314" : "#17171f"
                border.color: (pane.app && pane.app.updateAvailable) ? theme.accent : "#272733"
                border.width: 1

                ColumnLayout {
                    id: updCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: {
                            if (!pane.app) return ""
                            if (pane.app.updateAvailable)
                                return qsTr("Update available: %1").arg(pane.app.latestVersion || qsTr("newer"))
                            return pane.app.updateNote || qsTr("Up to date")
                        }
                        color: (pane.app && pane.app.updateAvailable) ? theme.accent : "#8ce09b"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        color: "#86889e"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                        text: {
                            if (!pane.app) return ""
                            if (pane.app.updateSourceLabel) {
                                const detail = pane.app.updateFeedUrl || pane.app.githubRepo || pane.app.aurPkgbase || pane.app.url || ""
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

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 34
                            radius: theme.radius
                            color: backend.busy ? "#2a2a32" : ((pane.app && pane.app.updateAvailable) ? theme.accent : "#22222c")
                            border.color: (pane.app && pane.app.updateAvailable) ? theme.accent : "#323242"
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: (pane.app && pane.app.updateAvailable) ? qsTr("Update Now") : qsTr("Check Update")
                                color: backend.busy ? "#8a8a98" : ((pane.app && pane.app.updateAvailable) ? theme.accentForeground : "#dcdce8")
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy && Boolean(pane.app) && !pane.app.missingFromSystem
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (!pane.app) return
                                    if (pane.app.updateAvailable)
                                        backend.updateApp(pane.app.id)
                                    else
                                        backend.checkSingleAppUpdate(pane.app.id)
                                }
                            }
                        }

                        Rectangle {
                            visible: Boolean(pane.app && !pane.isNativeManaged(pane.app))
                            implicitWidth: setSrcLbl.implicitWidth + 18
                            implicitHeight: 34
                            radius: theme.radius
                            color: setSrcMouse.containsMouse ? "#282834" : "#1e1e27"
                            border.color: "#323242"
                            border.width: 1

                            Label {
                                id: setSrcLbl
                                anchors.centerIn: parent
                                text: qsTr("Set Source…")
                                color: "#d4d4e4"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }

                            MouseArea {
                                id: setSrcMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy
                                cursorShape: Qt.PointingHandCursor
                                onClicked: pane.setOnlineSourceRequested(pane.app)
                            }
                        }
                    }
                }
            }

            // App Launcher / Menu Entry management box
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: launcherCol.implicitHeight + 20
                radius: theme.radius
                color: "#17171f"
                border.color: "#272733"
                border.width: 1

                ColumnLayout {
                    id: launcherCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        text: qsTr("App Launcher Entry")
                        color: "#dcdce8"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        text: (pane.app && pane.app.desktopPath)
                              ? pane.app.desktopPath
                              : qsTr("Not in app launcher yet")
                        color: (pane.app && pane.app.inMenu) ? "#809888" : "#c89a66"
                        font.pixelSize: 11
                        font.family: (pane.app && pane.app.desktopPath) ? "monospace" : ""
                        elide: Text.ElideMiddle
                    }

                    ComboBox {
                        Layout.fillWidth: true
                        model: backend.menuCategoryChoices
                        Material.roundedScale: theme.radius
                        currentIndex: Math.max(0, backend.menuCategoryChoices.indexOf(pane.selectedCategory))
                        onActivated: pane.selectedCategory = currentText
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 32
                            radius: theme.radius
                            color: addMenuMouse.containsMouse ? "#282834" : "#1e1e27"
                            border.color: "#323242"
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: (pane.app && pane.app.inMenu) ? qsTr("Update Launcher") : qsTr("Add to Launcher")
                                color: "#e4e4f0"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }

                            MouseArea {
                                id: addMenuMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy && Boolean(pane.app)
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.addOrUpdateMenuEntry(pane.app.id, pane.selectedCategory)
                            }
                        }

                        Rectangle {
                            property bool canRemove: Boolean(pane.app && backend.canRemoveMenuEntry(pane.app.id))
                            visible: canRemove
                            implicitWidth: rmMenuLbl.implicitWidth + 18
                            implicitHeight: 32
                            radius: theme.radius
                            color: rmMenuMouse.containsMouse ? "#382226" : "#22191c"
                            border.color: "#3e272c"
                            border.width: 1

                            Label {
                                id: rmMenuLbl
                                anchors.centerIn: parent
                                text: qsTr("Remove")
                                color: "#e89ca6"
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: rmMenuMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy && parent.canRemove
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.removeMenuEntry(pane.app.id)
                            }
                        }

                        Rectangle {
                            implicitWidth: dedupAppLbl.implicitWidth + 14
                            implicitHeight: 32
                            radius: theme.radius
                            color: dedupAppMouse.containsMouse ? "#282834" : "#1e1e27"
                            border.color: "#323242"
                            border.width: 1

                            Label {
                                id: dedupAppLbl
                                anchors.centerIn: parent
                                text: qsTr("Deduplicate")
                                color: "#c8cad8"
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: dedupAppMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy && Boolean(pane.app)
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.removeDuplicateMenuEntriesForApp(pane.app.id)
                            }
                        }
                    }

                    // Native Wayland / Hyprland HiDPI flag toggle
                    RowLayout {
                        visible: Boolean(pane.app && pane.app.inMenu)
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 8

                        Rectangle {
                            width: 16
                            height: 16
                            radius: Math.min(4, theme.radius)
                            color: (pane.app && pane.app.waylandForced) ? theme.accent : "#121218"
                            border.color: (pane.app && pane.app.waylandForced) ? theme.accent : "#46465a"
                            border.width: 1.5
                            Label {
                                anchors.centerIn: parent
                                visible: Boolean(pane.app && pane.app.waylandForced)
                                text: "✓"
                                color: theme.accentForeground
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                enabled: !backend.busy && Boolean(pane.app)
                                onClicked: backend.toggleWaylandFlags(pane.app.id, !pane.app.waylandForced)
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Force native Wayland (--ozone-platform-hint=auto)")
                            color: "#b4b8cc"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                enabled: !backend.busy && Boolean(pane.app)
                                onClicked: backend.toggleWaylandFlags(pane.app.id, !pane.app.waylandForced)
                            }
                        }
                    }
                }
            }

            // Native Pacman Conversion & AUR Publishing card
            Rectangle {
                id: pkgShareCard
                property bool hasVerifiedPkgbuild: Boolean(pane.app && pane.app.pkgbuildPath && !pane.app.missingFromSystem)
                property bool canConvertLocal: Boolean(pane.app && !pane.app.pkgbuildPath && !pane.app.missingFromSystem &&
                                                       (pane.app.kind === "appimage" || pane.app.kind === "deb" ||
                                                        pane.app.kind === "rpm" || pane.app.kind === "archive") &&
                                                       (pane.app.localPath || pane.app.binaryPath))
                visible: hasVerifiedPkgbuild || canConvertLocal
                Layout.fillWidth: true
                implicitHeight: pkgShareCol.implicitHeight + 20
                radius: theme.radius
                color: "#161a1d"
                border.color: "#28333a"
                border.width: 1

                ColumnLayout {
                    id: pkgShareCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        text: pkgShareCard.hasVerifiedPkgbuild
                              ? qsTr("Verified Native Pacman Package · Share to AUR")
                              : qsTr("Convert to Native Arch Package (pacman)")
                        color: "#dce6ee"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        color: "#92a2b2"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                        text: pkgShareCard.hasVerifiedPkgbuild
                              ? qsTr("Installed and verified in pacman. Export a ready-to-publish PKGBUILD + .SRCINFO for the AUR so all Arch & Omarchy users can install it (official core/extra repos require Arch Maintainer approval).")
                              : qsTr("Repackage this locally installed %1 into a native pacman package managed by Arch/Omarchy.").arg((pane.app ? (pane.app.kind || "") : "").toUpperCase())
                    }

                    // Primary full-width AUR Publish / Bump CTA
                    Rectangle {
                        visible: pkgShareCard.hasVerifiedPkgbuild
                        property bool needsBump: Boolean(pane.app && pane.app.aurPublishedPkg &&
                                                         pane.app.aurPublishedVersion &&
                                                         pane.app.installedVersion !== pane.app.aurPublishedVersion)
                        Layout.fillWidth: true
                        implicitHeight: 34
                        radius: theme.radius
                        color: backend.busy ? "#2a2a32" : theme.accent
                        opacity: aurPubMouse.containsMouse && !backend.busy ? 0.9 : 1.0
                        clip: true

                        Label {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            text: {
                                if (!backend.aurAccountReady)
                                    return qsTr("Setup & Publish to AUR…")
                                if (parent.needsBump)
                                    return qsTr("Bump & Republish %1 to AUR").arg(pane.app.installedVersion || "")
                                return qsTr("Publish to AUR…")
                            }
                            color: backend.busy ? "#8a8a98" : theme.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: aurPubMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy && Boolean(pane.app)
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (!backend.aurAccountReady)
                                    pane.openAurSetupRequested()
                                else
                                    pane.publishAurRequested(pane.app)
                            }
                        }
                    }

                    RowLayout {
                        visible: pkgShareCard.hasVerifiedPkgbuild
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 30
                            radius: theme.radius
                            color: lintPbMouse.containsMouse ? "#282834" : "#1e1e27"
                            border.color: "#323242"
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Inspect / Lint PKGBUILD")
                                color: "#d4d8ec"
                                font.pixelSize: 11
                                font.weight: Font.Medium
                            }

                            MouseArea {
                                id: lintPbMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: pane.inspectPkgbuildRequested(pane.app)
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: 30
                            radius: theme.radius
                            color: openPbMouse.containsMouse ? "#282834" : "#1e1e27"
                            border.color: "#323242"
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: pane.lastAurExportDir ? qsTr("Open Export Folder") : qsTr("Export AUR Files")
                                color: "#c8d0dc"
                                font.pixelSize: 11
                            }

                            MouseArea {
                                id: openPbMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !backend.busy && Boolean(pane.app)
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (pane.lastAurExportDir) {
                                        backend.openLocalFolder(pane.lastAurExportDir)
                                    } else {
                                        const res = backend.exportToAurPackage(pane.app.id)
                                        if (res && res.ok && res.exportDir)
                                            pane.lastAurExportDir = res.exportDir
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        visible: Boolean(pane.app && pane.app.aurPublishedPkg)
                        Layout.fillWidth: true
                        text: qsTr("Published on AUR: %1 (%2)").arg(pane.app ? (pane.app.aurPublishedPkg || "") : "").arg(pane.app ? (pane.app.aurPublishedVersion || "") : "")
                        color: "#88c4a0"
                        font.pixelSize: 11
                    }

                    Rectangle {
                        visible: Boolean(pane.app && pane.app.previousPkgPath && !pane.app.missingFromSystem)
                        Layout.fillWidth: true
                        implicitHeight: 30
                        radius: theme.radius
                        color: rbMouse.containsMouse && !backend.busy ? "#32281c" : "#221d16"
                        border.color: "#52412a"
                        border.width: 1

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Roll Back to Previous Version (%1)").arg(pane.app && pane.app.previousVersion ? pane.app.previousVersion : qsTr("saved"))
                            color: "#e6c88a"
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: rbMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy && Boolean(pane.app)
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.rollbackApp(pane.app.id)
                        }
                    }

                    Label {
                        visible: pane.lastAurExportDir.length > 0
                        Layout.fillWidth: true
                        text: qsTr("Exported to: %1").arg(pane.lastAurExportDir)
                        color: "#8ce09b"
                        font.pixelSize: 11
                        font.family: "monospace"
                        wrapMode: Text.WrapAnywhere
                    }

                    Rectangle {
                        visible: pkgShareCard.canConvertLocal
                        Layout.fillWidth: true
                        implicitHeight: 32
                        radius: theme.radius
                        color: convPkgMouse.containsMouse && !backend.busy ? "#26363f" : "#1d2930"
                        border.color: "#364c58"
                        border.width: 1

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Convert & Install via pacman")
                            color: "#e4eef6"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: convPkgMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy && Boolean(pane.app)
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.convertInstalledToPacman(pane.app.id)
                        }
                    }
                }
            }

            // Launch + Open Web/Folder
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: theme.radius
                    color: launchMouse.containsMouse ? "#282834" : "#1e1e27"
                    border.color: "#323242"
                    border.width: 1

                    Label {
                        anchors.centerIn: parent
                        text: qsTr("Launch App")
                        color: "#ececf4"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: launchMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: Boolean(pane.app && !pane.app.missingFromSystem)
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.launchApp(pane.app.id)
                    }
                }

                Rectangle {
                    visible: Boolean(pane.app && (pane.app.url || pane.app.binaryPath || pane.app.localPath))
                    implicitWidth: webLbl.implicitWidth + 20
                    implicitHeight: 34
                    radius: theme.radius
                    color: webMouse.containsMouse ? "#282834" : "#1e1e27"
                    border.color: "#323242"
                    border.width: 1

                    Label {
                        id: webLbl
                        anchors.centerIn: parent
                        text: (pane.app && pane.app.url) ? qsTr("Web") : qsTr("Folder")
                        color: "#c8c8d8"
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: webMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!pane.app) return
                            if (pane.app.url)
                                backend.openExternalUrl(pane.app.url)
                            else
                                backend.openLocalFolder(pane.app.binaryPath || pane.app.localPath)
                        }
                    }
                }
            }

            // Forget (untrack) + Uninstall
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    implicitWidth: forgetLbl.implicitWidth + 18
                    implicitHeight: 34
                    radius: theme.radius
                    color: forgetMouse.containsMouse ? "#282834" : "#1c1c24"
                    border.color: "#30303e"
                    border.width: 1

                    Label {
                        id: forgetLbl
                        anchors.centerIn: parent
                        text: qsTr("Remove from List")
                        color: "#b4b4c6"
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: forgetMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !backend.busy && Boolean(pane.app)
                        cursorShape: Qt.PointingHandCursor
                        onClicked: pane.forgetRequested(pane.app)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: theme.radius
                    color: uninstMouse.containsMouse && !backend.busy ? "#5c222b" : "#30191e"
                    border.color: uninstMouse.containsMouse && !backend.busy ? "#a63d4d" : "#4a242b"
                    border.width: 1

                    Label {
                        anchors.centerIn: parent
                        text: (pane.app && pane.app.missingFromSystem) ? qsTr("Forget") : qsTr("Uninstall")
                        color: backend.busy ? "#6e5a5f" : "#ffacb7"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        id: uninstMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !backend.busy && Boolean(pane.app)
                        cursorShape: Qt.PointingHandCursor
                        onClicked: pane.uninstallRequested(pane.app)
                    }
                }
            }
        }
    }
}
