import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: theme.scrim

    signal dismissed()

    function syncAurFields() {
        const acc = backend.aurAccount
        if (!acc) return
        if (!aurUserField.inputFocus) aurUserField.text = acc.username || ""
        if (!aurNameField.inputFocus) aurNameField.text = acc.maintainerName || ""
        if (!aurEmailField.inputFocus) aurEmailField.text = acc.email || ""
    }

    onVisibleChanged: {
        if (visible) {
            syncAurFields()
            backend.refreshMaintenanceInfo()
        }
    }

    Connections {
        target: backend
        function onAurAccountChanged() {
            overlay.syncAurFields()
        }
    }

    FileDialog {
        id: exportCredsDialog
        title: qsTr("Save AUR Credentials Backup")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("Parcel AUR Credentials (*.json)"), qsTr("All files (*)")]
        onAccepted: backend.exportAurCredentials(selectedFile.toString())
    }

    FileDialog {
        id: importCredsDialog
        title: qsTr("Import AUR Credentials Backup")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Parcel AUR Credentials (*.json)"), qsTr("All files (*)")]
        onAccepted: backend.importAurCredentials(selectedFile.toString())
    }

    function previewYayCommand() {
        const cleanBuild = backend.aurCleanBuild
        const skipDiff = backend.aurSkipDiff
        const skipEdit = backend.aurSkipEdit
        const skipUpgrade = backend.aurSkipUpgradeMenu
        const keepMakeDeps = backend.aurKeepMakeDeps
        const plainLog = backend.plainTextLog

        var parts = ["yay", "-S", "--noconfirm", "--needed"]
        parts.push("--answerclean", cleanBuild ? "All" : "None")
        if (skipDiff)
            parts.push("--answerdiff", "None")
        if (skipEdit)
            parts.push("--answeredit", "None")
        if (skipUpgrade)
            parts.push("--answerupgrade", "None")
        parts.push(keepMakeDeps ? "--noremovemake" : "--removemake")
        if (plainLog)
            parts.push("--color", "never")
        parts.push("--", "aur/<pkg>")
        return parts.join(" ")
    }

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 650)
        height: Math.min(parent.height - 48, sheetCol.implicitHeight + theme.space(36))
        radius: theme.radius
        color: theme.background
        border.color: theme.popupBorder
        border.width: Math.max(1, theme.normalBorderWidth)

        MouseArea { anchors.fill: parent }

        Flickable {
            anchors.fill: parent
            anchors.margins: theme.space(18)
            contentWidth: width
            contentHeight: sheetCol.implicitHeight
            clip: true
            ScrollBar.vertical: OmScrollBar { id: optScroll; policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: sheetCol
                width: parent.width - (optScroll.visible ? theme.space(14) : 0)
                spacing: theme.space(12)

                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: theme.space(3)
                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Parcel & AUR Options")
                            color: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontHeading
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: qsTr("Startup updates, notifications, launcher defaults, and flags passed to yay and pacman.")
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBodySmall
                            wrapMode: Text.Wrap
                        }
                    }
                    OmKeycap {
                        Layout.alignment: Qt.AlignTop
                        keyText: "Esc"
                    }
                }

                component OptionRow: Rectangle {
                    id: optRow
                    property string label: ""
                    property string flagText: ""
                    property string tooltipText: ""
                    property bool checked: false
                    property bool pinnedTip: false
                    signal toggled(bool nextValue)

                    Connections {
                        target: overlay
                        function onVisibleChanged() {
                            if (!overlay.visible)
                                optRow.pinnedTip = false
                        }
                    }

                    Layout.fillWidth: true
                    implicitHeight: rowLayout.implicitHeight + theme.space(14)
                    radius: theme.radius
                    color: rowMouse.containsMouse ? theme.hoverFill : theme.normalFill
                    border.color: rowMouse.containsMouse ? theme.hoverBorder : theme.track
                    border.width: Math.max(1, theme.normalBorderWidth)
                    Behavior on color { ColorAnimation { duration: theme.duration(120) } }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: optRow.toggled(!optRow.checked)
                    }

                    RowLayout {
                        id: rowLayout
                        anchors.fill: parent
                        anchors.leftMargin: theme.space(10)
                        anchors.rightMargin: theme.space(10)
                        anchors.topMargin: theme.space(7)
                        anchors.bottomMargin: theme.space(7)
                        spacing: theme.space(8)

                        OmCheckbox {
                            checked: optRow.checked
                            onToggled: optRow.toggled(!optRow.checked)
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: optRow.label
                            color: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                            elide: Text.ElideRight
                        }

                        OmBadge {
                            visible: optRow.flagText.length > 0
                            text: optRow.flagText
                            tone: "muted"
                        }

                        Rectangle {
                            id: infoBadge
                            implicitWidth: theme.space(20)
                            implicitHeight: theme.space(20)
                            radius: theme.smallRadius
                            color: infoMouse.containsMouse ? theme.hoverFill : theme.normalFill
                            border.color: infoMouse.containsMouse ? theme.accentColor : theme.normalBorder
                            border.width: Math.max(1, theme.normalBorderWidth)

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: "?"
                                color: infoMouse.containsMouse ? theme.accentColor : theme.textDim
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                font.bold: true
                            }

                            MouseArea {
                                id: infoMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.WhatsThisCursor
                                onClicked: function(mouse) {
                                    mouse.accepted = true
                                    optRow.pinnedTip = !optRow.pinnedTip
                                }
                                onExited: optRow.pinnedTip = false
                            }
                        }
                    }

                    ToolTip {
                        id: rowTip
                        parent: infoBadge
                        visible: optRow.pinnedTip || infoMouse.containsMouse || rowMouse.containsMouse
                        delay: (optRow.pinnedTip || infoMouse.containsMouse) ? 80 : 400
                        timeout: -1
                        width: 340
                        padding: theme.space(10)
                        text: optRow.tooltipText

                        contentItem: Text {
                            textFormat: Text.PlainText
                            text: rowTip.text
                            color: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBodySmall
                            wrapMode: Text.WordWrap
                        }

                        background: Rectangle {
                            color: theme.tooltipBackground
                            border.color: theme.tooltipBorder
                            border.width: Math.max(1, theme.normalBorderWidth)
                            radius: theme.radius
                        }
                    }
                }

                // AUR Publishing Account Setup & Credentials Backup
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: theme.space(2)
                    spacing: theme.space(8)

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("AUR Publishing Account (Share Converted Packages)")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: true
                    }

                    Item { Layout.fillWidth: true }

                    OmBadge {
                        text: backend.aurAccount.verified
                              ? qsTr("Verified")
                              : (backend.aurAccountReady ? qsTr("Key Ready") : qsTr("Not Configured"))
                        tone: backend.aurAccount.verified
                              ? "success"
                              : (backend.aurAccountReady ? "warning" : "muted")
                    }
                }

                OmCard {
                    Layout.fillWidth: true
                    implicitHeight: aurSetupCol.implicitHeight + theme.space(20)

                    ColumnLayout {
                        id: aurSetupCol
                        anchors.fill: parent
                        anchors.margins: theme.space(10)
                        spacing: theme.space(9)

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: qsTr("Publish verified converted pacman packages to the AUR so any Arch or Omarchy user can install them. Auto-Setup generates an Ed25519 SSH key, configures ~/.ssh/config, backs up your credentials (mode 0600), copies your public key, and opens aur.archlinux.org/register.")
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.Wrap
                            lineHeight: 1.3
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(10)

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: theme.space(4)
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("AUR Username")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                    font.bold: true
                                }
                                OmTextField {
                                    id: aurUserField
                                    Layout.fillWidth: true
                                    placeholderText: qsTr("e.g. myuser")
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: theme.space(4)
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Maintainer Name")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                    font.bold: true
                                }
                                OmTextField {
                                    id: aurNameField
                                    Layout.fillWidth: true
                                    placeholderText: qsTr("Your Name")
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(4)
                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("Email")
                                color: theme.textDim
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                font.bold: true
                            }
                            OmTextField {
                                id: aurEmailField
                                Layout.fillWidth: true
                                placeholderText: qsTr("you@example.com")
                            }
                        }

                        // Primary Auto-Setup + Save + Test row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(6)

                            OmButton {
                                Layout.fillWidth: true
                                primary: true
                                compact: true
                                text: backend.aurAccount.hasKey
                                      ? qsTr("Auto-Setup / Open AUR Register")
                                      : qsTr("Auto-Setup New AUR Account")
                                onClicked: backend.autoSetupAurAccount(aurUserField.text, aurNameField.text, aurEmailField.text, true)
                            }

                            OmButton {
                                compact: true
                                text: qsTr("Save")
                                onClicked: backend.saveAurAccount(aurUserField.text, aurNameField.text, aurEmailField.text)
                            }

                            OmButton {
                                visible: Boolean(backend.aurAccount.hasKey)
                                compact: true
                                enabled: !backend.aurTestingConnection
                                text: backend.aurTestingConnection ? qsTr("Testing…") : qsTr("Test SSH")
                                onClicked: backend.testAurConnection()
                            }
                        }

                        // SSH Public Key box
                        Rectangle {
                            visible: Boolean(backend.aurAccount.publicKey)
                            Layout.fillWidth: true
                            implicitHeight: pubKeyRow.implicitHeight + theme.space(12)
                            radius: theme.smallRadius
                            color: theme.darkBackground
                            border.color: theme.track
                            border.width: 1

                            RowLayout {
                                id: pubKeyRow
                                anchors.fill: parent
                                anchors.margins: theme.space(6)
                                spacing: theme.space(8)

                                TextEdit {
                                    Layout.fillWidth: true
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    text: backend.aurAccount.publicKey || ""
                                    color: theme.textDim
                                    selectionColor: theme.selectionFill
                                    selectedTextColor: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                }

                                OmButton {
                                    compact: true
                                    text: qsTr("Copy Key")
                                    onClicked: backend.copyAurPublicKey()
                                }
                            }
                        }

                        Text {
                            visible: backend.aurTestStatus.length > 0
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: backend.aurTestStatus
                            color: backend.aurAccount.verified ? theme.success : theme.warning
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.Wrap
                        }

                        // Backup & Import Credentials row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(6)

                            OmButton {
                                compact: true
                                enabled: Boolean(backend.aurAccount.hasKey)
                                text: qsTr("Export Credentials Backup…")
                                onClicked: exportCredsDialog.open()
                            }

                            OmButton {
                                compact: true
                                text: qsTr("Import Credentials…")
                                onClicked: importCredsDialog.open()
                            }

                            OmButton {
                                visible: Boolean(backend.aurAccount.backupPath)
                                compact: true
                                text: qsTr("Show Backup")
                                onClicked: backend.openLocalFolder(backend.aurAccount.backupPath)
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Text {
                            visible: Boolean(backend.aurAccount.backupPath)
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: qsTr("Saved backup (0600, keep private): %1").arg(backend.aurAccount.backupPath || "")
                            color: theme.textFaint
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.WrapAnywhere
                        }
                    }
                }

                // General behavior
                Text {
                    textFormat: Text.PlainText
                    text: qsTr("General & Notifications")
                    color: theme.textDim
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    font.bold: true
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: theme.space(6)

                    OptionRow {
                        label: qsTr("Check for updates on startup")
                        flagText: backend.autoCheckUpdates ? qsTr("on") : qsTr("off")
                        checked: backend.autoCheckUpdates
                        tooltipText: qsTr("Automatically checks tracked apps (repos, AUR, Flathub, GitHub, and local update feeds) in the background when Parcel opens.")
                        onToggled: function(v) { backend.setAutoCheckUpdates(v) }
                    }

                    OptionRow {
                        label: qsTr("Desktop toast notifications")
                        flagText: backend.desktopNotifications ? "notify-send" : qsTr("off")
                        checked: backend.desktopNotifications
                        tooltipText: qsTr("Sends native desktop notifications via notify-send when updates are found or when installs, updates, and uninstalls finish.")
                        onToggled: function(v) { backend.setDesktopNotifications(v) }
                    }

                    OptionRow {
                        label: qsTr("Add installed apps to launcher by default")
                        flagText: backend.defaultAddToMenu ? qsTr("on") : qsTr("off")
                        checked: backend.defaultAddToMenu
                        tooltipText: qsTr("Automatically creates or normalizes a .desktop entry under the inferred XDG category and refreshes desktop caches on install.")
                        onToggled: function(v) { backend.setDefaultAddToMenu(v) }
                    }
                }

                // AUR / yay flags
                Text {
                    Layout.topMargin: theme.space(4)
                    textFormat: Text.PlainText
                    text: qsTr("AUR & Pacman Flags")
                    color: theme.textDim
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    font.bold: true
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: theme.space(6)

                    OptionRow {
                        label: qsTr("Clean build AUR packages")
                        flagText: backend.aurCleanBuild ? "--answerclean All" : "--answerclean None"
                        checked: backend.aurCleanBuild
                        tooltipText: qsTr("Deletes previously cached AUR build files in ~/.cache/yay and downloads a fresh copy before building (--answerclean All). Leave unchecked (--answerclean None) to reuse cached files for faster installs without prompting.")
                        onToggled: function(v) { backend.setAurCleanBuild(v) }
                    }

                    OptionRow {
                        label: qsTr("Skip PKGBUILD diff review")
                        flagText: backend.aurSkipDiff ? "--answerdiff None" : qsTr("yay default")
                        checked: backend.aurSkipDiff
                        tooltipText: qsTr("Automatically skips yay's 'Diffs to show?' prompt (--answerdiff None) since Parcel runs builds in the background without an interactive terminal.")
                        onToggled: function(v) { backend.setAurSkipDiff(v) }
                    }

                    OptionRow {
                        label: qsTr("Skip PKGBUILD edit prompt")
                        flagText: backend.aurSkipEdit ? "--answeredit None" : qsTr("yay default")
                        checked: backend.aurSkipEdit
                        tooltipText: qsTr("Automatically skips yay's 'PKGBUILDs to edit?' prompt (--answeredit None).")
                        onToggled: function(v) { backend.setAurSkipEdit(v) }
                    }

                    OptionRow {
                        label: qsTr("Skip upgrade selection menu")
                        flagText: backend.aurSkipUpgradeMenu ? "--answerupgrade None" : qsTr("yay default")
                        checked: backend.aurSkipUpgradeMenu
                        tooltipText: qsTr("Automatically skips yay's interactive upgrade menu (--answerupgrade None) so AUR updates proceed directly.")
                        onToggled: function(v) { backend.setAurSkipUpgradeMenu(v) }
                    }

                    OptionRow {
                        label: qsTr("Keep build-only dependencies")
                        flagText: backend.aurKeepMakeDeps ? "--noremovemake" : "--removemake"
                        checked: backend.aurKeepMakeDeps
                        tooltipText: qsTr("Keeps makedepends installed after an AUR build (--noremovemake) for faster future builds. Uncheck (--removemake) to remove them afterward.")
                        onToggled: function(v) { backend.setAurKeepMakeDeps(v) }
                    }

                    OptionRow {
                        label: qsTr("Plain text log output")
                        flagText: backend.plainTextLog ? "--color never" : qsTr("raw output")
                        checked: backend.plainTextLog
                        tooltipText: qsTr("Passes --color never and NO_COLOR=1 to yay and pacman, and strips ANSI escape codes from the Activity Log.")
                        onToggled: function(v) { backend.setPlainTextLog(v) }
                    }
                }

                // Arch & Omarchy System Maintenance
                Text {
                    Layout.topMargin: theme.space(4)
                    textFormat: Text.PlainText
                    text: qsTr("Arch & Omarchy Maintenance")
                    color: theme.textDim
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    font.bold: true
                }

                OmCard {
                    Layout.fillWidth: true
                    implicitHeight: maintCol.implicitHeight + theme.space(20)

                    ColumnLayout {
                        id: maintCol
                        anchors.fill: parent
                        anchors.margins: theme.space(10)
                        spacing: theme.space(8)

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.Wrap
                            text: {
                                const m = backend.maintenanceInfo || {}
                                const orph = m.orphanCount || 0
                                const pCache = m.pacmanCacheLabel || "0 B"
                                const yCache = m.yayCacheLabel || "0 B"
                                return qsTr("Orphaned packages: %1  ·  Pacman cache: %2  ·  AUR build cache: %3").arg(orph).arg(pCache).arg(yCache)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(6)

                            OmButton {
                                property bool hasOrphans: Boolean(backend.maintenanceInfo && (backend.maintenanceInfo.orphanCount || 0) > 0)
                                Layout.fillWidth: true
                                compact: true
                                urgent: hasOrphans
                                enabled: hasOrphans && !backend.busy
                                text: qsTr("Remove Orphans (%1)").arg(backend.maintenanceInfo ? (backend.maintenanceInfo.orphanCount || 0) : 0)
                                onClicked: backend.removeOrphanPackages()
                            }

                            OmButton {
                                Layout.fillWidth: true
                                compact: true
                                enabled: !backend.busy
                                text: qsTr("Clean Caches")
                                onClicked: backend.cleanPackageCaches()
                            }

                            OmButton {
                                visible: Boolean(backend.maintenanceInfo && backend.maintenanceInfo.snapperAvailable)
                                Layout.fillWidth: true
                                compact: true
                                enabled: !backend.busy
                                text: qsTr("Create Snapshot")
                                onClicked: backend.createSystemSnapshot()
                            }
                        }
                    }
                }

                // Live command preview
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cmdPreviewLbl.implicitHeight + theme.space(16)
                    radius: theme.radius
                    color: theme.darkBackground
                    border.color: theme.track
                    border.width: 1

                    Text {
                        id: cmdPreviewLbl
                        anchors.fill: parent
                        anchors.margins: theme.space(8)
                        textFormat: Text.PlainText
                        text: "$ " + overlay.previewYayCommand()
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        wrapMode: Text.WrapAnywhere
                    }
                }

                // Footer buttons
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: theme.space(2)

                    OmButton {
                        compact: true
                        text: qsTr("Reset Defaults")
                        onClicked: backend.resetAurOptions()
                    }

                    Item { Layout.fillWidth: true }

                    OmButton {
                        primary: true
                        compact: true
                        text: qsTr("Done")
                        onClicked: overlay.dismissed()
                    }
                }
            }
        }
    }
}
