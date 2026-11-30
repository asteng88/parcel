import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: Qt.rgba(0.03, 0.03, 0.05, 0.84)

    signal dismissed()

    function syncAurFields() {
        const acc = backend.aurAccount
        if (!acc) return
        if (!aurUserField.activeFocus) aurUserField.text = acc.username || ""
        if (!aurNameField.activeFocus) aurNameField.text = acc.maintainerName || ""
        if (!aurEmailField.activeFocus) aurEmailField.text = acc.email || ""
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
        width: Math.min(parent.width - 48, 640)
        height: Math.min(parent.height - 48, sheetCol.implicitHeight + 40)
        radius: theme.radius
        color: "#16161c"
        border.color: "#2c2c38"
        border.width: 1

        MouseArea { anchors.fill: parent }

        Flickable {
            anchors.fill: parent
            anchors.margins: 20
            contentWidth: width
            contentHeight: sheetCol.implicitHeight
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: sheetCol
                width: parent.width
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Label {
                            text: qsTr("Parcel & AUR Options")
                            color: "#f4f4f8"
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Startup updates, notifications, launcher defaults, and flags passed to yay and pacman.")
                            color: "#8c8ca0"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }
                    Label {
                        Layout.alignment: Qt.AlignTop
                        text: "Esc"
                        color: "#808092"
                        font.pixelSize: 12
                        font.family: "monospace"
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
                    implicitHeight: rowLayout.implicitHeight + 16
                    radius: Math.min(6, theme.radius)
                    color: rowMouse.containsMouse ? "#1e1e27" : "#1a1a22"
                    border.color: rowMouse.containsMouse ? "#38384a" : "#282834"
                    border.width: 1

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
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        spacing: 10

                        Rectangle {
                            implicitWidth: 18
                            implicitHeight: 18
                            radius: Math.min(4, theme.radius)
                            color: optRow.checked ? theme.accent : "#121218"
                            border.color: optRow.checked ? theme.accent : "#46465a"
                            border.width: 1.5

                            Label {
                                anchors.centerIn: parent
                                visible: optRow.checked
                                text: "✓"
                                color: theme.accentForeground
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: optRow.label
                            color: "#ececf4"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            visible: optRow.flagText.length > 0
                            implicitWidth: flagLbl.implicitWidth + 12
                            implicitHeight: 22
                            radius: Math.min(4, theme.radius)
                            color: "#22222e"
                            border.color: "#323244"
                            border.width: 1

                            Label {
                                id: flagLbl
                                anchors.centerIn: parent
                                text: optRow.flagText
                                color: "#a8b2cc"
                                font.pixelSize: 11
                                font.family: "monospace"
                            }
                        }

                        Rectangle {
                            id: infoBadge
                            implicitWidth: 20
                            implicitHeight: 20
                            radius: 10
                            color: infoMouse.containsMouse ? theme.accent : "#252532"
                            border.color: infoMouse.containsMouse ? theme.accent : "#3a3a4c"
                            border.width: 1

                            Label {
                                anchors.centerIn: parent
                                text: "?"
                                color: infoMouse.containsMouse ? theme.accentForeground : "#b8b8cc"
                                font.pixelSize: 11
                                font.weight: Font.Bold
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
                        padding: 10
                        text: optRow.tooltipText

                        contentItem: Label {
                            text: rowTip.text
                            color: "#ececf4"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        background: Rectangle {
                            color: "#20202b"
                            border.color: "#3e3e52"
                            border.width: 1
                            radius: Math.min(6, theme.radius)
                        }
                    }
                }

                // AUR Publishing Account Setup & Credentials Backup
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    spacing: 8

                    Label {
                        text: qsTr("AUR Publishing Account (Share Converted Packages)")
                        color: "#9a9ab0"
                        font.pixelSize: 11
                        font.weight: Font.Bold
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        implicitWidth: aurStatusPillLbl.implicitWidth + 12
                        implicitHeight: 20
                        radius: Math.min(4, theme.radius)
                        color: backend.aurAccount.verified
                               ? "#1c2e20"
                               : (backend.aurAccountReady ? "#2b2517" : "#22222c")
                        Label {
                            id: aurStatusPillLbl
                            anchors.centerIn: parent
                            text: backend.aurAccount.verified
                                  ? qsTr("Verified")
                                  : (backend.aurAccountReady ? qsTr("Key Ready") : qsTr("Not Configured"))
                            color: backend.aurAccount.verified
                                   ? "#8ce09b"
                                   : (backend.aurAccountReady ? "#e6c878" : "#9898aa")
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: aurSetupCol.implicitHeight + 22
                    radius: Math.min(6, theme.radius)
                    color: "#1a1a22"
                    border.color: "#2b2b38"
                    border.width: 1

                    ColumnLayout {
                        id: aurSetupCol
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 9

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Publish verified converted pacman packages to the AUR so any Arch or Omarchy user can install them. Auto-Setup generates an Ed25519 SSH key, configures ~/.ssh/config, backs up your credentials (mode 0600), copies your public key, and opens aur.archlinux.org/register.")
                            color: "#9aa0b4"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            lineHeight: 1.3
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: 4
                                Label { text: qsTr("AUR Username"); color: "#b6b8ca"; font.pixelSize: 11 }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: Math.min(4, theme.radius)
                                    color: "#101015"
                                    border.color: aurUserField.activeFocus ? theme.accent : "#2c2c38"
                                    border.width: 1
                                    clip: true

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.IBeamCursor
                                        onClicked: aurUserField.forceActiveFocus()
                                    }

                                    TextInput {
                                        id: aurUserField
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        verticalAlignment: TextInput.AlignVCenter
                                        color: "#f2f2f8"
                                        selectionColor: theme.accent
                                        selectedTextColor: theme.accentForeground
                                        font.pixelSize: 12
                                        selectByMouse: true
                                        clip: true
                                        Text {
                                            anchors.fill: parent
                                            verticalAlignment: Text.AlignVCenter
                                            visible: aurUserField.text.length === 0
                                            text: qsTr("e.g. myuser")
                                            color: "#5f6072"
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: 4
                                Label { text: qsTr("Maintainer Name"); color: "#b6b8ca"; font.pixelSize: 11 }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: Math.min(4, theme.radius)
                                    color: "#101015"
                                    border.color: aurNameField.activeFocus ? theme.accent : "#2c2c38"
                                    border.width: 1
                                    clip: true

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.IBeamCursor
                                        onClicked: aurNameField.forceActiveFocus()
                                    }

                                    TextInput {
                                        id: aurNameField
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        verticalAlignment: TextInput.AlignVCenter
                                        color: "#f2f2f8"
                                        selectionColor: theme.accent
                                        selectedTextColor: theme.accentForeground
                                        font.pixelSize: 12
                                        selectByMouse: true
                                        clip: true
                                        Text {
                                            anchors.fill: parent
                                            verticalAlignment: Text.AlignVCenter
                                            visible: aurNameField.text.length === 0
                                            text: qsTr("Your Name")
                                            color: "#5f6072"
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label { text: qsTr("Email"); color: "#b6b8ca"; font.pixelSize: 11 }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                radius: Math.min(4, theme.radius)
                                color: "#101015"
                                border.color: aurEmailField.activeFocus ? theme.accent : "#2c2c38"
                                border.width: 1
                                clip: true

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.IBeamCursor
                                    onClicked: aurEmailField.forceActiveFocus()
                                }

                                TextInput {
                                    id: aurEmailField
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: "#f2f2f8"
                                    selectionColor: theme.accent
                                    selectedTextColor: theme.accentForeground
                                    font.pixelSize: 12
                                    selectByMouse: true
                                    clip: true
                                    Text {
                                        anchors.fill: parent
                                        verticalAlignment: Text.AlignVCenter
                                        visible: aurEmailField.text.length === 0
                                        text: qsTr("you@example.com")
                                        color: "#5f6072"
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }

                        // Primary Auto-Setup + Save + Test + Copy row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 34
                                radius: theme.radius
                                color: theme.accent
                                opacity: autoSetupMouse.containsMouse ? 0.9 : 1.0

                                Label {
                                    anchors.centerIn: parent
                                    text: backend.aurAccount.hasKey
                                          ? qsTr("Auto-Setup / Open AUR Register")
                                          : qsTr("Auto-Setup New AUR Account")
                                    color: theme.accentForeground
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }

                                MouseArea {
                                    id: autoSetupMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.autoSetupAurAccount(aurUserField.text, aurNameField.text, aurEmailField.text, true)
                                }
                            }

                            Rectangle {
                                implicitWidth: saveProfLbl.implicitWidth + 16
                                implicitHeight: 34
                                radius: theme.radius
                                color: saveProfMouse.containsMouse ? "#282834" : "#20202a"
                                border.color: "#323242"
                                border.width: 1
                                Label {
                                    id: saveProfLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Save")
                                    color: "#dcdce8"
                                    font.pixelSize: 12
                                }
                                MouseArea {
                                    id: saveProfMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.saveAurAccount(aurUserField.text, aurNameField.text, aurEmailField.text)
                                }
                            }

                            Rectangle {
                                visible: Boolean(backend.aurAccount.hasKey)
                                implicitWidth: testConnLbl.implicitWidth + 16
                                implicitHeight: 34
                                radius: theme.radius
                                color: testConnMouse.containsMouse ? "#283630" : "#1d2724"
                                border.color: "#355046"
                                border.width: 1
                                Label {
                                    id: testConnLbl
                                    anchors.centerIn: parent
                                    text: backend.aurTestingConnection ? qsTr("Testing…") : qsTr("Test SSH")
                                    color: "#a8e6c0"
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    id: testConnMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !backend.aurTestingConnection
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.testAurConnection()
                                }
                            }
                        }

                        // SSH Public Key box (when generated or imported)
                        Rectangle {
                            visible: Boolean(backend.aurAccount.publicKey)
                            Layout.fillWidth: true
                            implicitHeight: pubKeyRow.implicitHeight + 12
                            radius: Math.min(4, theme.radius)
                            color: "#0e0e13"
                            border.color: "#252531"
                            border.width: 1

                            RowLayout {
                                id: pubKeyRow
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 8

                                TextEdit {
                                    Layout.fillWidth: true
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    text: backend.aurAccount.publicKey || ""
                                    color: "#8e9ab6"
                                    font.family: "monospace"
                                    font.pixelSize: 10
                                }

                                Rectangle {
                                    implicitWidth: copyKeyLbl.implicitWidth + 14
                                    implicitHeight: 26
                                    radius: Math.min(4, theme.radius)
                                    color: copyKeyMouse.containsMouse ? "#2c2c3c" : "#22222e"
                                    border.color: "#363648"
                                    border.width: 1
                                    Label {
                                        id: copyKeyLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Copy Key")
                                        color: "#dcdce8"
                                        font.pixelSize: 11
                                    }
                                    MouseArea {
                                        id: copyKeyMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.copyAurPublicKey()
                                    }
                                }
                            }
                        }

                        Label {
                            visible: backend.aurTestStatus.length > 0
                            Layout.fillWidth: true
                            text: backend.aurTestStatus
                            color: backend.aurAccount.verified ? "#8ce09b" : "#d8be7c"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        // Backup & Import Credentials row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                implicitWidth: expCredLbl.implicitWidth + 16
                                implicitHeight: 30
                                radius: theme.radius
                                color: expCredMouse.containsMouse ? "#282834" : "#1e1e27"
                                border.color: "#323242"
                                border.width: 1
                                opacity: backend.aurAccount.hasKey ? 1.0 : 0.45
                                Label {
                                    id: expCredLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Export Credentials Backup…")
                                    color: "#d4d4e4"
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    id: expCredMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: Boolean(backend.aurAccount.hasKey)
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: exportCredsDialog.open()
                                }
                            }

                            Rectangle {
                                implicitWidth: impCredLbl.implicitWidth + 16
                                implicitHeight: 30
                                radius: theme.radius
                                color: impCredMouse.containsMouse ? "#282834" : "#1e1e27"
                                border.color: "#323242"
                                border.width: 1
                                Label {
                                    id: impCredLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Import Credentials…")
                                    color: "#d4d4e4"
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    id: impCredMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: importCredsDialog.open()
                                }
                            }

                            Rectangle {
                                visible: Boolean(backend.aurAccount.backupPath)
                                implicitWidth: openBkLbl.implicitWidth + 14
                                implicitHeight: 30
                                radius: theme.radius
                                color: openBkMouse.containsMouse ? "#282834" : "#1e1e27"
                                border.color: "#323242"
                                border.width: 1
                                Label {
                                    id: openBkLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Show Backup")
                                    color: "#a8b2cc"
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    id: openBkMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.openLocalFolder(backend.aurAccount.backupPath)
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Label {
                            visible: Boolean(backend.aurAccount.backupPath)
                            Layout.fillWidth: true
                            text: qsTr("Saved backup (0600, keep private): %1").arg(backend.aurAccount.backupPath || "")
                            color: "#7c8498"
                            font.family: "monospace"
                            font.pixelSize: 10
                            wrapMode: Text.WrapAnywhere
                        }
                    }
                }

                // General behavior
                Label {
                    text: qsTr("General & Notifications")
                    color: "#9a9ab0"
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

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
                Label {
                    Layout.topMargin: 4
                    text: qsTr("AUR & Pacman Flags")
                    color: "#9a9ab0"
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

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
                Label {
                    Layout.topMargin: 4
                    text: qsTr("Arch & Omarchy Maintenance")
                    color: "#9a9ab0"
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: maintCol.implicitHeight + 20
                    radius: Math.min(6, theme.radius)
                    color: "#1a1a22"
                    border.color: "#2b2b38"
                    border.width: 1

                    ColumnLayout {
                        id: maintCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        Label {
                            Layout.fillWidth: true
                            color: "#9aa0b4"
                            font.pixelSize: 11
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
                            spacing: 6

                            Rectangle {
                                property bool hasOrphans: Boolean(backend.maintenanceInfo && (backend.maintenanceInfo.orphanCount || 0) > 0)
                                Layout.fillWidth: true
                                implicitHeight: 32
                                radius: theme.radius
                                color: orphMouse.containsMouse && hasOrphans && !backend.busy ? "#3a2228" : "#221a1e"
                                border.color: hasOrphans ? "#5c2e38" : "#2d2d38"
                                border.width: 1
                                opacity: hasOrphans && !backend.busy ? 1.0 : 0.5

                                Label {
                                    anchors.centerIn: parent
                                    text: qsTr("Remove Orphans (%1)").arg(backend.maintenanceInfo ? (backend.maintenanceInfo.orphanCount || 0) : 0)
                                    color: parent.hasOrphans ? "#f2a4b0" : "#88889c"
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }

                                MouseArea {
                                    id: orphMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: parent.hasOrphans && !backend.busy
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: backend.removeOrphanPackages()
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 32
                                radius: theme.radius
                                color: cacheMouse.containsMouse && !backend.busy ? "#282834" : "#1e1e27"
                                border.color: "#323242"
                                border.width: 1
                                opacity: !backend.busy ? 1.0 : 0.5

                                Label {
                                    anchors.centerIn: parent
                                    text: qsTr("Clean Caches")
                                    color: "#dcdce8"
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }

                                MouseArea {
                                    id: cacheMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !backend.busy
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.cleanPackageCaches()
                                }
                            }

                            Rectangle {
                                visible: Boolean(backend.maintenanceInfo && backend.maintenanceInfo.snapperAvailable)
                                Layout.fillWidth: true
                                implicitHeight: 32
                                radius: theme.radius
                                color: snapMouse.containsMouse && !backend.busy ? "#24342d" : "#1a2621"
                                border.color: "#345245"
                                border.width: 1
                                opacity: !backend.busy ? 1.0 : 0.5

                                Label {
                                    anchors.centerIn: parent
                                    text: qsTr("Create Snapshot")
                                    color: "#a8e6c0"
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }

                                MouseArea {
                                    id: snapMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !backend.busy
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.createSystemSnapshot()
                                }
                            }
                        }
                    }
                }

                // Live command preview
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cmdPreviewLbl.implicitHeight + 16
                    radius: Math.min(6, theme.radius)
                    color: "#0e0e13"
                    border.color: "#252531"
                    border.width: 1

                    Label {
                        id: cmdPreviewLbl
                        anchors.fill: parent
                        anchors.margins: 8
                        text: "$ " + overlay.previewYayCommand()
                        color: "#8e96ae"
                        font.family: "monospace"
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                    }
                }

                // Footer buttons
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 2

                    Rectangle {
                        implicitWidth: resetLbl.implicitWidth + 20
                        implicitHeight: 32
                        radius: theme.radius
                        color: resetMouse.containsMouse ? "#262632" : "#1d1d26"
                        border.color: "#323242"
                        border.width: 1

                        Label {
                            id: resetLbl
                            anchors.centerIn: parent
                            text: qsTr("Reset Defaults")
                            color: "#c8c8d8"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: resetMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.resetAurOptions()
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        implicitWidth: doneLbl.implicitWidth + 28
                        implicitHeight: 32
                        radius: theme.radius
                        color: theme.accent
                        opacity: doneMouse.containsMouse ? 0.9 : 1.0

                        Label {
                            id: doneLbl
                            anchors.centerIn: parent
                            text: qsTr("Done")
                            color: theme.accentForeground
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: doneMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: overlay.dismissed()
                        }
                    }
                }
            }
        }
    }
}
