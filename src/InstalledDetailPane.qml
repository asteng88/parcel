import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: pane
    color: theme.background
    Behavior on color { ColorAnimation { duration: theme.duration(280); easing.type: Easing.InOutQuad } }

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

    // Hairline divider against master list
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: theme.track
    }

    Item {
        visible: !pane.app
        anchors.fill: parent
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - theme.space(40)
            spacing: theme.space(8)
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Select an installed app")
                color: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Manage updates, online tracking source, app launcher category, or uninstall.")
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
                wrapMode: Text.Wrap
            }
        }
    }

    Flickable {
        visible: Boolean(pane.app)
        anchors.fill: parent
        anchors.margins: theme.space(16)
        contentWidth: width
        contentHeight: col.implicitHeight
        clip: true
        ScrollBar.vertical: OmScrollBar { id: instScroll; policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: col
            width: parent.width - (instScroll.visible ? theme.space(12) : 0)
            spacing: theme.space(12)

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: pane.app ? (pane.app.displayName || pane.app.name || "") : ""
                color: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontHeading
                font.bold: true
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: theme.space(6)

                OmBadge {
                    text: pane.app ? ((pane.app.kind || pane.app.source || "").toUpperCase()) : ""
                    tone: "accent"
                }

                OmBadge {
                    visible: Boolean(pane.app && pane.app.installedVersion)
                    text: pane.app ? (pane.app.installedVersion || "") : ""
                    tone: "muted"
                }

                OmBadge {
                    visible: Boolean(pane.app && pane.app.inMenu)
                    text: qsTr("In Launcher (%1)").arg(pane.app ? (pane.app.menuCategory || "Utility") : "")
                    tone: "success"
                }
            }

            Text {
                Layout.fillWidth: true
                visible: Boolean(pane.app && pane.app.description)
                textFormat: Text.PlainText
                text: pane.app ? (pane.app.description || "") : ""
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
                wrapMode: Text.Wrap
            }

            // Update status & Online source box
            OmCard {
                Layout.fillWidth: true
                implicitHeight: updCol.implicitHeight + theme.space(20)
                tone: (pane.app && pane.app.updateAvailable) ? "accent" : ""

                ColumnLayout {
                    id: updCol
                    anchors.fill: parent
                    anchors.margins: theme.space(10)
                    spacing: theme.space(8)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: {
                            if (!pane.app) return ""
                            if (pane.app.updateAvailable)
                                return qsTr("Update available: %1").arg(pane.app.latestVersion || qsTr("newer"))
                            return pane.app.updateNote || qsTr("Up to date")
                        }
                        color: (pane.app && pane.app.updateAvailable) ? theme.accentColor : theme.success
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        font.bold: true
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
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
                        spacing: theme.space(8)

                        OmButton {
                            Layout.fillWidth: true
                            compact: true
                            primary: Boolean(pane.app && pane.app.updateAvailable)
                            enabled: !backend.busy && Boolean(pane.app) && !pane.app.missingFromSystem
                            text: (pane.app && pane.app.updateAvailable) ? qsTr("Update Now") : qsTr("Check Update")
                            onClicked: {
                                if (!pane.app) return
                                if (pane.app.updateAvailable)
                                    backend.updateApp(pane.app.id)
                                else
                                    backend.checkSingleAppUpdate(pane.app.id)
                            }
                        }

                        OmButton {
                            visible: Boolean(pane.app && !pane.isNativeManaged(pane.app))
                            compact: true
                            enabled: !backend.busy
                            text: qsTr("Set Source…")
                            onClicked: pane.setOnlineSourceRequested(pane.app)
                        }
                    }
                }
            }

            // App Launcher / Menu Entry management box
            OmCard {
                Layout.fillWidth: true
                implicitHeight: launcherCol.implicitHeight + theme.space(20)

                ColumnLayout {
                    id: launcherCol
                    anchors.fill: parent
                    anchors.margins: theme.space(10)
                    spacing: theme.space(8)

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("App Launcher Entry")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: (pane.app && pane.app.desktopPath)
                              ? pane.app.desktopPath
                              : qsTr("Not in app launcher yet")
                        color: (pane.app && pane.app.inMenu) ? theme.textFaint : theme.warning
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        elide: Text.ElideMiddle
                    }

                    OmDropdown {
                        Layout.fillWidth: true
                        model: backend.menuCategoryChoices
                        currentValue: pane.selectedCategory
                        onActivated: function(v) { pane.selectedCategory = v }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.space(6)

                        OmButton {
                            Layout.fillWidth: true
                            compact: true
                            enabled: !backend.busy && Boolean(pane.app)
                            text: (pane.app && pane.app.inMenu) ? qsTr("Update Launcher") : qsTr("Add to Launcher")
                            onClicked: backend.addOrUpdateMenuEntry(pane.app.id, pane.selectedCategory)
                        }

                        OmButton {
                            property bool canRemove: Boolean(pane.app && backend.canRemoveMenuEntry(pane.app.id))
                            visible: canRemove
                            compact: true
                            urgent: true
                            enabled: !backend.busy && canRemove
                            text: qsTr("Remove")
                            onClicked: backend.removeMenuEntry(pane.app.id)
                        }

                        OmButton {
                            compact: true
                            enabled: !backend.busy && Boolean(pane.app)
                            text: qsTr("Deduplicate")
                            onClicked: backend.removeDuplicateMenuEntriesForApp(pane.app.id)
                        }
                    }

                    // Native Wayland / Hyprland HiDPI flag toggle
                    OmCheckbox {
                        visible: Boolean(pane.app && pane.app.inMenu)
                        Layout.fillWidth: true
                        Layout.topMargin: theme.space(2)
                        checked: Boolean(pane.app && pane.app.waylandForced)
                        enabled: !backend.busy && Boolean(pane.app)
                        fontSize: theme.fontBodySmall
                        label: qsTr("Force native Wayland (--ozone-platform-hint=auto)")
                        onToggled: if (pane.app) backend.toggleWaylandFlags(pane.app.id, !pane.app.waylandForced)
                    }
                }
            }

            // Native Pacman Conversion & AUR Publishing card
            OmCard {
                id: pkgShareCard
                property bool hasVerifiedPkgbuild: Boolean(pane.app && pane.app.pkgbuildPath && !pane.app.missingFromSystem)
                property bool canConvertLocal: Boolean(pane.app && !pane.app.pkgbuildPath && !pane.app.missingFromSystem &&
                                                       (pane.app.kind === "appimage" || pane.app.kind === "deb" ||
                                                        pane.app.kind === "rpm" || pane.app.kind === "archive") &&
                                                       (pane.app.localPath || pane.app.binaryPath))
                visible: hasVerifiedPkgbuild || canConvertLocal
                Layout.fillWidth: true
                implicitHeight: pkgShareCol.implicitHeight + theme.space(20)

                ColumnLayout {
                    id: pkgShareCol
                    anchors.fill: parent
                    anchors.margins: theme.space(10)
                    spacing: theme.space(8)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: pkgShareCard.hasVerifiedPkgbuild
                              ? qsTr("Verified Native Pacman Package · Share to AUR")
                              : qsTr("Convert to Native Arch Package (pacman)")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: true
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        wrapMode: Text.Wrap
                        text: pkgShareCard.hasVerifiedPkgbuild
                              ? qsTr("Installed and verified in pacman. Export a ready-to-publish PKGBUILD + .SRCINFO for the AUR so all Arch & Omarchy users can install it (official core/extra repos require Arch Maintainer approval).")
                              : qsTr("Repackage this locally installed %1 into a native pacman package managed by Arch/Omarchy.").arg((pane.app ? (pane.app.kind || "") : "").toUpperCase())
                    }

                    // Primary full-width AUR Publish / Bump CTA
                    OmButton {
                        visible: pkgShareCard.hasVerifiedPkgbuild
                        property bool needsBump: Boolean(pane.app && pane.app.aurPublishedPkg &&
                                                         pane.app.aurPublishedVersion &&
                                                         pane.app.installedVersion !== pane.app.aurPublishedVersion)
                        Layout.fillWidth: true
                        primary: true
                        compact: true
                        enabled: !backend.busy && Boolean(pane.app)
                        text: {
                            if (!backend.aurAccountReady)
                                return qsTr("Setup & Publish to AUR…")
                            if (needsBump)
                                return qsTr("Bump & Republish %1 to AUR").arg(pane.app.installedVersion || "")
                            return qsTr("Publish to AUR…")
                        }
                        onClicked: {
                            if (!backend.aurAccountReady)
                                pane.openAurSetupRequested()
                            else
                                pane.publishAurRequested(pane.app)
                        }
                    }

                    RowLayout {
                        visible: pkgShareCard.hasVerifiedPkgbuild
                        Layout.fillWidth: true
                        spacing: theme.space(6)

                        OmButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            compact: true
                            text: qsTr("Inspect / Lint PKGBUILD")
                            onClicked: pane.inspectPkgbuildRequested(pane.app)
                        }

                        OmButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            compact: true
                            enabled: !backend.busy && Boolean(pane.app)
                            text: pane.lastAurExportDir ? qsTr("Open Export Folder") : qsTr("Export AUR Files")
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

                    Text {
                        visible: Boolean(pane.app && pane.app.aurPublishedPkg)
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("Published on AUR: %1 (%2)").arg(pane.app ? (pane.app.aurPublishedPkg || "") : "").arg(pane.app ? (pane.app.aurPublishedVersion || "") : "")
                        color: theme.success
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                    }

                    OmButton {
                        visible: Boolean(pane.app && pane.app.previousPkgPath && !pane.app.missingFromSystem)
                        Layout.fillWidth: true
                        compact: true
                        enabled: !backend.busy && Boolean(pane.app)
                        text: qsTr("Roll Back to Previous Version (%1)").arg(pane.app && pane.app.previousVersion ? pane.app.previousVersion : qsTr("saved"))
                        onClicked: backend.rollbackApp(pane.app.id)
                    }

                    Text {
                        visible: pane.lastAurExportDir.length > 0
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("Exported to: %1").arg(pane.lastAurExportDir)
                        color: theme.success
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        wrapMode: Text.WrapAnywhere
                    }

                    OmButton {
                        visible: pkgShareCard.canConvertLocal
                        Layout.fillWidth: true
                        compact: true
                        primary: true
                        enabled: !backend.busy && Boolean(pane.app)
                        text: qsTr("Convert & Install via pacman")
                        onClicked: backend.convertInstalledToPacman(pane.app.id)
                    }
                }
            }

            // Launch + Open Web/Folder
            RowLayout {
                Layout.fillWidth: true
                spacing: theme.space(8)

                OmButton {
                    Layout.fillWidth: true
                    compact: true
                    enabled: Boolean(pane.app && !pane.app.missingFromSystem)
                    text: qsTr("Launch App")
                    onClicked: backend.launchApp(pane.app.id)
                }

                OmButton {
                    visible: Boolean(pane.app && (pane.app.url || pane.app.binaryPath || pane.app.localPath))
                    compact: true
                    text: (pane.app && pane.app.url) ? qsTr("Web") : qsTr("Folder")
                    onClicked: {
                        if (!pane.app) return
                        if (pane.app.url)
                            backend.openExternalUrl(pane.app.url)
                        else
                            backend.openLocalFolder(pane.app.binaryPath || pane.app.localPath)
                    }
                }
            }

            // Forget (untrack) + Uninstall
            RowLayout {
                Layout.fillWidth: true
                spacing: theme.space(8)

                OmButton {
                    compact: true
                    enabled: !backend.busy && Boolean(pane.app)
                    text: qsTr("Remove from List")
                    onClicked: pane.forgetRequested(pane.app)
                }

                OmButton {
                    Layout.fillWidth: true
                    compact: true
                    urgent: true
                    enabled: !backend.busy && Boolean(pane.app)
                    text: (pane.app && pane.app.missingFromSystem) ? qsTr("Forget") : qsTr("Uninstall")
                    onClicked: pane.uninstallRequested(pane.app)
                }
            }
        }
    }
}
