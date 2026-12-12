import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "modernrust"

Item {
    id: root

    signal backRequested()

    property bool showToken: false
    property var selectedChroots: []

    function syncCoprFields() {
        const acc = backend.coprAccount
        if (!acc) return
        usernameField.text = acc.username || ""
        loginField.text = acc.login || ""
        tokenField.text = acc.token || ""
        coprUrlField.text = acc.coprUrl || "https://copr.fedorainfracloud.org"
        projectField.text = acc.defaultProject || "parcel-apps"
        maintNameField.text = acc.maintainerName || ""
        maintEmailField.text = acc.maintainerEmail || ""
        selectedChroots = acc.chroots ? acc.chroots.slice() : []
    }

    function toggleChroot(name) {
        let next = selectedChroots.slice()
        const idx = next.indexOf(name)
        if (idx >= 0) {
            if (next.length > 1)
                next.splice(idx, 1)
        } else {
            next.push(name)
        }
        selectedChroots = next
    }

    function previewDnfCommand() {
        var parts = [backend.maintenanceInfo.dnfBinary || "dnf5", "install", "-y"]
        if (backend.dnfBestAvailable)
            parts.push("--best")
        if (backend.dnfSkipBroken)
            parts.push("--skip-broken")
        if (backend.plainTextLog)
            parts.push("--setopt=color=never")
        parts.push("<pkg>")
        return parts.join(" ")
    }

    onVisibleChanged: {
        if (visible) {
            if (Object.keys(backend.maintenanceInfo).length === 0)
                backend.refreshMaintenanceInfo()
            syncCoprFields()
        }
    }

    Connections {
        target: backend
        function onCoprAccountChanged() {
            root.syncCoprFields()
        }
    }

    Component.onCompleted: syncCoprFields()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Settings page subheader
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: theme.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 12

                ModernIcon {
                    name: "settings"
                    size: 18
                    color: theme.accent
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Label {
                        text: qsTr("Settings")
                        color: theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Label {
                        text: qsTr("Appearance, background updates, DNF transaction flags, and Developer Mode")
                        color: theme.textMuted
                        font.pixelSize: 11
                    }
                }

                ModernButton {
                    text: qsTr("Reset Defaults")
                    variant: "outline"
                    iconName: "rotate_ccw"
                    compact: true
                    onClicked: {
                        backend.resetOptions()
                        theme.setPreset("system")
                        theme.setRadius(8)
                    }
                }

                ModernButton {
                    text: qsTr("Done")
                    variant: "filled"
                    role: "primary"
                    iconName: "check"
                    compact: true
                    onClicked: root.backRequested()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.divider
            }
        }

        // Scrollable Settings Body
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: settingsCol.implicitHeight + 40
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: settingsCol
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 20
                width: Math.min(parent.width - 40, 860)
                spacing: 16

                // 1. Appearance & ModernRust Theme
                SectionCard {
                    Layout.fillWidth: true
                    title: qsTr("Appearance & ModernRust Theme")
                    iconName: "sparkles"
                    badgeText: theme.presetDisplayName(theme.preset)
                    badgeRole: "primary"

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        ModernIcon {
                            name: theme.isDark ? "moon" : "sun"
                            size: 16
                            color: theme.accent
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                text: qsTr("Dark Mode")
                                color: theme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            Label {
                                text: qsTr("Switch between Light and Dark ModernRust palettes (Shortcut: T)")
                                color: theme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        FluentSwitch {
                            checked: theme.isDark
                            onToggled: function(dark) { theme.setDarkMode(dark) }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.divider
                    }

                    Label {
                        text: qsTr("Theme Presets")
                        color: theme.textMuted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: theme.availablePresets
                            delegate: ModernChip {
                                required property string modelData
                                text: theme.presetDisplayName(modelData)
                                swatchColor: theme.presetSwatch(modelData)
                                selected: theme.preset === modelData
                                onClicked: theme.setPreset(modelData)
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Layout.topMargin: 2

                        Label {
                            text: qsTr("Corner Radius")
                            color: theme.textMuted
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        Repeater {
                            model: [0, 4, 8, 12]
                            delegate: ModernChip {
                                required property int modelData
                                compact: true
                                text: modelData === 0 ? qsTr("Sharp") : (modelData + "px")
                                selected: theme.radius === modelData
                                onClicked: theme.setRadius(modelData)
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }
                }

                // 2. Updates & Notifications
                SectionCard {
                    Layout.fillWidth: true
                    title: qsTr("Updates & Notifications")
                    iconName: "refresh"

                    component SwitchRow: RowLayout {
                        id: sRow
                        property string label: ""
                        property string flagText: ""
                        property bool checked: false
                        signal toggled(bool nextValue)

                        Layout.fillWidth: true
                        spacing: 10

                        Label {
                            Layout.fillWidth: true
                            text: sRow.label
                            color: theme.text
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }

                        ModernBadge {
                            visible: sRow.flagText.length > 0
                            text: sRow.flagText
                            role: "neutral"
                            compact: true
                        }

                        FluentSwitch {
                            checked: sRow.checked
                            onToggled: function(v) { sRow.toggled(v) }
                        }
                    }

                    SwitchRow {
                        label: qsTr("Check for updates on startup (non-blocking background)")
                        flagText: "auto"
                        checked: backend.autoCheckUpdates
                        onToggled: function(v) { backend.setAutoCheckUpdates(v) }
                    }

                    SwitchRow {
                        label: qsTr("Desktop toast notifications")
                        flagText: "notify-send"
                        checked: backend.desktopNotifications
                        onToggled: function(v) { backend.setDesktopNotifications(v) }
                    }

                    SwitchRow {
                        label: qsTr("Add installed apps to launcher by default")
                        flagText: ".desktop"
                        checked: backend.defaultAddToMenu
                        onToggled: function(v) { backend.setDefaultAddToMenu(v) }
                    }

                    SwitchRow {
                        label: qsTr("Skip Flatpak during combined updates")
                        flagText: "--no-flatpak"
                        checked: backend.skipFlatpakUpdates
                        onToggled: function(v) { backend.setSkipFlatpakUpdates(v) }
                    }

                    SwitchRow {
                        label: qsTr("Skip AppImage during combined updates")
                        flagText: "--no-appimage"
                        checked: backend.skipAppImageUpdates
                        onToggled: function(v) { backend.setSkipAppImageUpdates(v) }
                    }
                }

                // 3. DNF Transaction Flags
                SectionCard {
                    Layout.fillWidth: true
                    title: qsTr("DNF Transaction Flags")
                    iconName: "sliders"

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Prefer newest available package version")
                            color: theme.text
                            font.pixelSize: 13
                        }
                        ModernBadge { text: "--best"; role: "neutral"; compact: true }
                        FluentSwitch {
                            checked: backend.dnfBestAvailable
                            onToggled: function(v) { backend.setDnfBestAvailable(v) }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Skip packages with broken dependencies")
                            color: theme.text
                            font.pixelSize: 13
                        }
                        ModernBadge { text: "--skip-broken"; role: "neutral"; compact: true }
                        FluentSwitch {
                            checked: backend.dnfSkipBroken
                            onToggled: function(v) { backend.setDnfSkipBroken(v) }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Plain-text command log")
                            color: theme.text
                            font.pixelSize: 13
                        }
                        ModernBadge { text: "color=never"; role: "neutral"; compact: true }
                        FluentSwitch {
                            checked: backend.plainTextLog
                            onToggled: function(v) { backend.setPlainTextLog(v) }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: cmdLbl.implicitHeight + 16
                        radius: theme.radiusMd
                        color: theme.bg
                        border.color: theme.border
                        border.width: 1

                        Label {
                            id: cmdLbl
                            anchors.fill: parent
                            anchors.margins: 8
                            text: "$ " + root.previewDnfCommand()
                            color: theme.accent
                            font.pixelSize: 11
                            font.family: "monospace"
                            wrapMode: Text.WrapAnywhere
                        }
                    }
                }

                // 4. Developer Mode & Fedora COPR RPM Repository Registration
                SectionCard {
                    Layout.fillWidth: true
                    title: qsTr("Developer Mode")
                    subtitle: qsTr("Register and publish your applications to a public Fedora COPR RPM repository so other Fedora users can install them via DNF.")
                    iconName: "file_code"
                    badgeText: backend.developerMode ? qsTr("Enabled") : qsTr("Off")
                    badgeRole: backend.developerMode ? "primary" : "neutral"
                    border.color: backend.developerMode ? theme.accentBorder : theme.border

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Enable Developer Mode")
                                color: theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Default is off. When enabled, Parcel remembers your preference and unlocks Fedora COPR RPM repository registration, saved credentials, and 1-click publishing.")
                                color: theme.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                        }

                        FluentSwitch {
                            checked: backend.developerMode
                            onToggled: function(v) { backend.setDeveloperMode(v) }
                        }
                    }

                    // Expanded Developer Mode Tools (only shown when Developer Mode is ON)
                    ColumnLayout {
                        visible: backend.developerMode
                        Layout.fillWidth: true
                        spacing: 14

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: theme.divider
                        }

                        // Status & Registration Onboarding Row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: qsTr("Fedora COPR Account & Credentials")
                                color: theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            ModernBadge {
                                role: backend.coprAccount.verified
                                      ? "success"
                                      : (backend.coprAccount.hasCredentials ? "info" : "warning")
                                iconName: backend.coprAccount.verified ? "circle_check" : "shield"
                                text: backend.coprAccount.verified
                                      ? qsTr("Verified (%1)").arg(backend.coprAccount.username || "")
                                      : (backend.coprAccount.hasCredentials ? qsTr("Saved (Untested)") : qsTr("Not Registered"))
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Not registered yet? Create a free Fedora Account, copy your COPR API block from copr.fedorainfracloud.org/api/, and save it here. Credentials are saved with owner-only 0600 permissions to ~/.config/copr and Parcel's profile.")
                            color: theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            lineHeight: 1.35
                        }

                        // Quick Register / Token / Import buttons
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            ModernButton {
                                text: qsTr("1. Register Fedora Account")
                                variant: "outline"
                                iconName: "external_link"
                                compact: true
                                onClicked: backend.openFedoraAccountRegistration()
                            }

                            ModernButton {
                                text: qsTr("2. Get COPR API Token")
                                variant: "outline"
                                iconName: "lock"
                                compact: true
                                onClicked: backend.openCoprApiTokenPage()
                            }

                            ModernButton {
                                text: qsTr("Import ~/.config/copr or Backup…")
                                variant: "outline"
                                iconName: "folder"
                                compact: true
                                onClicked: importCoprDialog.open()
                            }
                        }

                        // Quick paste box for ~/.config/copr block
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: pasteCol.implicitHeight + 20
                            radius: theme.radiusMd
                            color: theme.surfaceAlt
                            border.color: theme.border
                            border.width: 1

                            ColumnLayout {
                                id: pasteCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Quick Paste from copr.fedorainfracloud.org/api/")
                                        color: theme.textMuted
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                    }
                                    ModernButton {
                                        text: qsTr("Parse & Auto-Fill")
                                        variant: "outline"
                                        role: "primary"
                                        compact: true
                                        enabled: coprPasteArea.text.trim().length > 0
                                        onClicked: {
                                            const parsed = backend.parseCoprConfigBlock(coprPasteArea.text)
                                            if (parsed.username) usernameField.text = parsed.username
                                            if (parsed.login) loginField.text = parsed.login
                                            if (parsed.token) tokenField.text = parsed.token
                                            if (parsed.coprUrl) coprUrlField.text = parsed.coprUrl
                                            coprPasteArea.text = ""
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 74
                                    radius: theme.radiusSm
                                    color: theme.inputBg
                                    border.color: coprPasteArea.activeFocus ? theme.accent : theme.inputBorder
                                    border.width: coprPasteArea.activeFocus ? 2 : 1
                                    clip: true

                                    Text {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        visible: coprPasteArea.text.length === 0
                                        text: "[copr-cli]\nlogin = ...\nusername = ...\ntoken = ...\ncopr_url = https://copr.fedorainfracloud.org"
                                        color: theme.textFaint
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                    }

                                    Flickable {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        contentWidth: width
                                        contentHeight: coprPasteArea.implicitHeight
                                        clip: true

                                        TextEdit {
                                            id: coprPasteArea
                                            width: parent.width
                                            color: theme.text
                                            selectionColor: theme.accent
                                            selectedTextColor: theme.accentForeground
                                            font.family: "monospace"
                                            font.pixelSize: 11
                                            selectByMouse: true
                                            wrapMode: TextEdit.WrapAnywhere
                                        }
                                    }
                                }
                            }
                        }

                        component FluentField: Rectangle {
                            id: ff
                            property alias text: ffInput.text
                            property string placeholder: ""
                            property bool monospace: false
                            property bool passwordMode: false

                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
                            radius: theme.radiusMd
                            color: theme.inputBg
                            border.color: ffInput.activeFocus ? theme.accent : theme.inputBorder
                            border.width: ffInput.activeFocus ? 2 : 1

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.IBeamCursor
                                onClicked: ffInput.forceActiveFocus()
                            }

                            Item {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                clip: true

                                Text {
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    visible: ffInput.text.length === 0
                                    text: ff.placeholder
                                    color: theme.textFaint
                                    font.family: ff.monospace ? "monospace" : ""
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }

                                TextInput {
                                    id: ffInput
                                    anchors.fill: parent
                                    verticalAlignment: TextInput.AlignVCenter
                                    echoMode: ff.passwordMode ? TextInput.Password : TextInput.Normal
                                    color: theme.text
                                    selectionColor: theme.accent
                                    selectedTextColor: theme.accentForeground
                                    font.family: ff.monospace ? "monospace" : ""
                                    font.pixelSize: 12
                                    selectByMouse: true
                                }
                            }
                        }

                        // Credentials Form Grid
                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 12
                            rowSpacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label { text: qsTr("Fedora Username (COPR Owner)"); color: theme.textMuted; font.pixelSize: 11 }
                                FluentField {
                                    id: usernameField
                                    placeholder: qsTr("e.g. asteng88")
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label { text: qsTr("COPR API Login"); color: theme.textMuted; font.pixelSize: 11 }
                                FluentField {
                                    id: loginField
                                    monospace: true
                                    placeholder: qsTr("API login ID from /api/")
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("COPR API Token"); color: theme.textMuted; font.pixelSize: 11; Layout.fillWidth: true }
                                    ModernButton {
                                        text: root.showToken ? qsTr("Hide") : qsTr("Show")
                                        variant: "ghost"
                                        compact: true
                                        onClicked: root.showToken = !root.showToken
                                    }
                                }
                                FluentField {
                                    id: tokenField
                                    monospace: true
                                    passwordMode: !root.showToken
                                    placeholder: qsTr("API token from /api/")
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label { text: qsTr("COPR Server URL"); color: theme.textMuted; font.pixelSize: 11 }
                                FluentField {
                                    id: coprUrlField
                                    monospace: true
                                    placeholder: "https://copr.fedorainfracloud.org"
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label { text: qsTr("Default COPR Repository Name"); color: theme.textMuted; font.pixelSize: 11 }
                                FluentField {
                                    id: projectField
                                    monospace: true
                                    placeholder: "parcel-apps"
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label { text: qsTr("Maintainer Name & Email (optional)"); color: theme.textMuted; font.pixelSize: 11 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    FluentField {
                                        id: maintNameField
                                        placeholder: qsTr("Your Name")
                                    }
                                    FluentField {
                                        id: maintEmailField
                                        placeholder: qsTr("you@example.com")
                                    }
                                }
                            }
                        }

                        // Target Fedora Chroots selector
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                text: qsTr("Default Target Fedora Chroots")
                                color: theme.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: backend.availableCoprChroots
                                    delegate: ModernChip {
                                        required property string modelData
                                        compact: true
                                        text: modelData
                                        selected: root.selectedChroots.indexOf(modelData) >= 0
                                        onClicked: root.toggleChroot(modelData)
                                    }
                                }
                            }
                        }

                        // Live Test Status
                        Label {
                            visible: backend.coprTestStatus.length > 0
                            Layout.fillWidth: true
                            text: backend.coprTestStatus
                            color: backend.coprAccount.verified ? theme.success : theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        // Save / Test / Register Repo / Export / Clear action row
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            ModernButton {
                                text: qsTr("Save Credentials")
                                variant: "filled"
                                role: "primary"
                                iconName: "check"
                                onClicked: backend.saveCoprAccount(
                                    usernameField.text,
                                    loginField.text,
                                    tokenField.text,
                                    coprUrlField.text,
                                    projectField.text,
                                    root.selectedChroots,
                                    maintNameField.text,
                                    maintEmailField.text
                                )
                            }

                            ModernButton {
                                text: backend.coprTestingConnection ? qsTr("Testing…") : qsTr("Test Connection")
                                variant: "outline"
                                iconName: "shield"
                                enabled: !backend.coprTestingConnection && backend.coprAccount.hasCredentials
                                onClicked: backend.testCoprConnection()
                            }

                            ModernButton {
                                text: qsTr("Register COPR Repo")
                                variant: "outline"
                                role: "primary"
                                iconName: "sparkles"
                                enabled: !backend.busy && backend.coprAccount.hasCredentials && projectField.text.trim().length > 0
                                onClicked: backend.createCoprProject(projectField.text, root.selectedChroots)
                            }

                            ModernButton {
                                text: qsTr("Export Backup")
                                variant: "outline"
                                iconName: "download"
                                enabled: backend.coprAccount.hasCredentials
                                onClicked: exportCoprDialog.open()
                            }

                            ModernButton {
                                visible: backend.coprAccount.hasCredentials
                                text: qsTr("Clear")
                                variant: "outline"
                                role: "danger"
                                iconName: "trash"
                                onClicked: backend.clearCoprAccount(false)
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: theme.divider
                        }

                        // Direct Publish Any Local .src.rpm / .spec / .AppImage / .deb / Archive
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Label {
                                    text: qsTr("Publish Any Local Package or .spec to Fedora COPR")
                                    color: theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Upload an .src.rpm, RPM .spec, .AppImage, .deb, .flatpak, or Linux archive directly to %1/%2 so other Fedora users can install it with dnf.")
                                          .arg(usernameField.text.trim() || "<username>")
                                          .arg(projectField.text.trim() || "parcel-apps")
                                    color: theme.textMuted
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                            }

                            ModernButton {
                                text: qsTr("Publish File to COPR…")
                                variant: "filled"
                                role: "primary"
                                iconName: "package"
                                enabled: !backend.busy && backend.coprAccount.hasCredentials
                                onClicked: publishLocalCoprDialog.open()
                            }
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: importCoprDialog
        title: qsTr("Import Fedora COPR Credentials (~/.config/copr or Backup)")
        nameFilters: [qsTr("COPR credentials (*.json copr *.*)"), qsTr("All files (*)")]
        onAccepted: backend.importCoprCredentials(selectedFile.toString())
    }

    FileDialog {
        id: exportCoprDialog
        title: qsTr("Export Fedora COPR Credentials Backup (mode 0600)")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("JSON credentials backup (*.json)"), qsTr("All files (*)")]
        onAccepted: backend.exportCoprCredentials(selectedFile.toString())
    }

    FileDialog {
        id: publishLocalCoprDialog
        title: qsTr("Choose .src.rpm, .spec, .AppImage, .deb, .flatpak, or Archive to Publish to Fedora COPR")
        currentFolder: "file://" + backend.downloadsDir
        nameFilters: [
            qsTr("Publishable packages (*.src.rpm *.spec *.AppImage *.appimage *.deb *.flatpak *.flatpakref *.tar.gz *.tgz *.tar.xz *.tar.bz2 *.tar.zst *.zip)"),
            qsTr("Source RPMs (*.src.rpm)"),
            qsTr("RPM Spec files (*.spec)"),
            qsTr("All files (*)")
        ]
        onAccepted: backend.publishLocalFileToCopr(
            selectedFile.toString(),
            projectField.text,
            root.selectedChroots,
            ""
        )
    }
}
