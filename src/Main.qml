import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 720
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    title: "Parcel"
    color: theme.bg

    Material.theme: theme.isDark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property int activeTab: 0 // 0 = Installed, 1 = Discover, 2 = Downloads, 3 = Utilities, 4 = Firmware
    property bool helpVisible: false
    property bool optionsVisible: false
    property bool logVisible: false
    property int selectedInstalledIndex: 0
    property int selectedSearchIndex: 0
    property int selectedDownloadIndex: 0
    property var pendingScriptItem: null
    property bool typingActive: searchField.activeFocus || authDialog.opened || confirmDialog.opened || previousVersionDialog.opened || onlineSourceDialog.opened || aurPublishDialog.opened || duplicateMenuDialog.opened || pkgbuildDialog.opened || downgradeDialog.opened || win.optionsVisible

    property var selectedInstalledApp: {
        const list = backend.installedApps
        if (list.length === 0) return null
        const idx = Math.max(0, Math.min(selectedInstalledIndex, list.length - 1))
        return list[idx]
    }
    property var selectedSearchItem: {
        const list = backend.searchResults
        if (list.length === 0) return null
        const idx = Math.max(0, Math.min(selectedSearchIndex, list.length - 1))
        return list[idx]
    }
    property var selectedDownloadItem: {
        const list = backend.downloadPackages
        if (list.length === 0) return null
        const idx = Math.max(0, Math.min(selectedDownloadIndex, list.length - 1))
        return list[idx]
    }

    function formatCheckedTime(isoString, _lang) {
        if (!isoString)
            return ""
        const dt = new Date(isoString)
        if (isNaN(dt.getTime()))
            return ""
        return dt.toLocaleString(Qt.locale(), Locale.ShortFormat)
    }

    function formatCount(n, _lang) {
        return Number(n).toLocaleString(Qt.locale(), "f", 0)
    }

    function sourceBadgeLabel(source, repo, kind) {
        if (source === "repo")
            return repo ? repo.toUpperCase() : "FEDORA"
        if (source === "copr")
            return "COPR"
        if (source === "aur")
            return "AUR"
        if (source === "flatpak")
            return "FLATHUB"
        if (source === "github")
            return "GITHUB"
        if (source === "web")
            return "WEB"
        if (source === "local-pkg" || kind === "rpm")
            return "RPM"
        if (kind === "pkg")
            return "ARCH PKG"
        if (source === "local") {
            if (kind === "archive" || repo === "archive") return "ARCHIVE"
            if (kind === "deb" || repo === "deb") return ".DEB"
            if (kind === "rpm" || repo === "rpm") return ".RPM"
            if (kind === "script" || repo === "script") return "SCRIPT"
            if (kind === "flatpakref") return ".FLATPAKREF"
            if (kind === "appimage" || repo === "appimage") return "APPIMAGE"
            return "LOCAL"
        }
        return (source || "").toUpperCase()
    }

    function promptUninstall(item) {
        if (!item || !item.id)
            return
        confirmDialog.mode = "uninstall"
        confirmDialog.targetId = item.id
        confirmDialog.titleText = qsTr("Uninstall %1?").arg(item.displayName || item.name)
        const desc = backend.describeUninstall(item.id)
        confirmDialog.bodyText = desc.length > 0
                ? desc
                : qsTr("Are you sure you want to uninstall %1?").arg(item.displayName || item.name)
        confirmDialog.confirmLabel = item.missingFromSystem ? qsTr("Forget") : qsTr("Uninstall")
        confirmDialog.open()
    }

    function promptForget(item) {
        if (!item || !item.id)
            return
        confirmDialog.mode = "forget"
        confirmDialog.targetId = item.id
        confirmDialog.titleText = qsTr("Remove %1 from Parcel?").arg(item.displayName || item.name)
        confirmDialog.bodyText = qsTr("This removes %1 from Parcel's tracking list without uninstalling the application itself.").arg(item.displayName || item.name)
        confirmDialog.confirmLabel = qsTr("Remove from List")
        confirmDialog.open()
    }

    function promptScriptConfirm(item) {
        if (!item)
            return
        pendingScriptItem = item
        confirmDialog.mode = "script"
        confirmDialog.targetId = ""
        confirmDialog.titleText = qsTr("Run Installer Script?")
        confirmDialog.bodyText = qsTr("You are about to run an installer script:\n\n%1\n\nOnly run shell scripts from sources you trust. Continue?")
                                    .arg(item.localPath || item.filePath || item.downloadUrl || item.displayName)
        confirmDialog.confirmLabel = qsTr("Run Script")
        confirmDialog.open()
    }

    function requestQuit() {
        if (backend.busy) {
            confirmDialog.mode = "quit"
            confirmDialog.targetId = ""
            confirmDialog.titleText = qsTr("Quit while busy?")
            confirmDialog.bodyText = qsTr("An install or removal is still running. Quitting now will cancel it.")
            confirmDialog.confirmLabel = qsTr("Cancel & Quit")
            confirmDialog.open()
            return
        }
        Qt.quit()
    }

    function runPrimaryAction() {
        if (activeTab === 0) {
            const app = selectedInstalledApp
            if (app && app.updateAvailable && !backend.busy) {
                backend.updateApp(app.id)
                return
            }
            if (!backend.checkingUpdates)
                backend.checkUpdates()
        } else if (activeTab === 1) {
            const item = selectedSearchItem
            if (item && !backend.busy && item.installable !== false) {
                if (item.kind === "webpage" && item.url)
                    backend.scanWebpage(item.url)
                else if (item.kind === "script")
                    promptScriptConfirm(item)
                else if (!item.installedByParcel)
                    backend.installAppWithOptions(item, searchInspector.selectedMode, searchInspector.addToMenu, searchInspector.selectedCategory)
            }
        } else if (activeTab === 2) {
            const file = selectedDownloadItem
            if (file && !backend.busy && file.installable !== false) {
                if (file.kind === "script")
                    promptScriptConfirm(file)
                else
                    backend.installAppWithOptions(file, downloadsInspector.selectedMode, downloadsInspector.addToMenu, downloadsInspector.selectedCategory)
            }
        }
    }

    onClosing: function(close) {
        if (backend.busy) {
            close.accepted = false
            requestQuit()
        }
    }

    Connections {
        target: backend
        function onAuthPromptChanged() {
            if (backend.authPromptPending)
                authDialog.openForPrompt(backend.authPromptMessage)
            else if (authDialog.opened)
                authDialog.close()
        }
        function onPreviousVersionPromptChanged() {
            if (backend.previousVersionPromptPending) {
                previousVersionDialog.titleText = backend.previousVersionPromptTitle
                previousVersionDialog.bodyText = backend.previousVersionPromptBody
                previousVersionDialog.open()
            } else if (previousVersionDialog.opened) {
                previousVersionDialog.close()
            }
        }
        function onInstalledAppsChanged() {
            if (win.selectedInstalledIndex >= backend.installedApps.length)
                win.selectedInstalledIndex = Math.max(0, backend.installedApps.length - 1)
        }
        function onSearchResultsChanged() {
            if (win.selectedSearchIndex >= backend.searchResults.length)
                win.selectedSearchIndex = Math.max(0, backend.searchResults.length - 1)
        }
        function onDownloadsChanged() {
            if (win.selectedDownloadIndex >= backend.downloadPackages.length)
                win.selectedDownloadIndex = Math.max(0, backend.downloadPackages.length - 1)
        }
    }

    // Application shortcuts; single-character keys yield while typing in inputs.
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.optionsVisible = false; win.helpVisible = !win.helpVisible } }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = !win.optionsVisible } }
    Shortcut { sequence: "Ctrl+,"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.optionsVisible = !win.optionsVisible } }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: win.runPrimaryAction() }
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+F"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 0 } }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1 } }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 2; backend.refreshDownloads() } }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 3 } }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 4 } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: backend.checkUpdates() }
    Shortcut { sequence: "Shift+U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: if (backend.selectedUpdateCount > 0 && !backend.busy) backend.updateSelected() }
    Shortcut { sequence: "D"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible && win.activeTab === 0; onActivated: backend.discoverInstalledApps() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: win.logVisible = !win.logVisible }
    Shortcut {
        sequence: "X"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible && win.activeTab === 0
        onActivated: {
            if (win.selectedInstalledApp && !backend.busy)
                win.promptUninstall(win.selectedInstalledApp)
        }
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible
        onActivated: {
            if (win.activeTab === 0)
                win.selectedInstalledIndex = Math.min(Math.max(0, backend.installedApps.length - 1), win.selectedInstalledIndex + 1)
            else if (win.activeTab === 1)
                win.selectedSearchIndex = Math.min(Math.max(0, backend.searchResults.length - 1), win.selectedSearchIndex + 1)
            else
                win.selectedDownloadIndex = Math.min(Math.max(0, backend.downloadPackages.length - 1), win.selectedDownloadIndex + 1)
        }
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible
        onActivated: {
            if (win.activeTab === 0)
                win.selectedInstalledIndex = Math.max(0, win.selectedInstalledIndex - 1)
            else if (win.activeTab === 1)
                win.selectedSearchIndex = Math.max(0, win.selectedSearchIndex - 1)
            else
                win.selectedDownloadIndex = Math.max(0, win.selectedDownloadIndex - 1)
        }
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.optionsVisible) {
                win.optionsVisible = false
            } else if (win.helpVisible) {
                win.helpVisible = false
            } else if (searchField.activeFocus) {
                rootContent.forceActiveFocus()
            } else if (win.logVisible) {
                win.logVisible = false
            }
        }
    }

    Item {
        id: rootContent
        anchors.fill: parent
        focus: true
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                color: "#141418"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 14

                    // Brand mark + title
                    RowLayout {
                        spacing: 10
                        Image {
                            source: "qrc:/parcel.png"
                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 30
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                        Label {
                            text: "Parcel"
                            color: "#f4f4f6"
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }
                    }

                    // View switcher
                    Rectangle {
                        Layout.leftMargin: 8
                        implicitWidth: tabRow.implicitWidth + 6
                        implicitHeight: 36
                        color: "#0e0e10"
                        border.color: "#26262f"
                        border.width: 1
                        radius: theme.radius

                        RowLayout {
                            id: tabRow
                            anchors.centerIn: parent
                            spacing: 4

                            Rectangle {
                                implicitWidth: installedTabRow.implicitWidth + 22
                                implicitHeight: 28
                                radius: Math.max(0, theme.radius - 2)
                                color: win.activeTab === 0 ? theme.accent : (installedTabMouse.containsMouse ? "#1d1d24" : "transparent")

                                RowLayout {
                                    id: installedTabRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Label {
                                        text: qsTr("Installed")
                                        color: win.activeTab === 0 ? theme.accentForeground : "#c8c8d2"
                                        font.pixelSize: 13
                                        font.weight: win.activeTab === 0 ? Font.DemiBold : Font.Medium
                                    }
                                    Rectangle {
                                        visible: backend.installedCount > 0
                                        implicitWidth: Math.max(18, installedCountLbl.implicitWidth + 8)
                                        implicitHeight: 17
                                        radius: Math.min(4, theme.radius)
                                        color: win.activeTab === 0 ? Qt.rgba(0, 0, 0, 0.22) : (backend.updateCount > 0 ? theme.accent : "#262630")
                                        Label {
                                            id: installedCountLbl
                                            anchors.centerIn: parent
                                            text: win.formatCount(backend.installedCount, translator.language)
                                            color: win.activeTab === 0 ? theme.accentForeground : (backend.updateCount > 0 ? theme.accentForeground : "#b8b8c4")
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                        }
                                    }
                                }

                                MouseArea {
                                    id: installedTabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.activeTab = 0
                                }
                            }

                            Rectangle {
                                implicitWidth: discoverTabLabel.implicitWidth + 24
                                implicitHeight: 28
                                radius: Math.max(0, theme.radius - 2)
                                color: win.activeTab === 1 ? theme.accent : (discoverTabMouse.containsMouse ? "#1d1d24" : "transparent")

                                Label {
                                    id: discoverTabLabel
                                    anchors.centerIn: parent
                                    text: qsTr("Discover")
                                    color: win.activeTab === 1 ? theme.accentForeground : "#c8c8d2"
                                    font.pixelSize: 13
                                    font.weight: win.activeTab === 1 ? Font.DemiBold : Font.Medium
                                }

                                MouseArea {
                                    id: discoverTabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        win.activeTab = 1
                                        searchField.forceActiveFocus()
                                    }
                                }
                            }

                            Rectangle {
                                implicitWidth: downloadsTabRow.implicitWidth + 22
                                implicitHeight: 28
                                radius: Math.max(0, theme.radius - 2)
                                color: win.activeTab === 2 ? theme.accent : (downloadsTabMouse.containsMouse ? "#1d1d24" : "transparent")

                                RowLayout {
                                    id: downloadsTabRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Label {
                                        text: qsTr("Downloads")
                                        color: win.activeTab === 2 ? theme.accentForeground : "#c8c8d2"
                                        font.pixelSize: 13
                                        font.weight: win.activeTab === 2 ? Font.DemiBold : Font.Medium
                                    }
                                    Rectangle {
                                        visible: backend.downloadsCount > 0
                                        implicitWidth: Math.max(18, downloadsCountLbl.implicitWidth + 8)
                                        implicitHeight: 17
                                        radius: Math.min(4, theme.radius)
                                        color: win.activeTab === 2 ? Qt.rgba(0, 0, 0, 0.22) : "#262630"
                                        Label {
                                            id: downloadsCountLbl
                                            anchors.centerIn: parent
                                            text: win.formatCount(backend.downloadsCount, translator.language)
                                            color: win.activeTab === 2 ? theme.accentForeground : "#b8b8c4"
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                        }
                                    }
                                }

                                MouseArea {
                                    id: downloadsTabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        win.activeTab = 2
                                        backend.refreshDownloads()
                                    }
                                }
                            }

                            Rectangle {
                                implicitWidth: utilTabLbl.implicitWidth + 22
                                implicitHeight: 28
                                radius: Math.max(0, theme.radius - 2)
                                color: win.activeTab === 3 ? theme.accent : (utilTabMouse.containsMouse ? "#1d1d24" : "transparent")

                                Label {
                                    id: utilTabLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Utilities")
                                    color: win.activeTab === 3 ? theme.accentForeground : "#c8c8d2"
                                    font.pixelSize: 13
                                    font.weight: win.activeTab === 3 ? Font.DemiBold : Font.Medium
                                }

                                MouseArea {
                                    id: utilTabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.activeTab = 3
                                }
                            }

                            Rectangle {
                                implicitWidth: fwTabRow.implicitWidth + 22
                                implicitHeight: 28
                                radius: Math.max(0, theme.radius - 2)
                                color: win.activeTab === 4 ? theme.accent : (fwTabMouse.containsMouse ? "#1d1d24" : "transparent")

                                RowLayout {
                                    id: fwTabRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Label {
                                        text: qsTr("Firmware")
                                        color: win.activeTab === 4 ? theme.accentForeground : "#c8c8d2"
                                        font.pixelSize: 13
                                        font.weight: win.activeTab === 4 ? Font.DemiBold : Font.Medium
                                    }
                                    Rectangle {
                                        visible: backend.firmwareUpdateCount > 0
                                        implicitWidth: Math.max(18, fwCountLbl.implicitWidth + 8)
                                        implicitHeight: 17
                                        radius: Math.min(4, theme.radius)
                                        color: win.activeTab === 4 ? Qt.rgba(0, 0, 0, 0.22) : theme.accent
                                        Label {
                                            id: fwCountLbl
                                            anchors.centerIn: parent
                                            text: String(backend.firmwareUpdateCount)
                                            color: theme.accentForeground
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                        }
                                    }
                                }

                                MouseArea {
                                    id: fwTabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.activeTab = 4
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Update Selected CTA (Shelly-inspired selective updates)
                    Rectangle {
                        visible: backend.updateCount > 0
                        implicitWidth: updateAllLabel.implicitWidth + 24
                        implicitHeight: 34
                        radius: theme.radius
                        color: (backend.busy || backend.selectedUpdateCount === 0) ? "#2a2a32" : theme.accent
                        opacity: updateAllMouse.containsMouse && !backend.busy && backend.selectedUpdateCount > 0 ? 0.9 : 1.0

                        Label {
                            id: updateAllLabel
                            anchors.centerIn: parent
                            text: qsTr("Update Selected (%1)").arg(win.formatCount(backend.selectedUpdateCount, translator.language))
                            color: (backend.busy || backend.selectedUpdateCount === 0) ? "#8a8a98" : theme.accentForeground
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: updateAllMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy && backend.selectedUpdateCount > 0
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.updateSelected()
                        }
                    }

                    // Check Updates button
                    Rectangle {
                        implicitWidth: checkRow.implicitWidth + 22
                        implicitHeight: 34
                        radius: theme.radius
                        color: checkMouse.containsMouse && !backend.checkingUpdates ? "#25252e" : "#1c1c23"
                        border.color: "#2c2c37"
                        border.width: 1

                        RowLayout {
                            id: checkRow
                            anchors.centerIn: parent
                            spacing: 6
                            Item {
                                visible: backend.checkingUpdates
                                implicitWidth: 14
                                implicitHeight: 14
                                Rectangle {
                                    anchors.fill: parent
                                    radius: 7
                                    color: "transparent"
                                    border.width: 2
                                    border.color: "#383846"
                                }
                                Rectangle {
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: theme.accent
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.top: parent.top
                                    anchors.topMargin: -1
                                    transformOrigin: Item.Center
                                }
                                RotationAnimator on rotation {
                                    from: 0
                                    to: 360
                                    duration: 900
                                    loops: Animation.Infinite
                                    running: backend.checkingUpdates
                                }
                            }
                            Label {
                                text: backend.checkingUpdates ? qsTr("Checking…") : qsTr("Check Updates")
                                color: "#e4e4ec"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: checkMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.checkingUpdates
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.checkUpdates(false)
                        }
                    }

                    // Options toggle
                    Rectangle {
                        implicitWidth: optionsBtnLabel.implicitWidth + 18
                        implicitHeight: 34
                        radius: theme.radius
                        color: win.optionsVisible ? "#2a2a36" : (optionsBtnMouse.containsMouse ? "#25252e" : "#1c1c23")
                        border.color: win.optionsVisible ? theme.accent : "#2c2c37"
                        border.width: 1

                        Label {
                            id: optionsBtnLabel
                            anchors.centerIn: parent
                            text: qsTr("Options")
                            color: win.optionsVisible ? theme.accent : "#b8b8c6"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: optionsBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                win.helpVisible = false
                                win.optionsVisible = !win.optionsVisible
                            }
                        }
                    }

                    // Activity Log toggle
                    Rectangle {
                        implicitWidth: logBtnLabel.implicitWidth + 18
                        implicitHeight: 34
                        radius: theme.radius
                        color: win.logVisible ? "#2a2a36" : (logBtnMouse.containsMouse ? "#25252e" : "#1c1c23")
                        border.color: win.logVisible ? theme.accent : "#2c2c37"
                        border.width: 1

                        Label {
                            id: logBtnLabel
                            anchors.centerIn: parent
                            text: qsTr("Log")
                            color: win.logVisible ? theme.accent : "#b8b8c6"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: logBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.logVisible = !win.logVisible
                        }
                    }

                    // Shortcuts help button
                    Rectangle {
                        implicitWidth: 34
                        implicitHeight: 34
                        radius: theme.radius
                        color: win.helpVisible ? theme.accent : (helpBtnMouse.containsMouse ? "#25252e" : "#1c1c23")
                        border.color: win.helpVisible ? theme.accent : "#2c2c37"
                        border.width: 1

                        Label {
                            anchors.centerIn: parent
                            text: "?"
                            color: win.helpVisible ? theme.accentForeground : "#c8c8d4"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                        }

                        MouseArea {
                            id: helpBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                win.optionsVisible = false
                                win.helpVisible = !win.helpVisible
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#23232c"
                }
            }

            // In-App Toast Notification Banner (updates / install completions)
            Rectangle {
                visible: backend.toastMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: toastRow.implicitHeight + 16
                color: "#18273c"

                RowLayout {
                    id: toastRow
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: backend.toastMessage
                        color: "#e6f0ff"
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        visible: backend.toastShowUpdatesAction
                        implicitWidth: toastViewLbl.implicitWidth + 18
                        implicitHeight: 26
                        radius: theme.radius
                        color: theme.accent
                        Label {
                            id: toastViewLbl
                            anchors.centerIn: parent
                            text: qsTr("View Updates")
                            color: theme.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                win.activeTab = 0
                                backend.dismissToast()
                            }
                        }
                    }

                    Rectangle {
                        implicitWidth: toastDismissLbl.implicitWidth + 16
                        implicitHeight: 26
                        radius: theme.radius
                        color: "#243752"
                        Label {
                            id: toastDismissLbl
                            anchors.centerIn: parent
                            text: qsTr("Dismiss")
                            color: "#cfe0fa"
                            font.pixelSize: 12
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.dismissToast()
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#2c4a73"
                }
            }

            // Error banner
            Rectangle {
                visible: backend.errorMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: errorRow.implicitHeight + 18
                color: "#2c1418"

                RowLayout {
                    id: errorRow
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        text: backend.errorMessage
                        color: "#ff9aa7"
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        implicitWidth: dismissErrLbl.implicitWidth + 16
                        implicitHeight: 26
                        radius: theme.radius
                        color: "#3f1d23"
                        Label {
                            id: dismissErrLbl
                            anchors.centerIn: parent
                            text: qsTr("Dismiss")
                            color: "#ffd0d6"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.clearError()
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#52242c"
                }
            }

            // Active operation or status banner
            Rectangle {
                visible: backend.busy || backend.statusMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: backend.busy ? 62 : 40
                color: "#121216"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    anchors.topMargin: backend.busy ? 10 : 0
                    anchors.bottomMargin: backend.busy ? 10 : 0
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: !backend.busy
                        spacing: 10

                        Item {
                            visible: backend.busy
                            implicitWidth: 14
                            implicitHeight: 14
                            Rectangle {
                                anchors.fill: parent
                                radius: 7
                                color: "transparent"
                                border.width: 2
                                border.color: "#2e2e3a"
                            }
                            Rectangle {
                                width: 5
                                height: 5
                                radius: 2.5
                                color: theme.accent
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.top: parent.top
                                anchors.topMargin: -1
                            }
                            RotationAnimator on rotation {
                                from: 0
                                to: 360
                                duration: 900
                                loops: Animation.Infinite
                                running: backend.busy
                            }
                        }

                        Label {
                            Layout.fillWidth: !(backend.busy && backend.busyDetail.length > 0)
                            text: backend.busy ? backend.busyAction : backend.statusMessage
                            color: backend.busy ? "#f0f0f5" : "#a8b0c4"
                            font.pixelSize: 13
                            font.weight: backend.busy ? Font.Medium : Font.Normal
                            elide: Text.ElideRight
                        }

                        Label {
                            visible: backend.busy && backend.busyDetail.length > 0
                            Layout.fillWidth: true
                            text: "· " + backend.busyDetail
                            color: "#8a92a6"
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }

                        Label {
                            visible: backend.busy && backend.busyProgress >= 0
                            text: Math.round(Math.max(0, Math.min(1, backend.busyProgress)) * 100) + "%"
                            color: "#b8c0d4"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        Rectangle {
                            visible: backend.busy
                            implicitWidth: cancelOpLbl.implicitWidth + 18
                            implicitHeight: 24
                            radius: theme.radius
                            color: cancelOpMouse.containsMouse ? "#30303c" : "#25252e"
                            border.color: "#353542"
                            border.width: 1
                            Label {
                                id: cancelOpLbl
                                anchors.centerIn: parent
                                text: qsTr("Cancel")
                                color: "#e2e2ec"
                                font.pixelSize: 12
                            }
                            MouseArea {
                                id: cancelOpMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.cancelOperation()
                            }
                        }

                        Rectangle {
                            visible: !backend.busy && backend.statusMessage.length > 0
                            implicitWidth: closeStatusLbl.implicitWidth + 14
                            implicitHeight: 24
                            radius: theme.radius
                            color: "transparent"
                            Label {
                                id: closeStatusLbl
                                anchors.centerIn: parent
                                text: "×"
                                color: "#888898"
                                font.pixelSize: 16
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.clearStatus()
                            }
                        }
                    }

                    Rectangle {
                        id: progressTrack
                        visible: backend.busy
                        Layout.fillWidth: true
                        Layout.preferredHeight: 6
                        radius: Math.min(theme.radius, 3)
                        color: "#22222c"
                        clip: true

                        Rectangle {
                            visible: backend.busyProgress >= 0
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            width: Math.max(0, Math.min(1, backend.busyProgress)) * parent.width
                            radius: parent.radius
                            color: theme.accent
                            Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                        }

                        Rectangle {
                            id: indeterminateBar
                            visible: backend.busy && backend.busyProgress < 0
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: Math.max(48, parent.width * 0.28)
                            radius: parent.radius
                            color: theme.accent
                            NumberAnimation on x {
                                from: -indeterminateBar.width
                                to: progressTrack.width
                                duration: 1300
                                loops: Animation.Infinite
                                easing.type: Easing.InOutQuad
                                running: backend.busy && backend.busyProgress < 0 && progressTrack.width > 0
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#1f1f27"
                }
            }

            // Main content stack
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.activeTab

                // TAB 0: Installed Apps (Master-Detail)
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Subheader toolbar
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 48
                            color: "#111115"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                spacing: 12

                                Label {
                                    text: qsTr("%n apps", "", backend.installedCount)
                                    color: "#dcdce4"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    text: "·"
                                    color: "#565666"
                                    font.pixelSize: 13
                                }

                                Label {
                                    text: backend.updateCount > 0
                                          ? qsTr("%n updates available", "", backend.updateCount)
                                          : qsTr("All apps are up to date")
                                    color: backend.updateCount > 0 ? theme.accent : "#8c8c9c"
                                    font.pixelSize: 13
                                    font.weight: backend.updateCount > 0 ? Font.DemiBold : Font.Normal
                                }

                                Rectangle {
                                    implicitWidth: explicitFilterLbl.implicitWidth + 16
                                    implicitHeight: 26
                                    radius: theme.radius
                                    color: backend.explicitOnlyFilter ? theme.accent : (explicitFilterMouse.containsMouse ? "#23232c" : "#18181f")
                                    border.color: backend.explicitOnlyFilter ? theme.accent : "#2a2a35"
                                    border.width: 1

                                    Label {
                                        id: explicitFilterLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Explicit Only")
                                        color: backend.explicitOnlyFilter ? theme.accentForeground : "#c4c4d2"
                                        font.pixelSize: 11
                                        font.weight: backend.explicitOnlyFilter ? Font.DemiBold : Font.Medium
                                    }

                                    MouseArea {
                                        id: explicitFilterMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.setExplicitOnlyFilter(!backend.explicitOnlyFilter)
                                    }
                                }

                                Rectangle {
                                    visible: backend.updateCount > 0
                                    property bool allSelected: backend.selectedUpdateCount >= backend.updateCount && backend.updateCount > 0
                                    implicitWidth: selAllLbl.implicitWidth + 16
                                    implicitHeight: 26
                                    radius: theme.radius
                                    color: selAllMouse.containsMouse ? "#25252e" : "#1c1c23"
                                    border.color: "#2c2c37"
                                    border.width: 1

                                    Label {
                                        id: selAllLbl
                                        anchors.centerIn: parent
                                        text: parent.allSelected ? qsTr("Select None") : qsTr("Select All")
                                        color: "#d4d4e2"
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                    }

                                    MouseArea {
                                        id: selAllMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.selectAllUpdates(!parent.allSelected)
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Label {
                                    visible: backend.lastCheckedAt.length > 0
                                    text: qsTr("Checked %1").arg(win.formatCheckedTime(backend.lastCheckedAt, translator.language))
                                    color: "#727282"
                                    font.pixelSize: 12
                                }

                                Rectangle {
                                    visible: backend.duplicateMenuCount > 0
                                    implicitWidth: cleanDupLbl.implicitWidth + 18
                                    implicitHeight: 30
                                    radius: theme.radius
                                    color: cleanDupMouse.containsMouse ? "#45232a" : "#2e1b20"
                                    border.color: "#7a3542"
                                    border.width: 1

                                    Label {
                                        id: cleanDupLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Clean Duplicates (%1)").arg(backend.duplicateMenuCount)
                                        color: "#ffbcc6"
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        id: cleanDupMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: duplicateMenuDialog.open()
                                    }
                                }

                                Rectangle {
                                    implicitWidth: discoverInstLbl.implicitWidth + 18
                                    implicitHeight: 30
                                    radius: theme.radius
                                    color: discoverInstMouse.containsMouse ? "#25252e" : "#1c1c23"
                                    border.color: "#2c2c37"
                                    border.width: 1

                                    Label {
                                        id: discoverInstLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Discover Installed")
                                        color: "#d4d4e2"
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }

                                    MouseArea {
                                        id: discoverInstMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.discoverInstalledApps()
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: "#1f1f27"
                            }
                        }

                        // Empty state
                        Item {
                            visible: backend.installedCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 480)
                                spacing: 14

                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    source: "qrc:/parcel.png"
                                    Layout.preferredWidth: 68
                                    Layout.preferredHeight: 68
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    mipmap: true
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("No apps tracked in Parcel yet")
                                    color: "#f0f0f5"
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Fedora repos, RPM Fusion, COPR, Flathub, GitHub Releases, and the web — or install native .rpm, AppImages, .deb, and archives from Downloads.")
                                    color: "#9494a6"
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 10

                                    Rectangle {
                                        implicitWidth: startSearchLbl.implicitWidth + 28
                                        implicitHeight: 38
                                        radius: theme.radius
                                        color: theme.accent
                                        opacity: startSearchMouse.containsMouse ? 0.9 : 1.0

                                        Label {
                                            id: startSearchLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Search for Apps")
                                            color: theme.accentForeground
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }

                                        MouseArea {
                                            id: startSearchMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                win.activeTab = 1
                                                searchField.forceActiveFocus()
                                            }
                                        }
                                    }

                                    Rectangle {
                                        implicitWidth: emptyDiscLbl.implicitWidth + 22
                                        implicitHeight: 38
                                        radius: theme.radius
                                        color: emptyDiscMouse.containsMouse ? "#25252e" : "#1c1c23"
                                        border.color: "#2c2c37"
                                        border.width: 1

                                        Label {
                                            id: emptyDiscLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Discover Installed")
                                            color: "#e4e4ec"
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }

                                        MouseArea {
                                            id: emptyDiscMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.discoverInstalledApps()
                                        }
                                    }
                                }
                            }
                        }

                        // Master-Detail row
                        RowLayout {
                            visible: backend.installedCount > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0

                            ListView {
                                id: installedList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 8
                                topMargin: 12
                                bottomMargin: 20
                                model: backend.installedApps
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    width: installedList.width
                                    height: appCard.implicitHeight

                                    Rectangle {
                                        id: appCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        implicitHeight: cardCol.implicitHeight + 22
                                        radius: theme.radius
                                        color: index === win.selectedInstalledIndex ? "#1c1c25" : "#15151a"
                                        border.color: index === win.selectedInstalledIndex ? theme.accent : (modelData.updateAvailable ? "#4a4224" : "#24242e")
                                        border.width: 1

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedInstalledIndex = index
                                        }

                                        ColumnLayout {
                                            id: cardCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 5

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Rectangle {
                                                    visible: Boolean(modelData.updateAvailable && !modelData.versionLocked)
                                                    implicitWidth: 18
                                                    implicitHeight: 18
                                                    radius: Math.min(4, theme.radius)
                                                    color: modelData.selectedForUpdate ? theme.accent : "#1f1f29"
                                                    border.color: modelData.selectedForUpdate ? theme.accent : "#45455a"
                                                    border.width: 1

                                                    Label {
                                                        anchors.centerIn: parent
                                                        text: modelData.selectedForUpdate ? "✓" : ""
                                                        color: theme.accentForeground
                                                        font.pixelSize: 11
                                                        font.weight: Font.Bold
                                                    }

                                                    MouseArea {
                                                        anchors.fill: parent
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: function(mouse) {
                                                            mouse.accepted = true
                                                            backend.toggleAppUpdateSelected(modelData.id, !modelData.selectedForUpdate)
                                                        }
                                                    }
                                                }

                                                Label {
                                                    text: modelData.displayName || modelData.name
                                                    color: "#f4f4f8"
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                Rectangle {
                                                    implicitWidth: srcBadgeLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#22222c"
                                                    Label {
                                                        id: srcBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                        color: "#a8adc0"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.installedVersion || "").length > 0
                                                    implicitWidth: verLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: verLbl
                                                        anchors.centerIn: parent
                                                        text: modelData.installedVersion || ""
                                                        color: "#9898aa"
                                                        font.pixelSize: 11
                                                        font.family: "monospace"
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.versionLocked)
                                                    implicitWidth: lockBadgeLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#382c16"
                                                    border.color: "#7a5e28"
                                                    border.width: 1
                                                    Label {
                                                        id: lockBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("LOCKED")
                                                        color: "#f5cf80"
                                                        font.pixelSize: 9
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    implicitWidth: updVerLbl.implicitWidth + 12
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: theme.accent
                                                    Label {
                                                        id: updVerLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Update: %1").arg(modelData.latestVersion || "")
                                                        color: theme.accentForeground
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    implicitWidth: menuStatLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: modelData.inMenu ? "#19291d" : "#292018"
                                                    Label {
                                                        id: menuStatLbl
                                                        anchors.centerIn: parent
                                                        text: modelData.inMenu
                                                              ? (modelData.menuCategory || qsTr("In Launcher"))
                                                              : qsTr("Not in Launcher")
                                                        color: modelData.inMenu ? "#84d493" : "#d8a868"
                                                        font.pixelSize: 10
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.missingFromSystem)
                                                    implicitWidth: missingLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#3b2316"
                                                    Label {
                                                        id: missingLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Removed externally")
                                                        color: "#f2b880"
                                                        font.pixelSize: 10
                                                    }
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || modelData.updateNote || "").length > 0
                                                text: modelData.description || modelData.updateNote || ""
                                                color: "#9494a8"
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                maximumLineCount: 1
                                            }
                                        }
                                    }
                                }
                            }

                            InstalledDetailPane {
                                id: installedInspector
                                Layout.preferredWidth: 360
                                Layout.fillHeight: true
                                app: win.selectedInstalledApp
                                onSetOnlineSourceRequested: function(a) { onlineSourceDialog.openForApp(a) }
                                onPublishAurRequested: function(a) { aurPublishDialog.openForApp(a) }
                                onInspectPkgbuildRequested: function(a) { pkgbuildDialog.openForInstalledApp(a) }
                                onDowngradeRequested: function(a) { downgradeDialog.openForPackage(a.packageId || a.name, a.installedVersion || "") }
                                onOpenAurSetupRequested: { win.helpVisible = false; win.optionsVisible = true }
                                onForgetRequested: function(a) { win.promptForget(a) }
                                onUninstallRequested: function(a) { win.promptUninstall(a) }
                            }
                        }
                    }
                }

                // TAB 1: Discover / Search (Master-Detail)
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Search bar + source filters
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: searchHeaderCol.implicitHeight + 22
                            color: "#111115"

                            ColumnLayout {
                                id: searchHeaderCol
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                anchors.topMargin: 12
                                anchors.bottomMargin: 10
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 38
                                        radius: theme.radius
                                        color: "#0e0e10"
                                        border.color: searchField.activeFocus ? theme.accent : "#2c2c37"
                                        border.width: 1

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.IBeamCursor
                                            onClicked: searchField.forceActiveFocus()
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 14
                                            anchors.rightMargin: 10
                                            spacing: 8

                                            Item {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                clip: true

                                                Text {
                                                    anchors.fill: parent
                                                    verticalAlignment: Text.AlignVCenter
                                                    visible: searchField.text.length === 0
                                                    text: qsTr("Search Fedora Repos, COPR, Flathub, GitHub, Web & Downloads (e.g. obsidian, owner/repo)…")
                                                    color: "#6e6e80"
                                                    font.pixelSize: 13
                                                    elide: Text.ElideRight
                                                }

                                                TextInput {
                                                    id: searchField
                                                    anchors.fill: parent
                                                    verticalAlignment: TextInput.AlignVCenter
                                                    color: "#f4f4f8"
                                                    selectionColor: theme.accent
                                                    selectedTextColor: theme.accentForeground
                                                    font.pixelSize: 13
                                                    selectByMouse: true
                                                    onAccepted: {
                                                        win.selectedSearchIndex = 0
                                                        backend.search(text)
                                                    }
                                                }
                                            }

                                            Rectangle {
                                                visible: searchField.text.length > 0
                                                implicitWidth: 22
                                                implicitHeight: 22
                                                radius: Math.min(4, theme.radius)
                                                color: clearSearchMouse.containsMouse ? "#252530" : "transparent"

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: "×"
                                                    color: "#88889c"
                                                    font.pixelSize: 15
                                                }

                                                MouseArea {
                                                    id: clearSearchMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        searchField.text = ""
                                                        backend.search("")
                                                        searchField.forceActiveFocus()
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    Rectangle {
                                        implicitWidth: searchBtnLbl.implicitWidth + 28
                                        implicitHeight: 38
                                        radius: theme.radius
                                        color: theme.accent
                                        opacity: searchBtnMouse.containsMouse ? 0.9 : 1.0

                                        Label {
                                            id: searchBtnLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Search")
                                            color: theme.accentForeground
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                        }

                                        MouseArea {
                                            id: searchBtnMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                win.selectedSearchIndex = 0
                                                backend.search(searchField.text)
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Repeater {
                                        model: [
                                            { key: "all", label: qsTr("All Sources") },
                                            { key: "downloads", label: qsTr("Downloads") },
                                            { key: "repo", label: qsTr("Fedora Repos") },
                                            { key: "copr", label: qsTr("COPR") },
                                            { key: "flatpak", label: qsTr("Flathub") },
                                            { key: "github", label: qsTr("GitHub") },
                                            { key: "web", label: qsTr("Web") }
                                        ]

                                        delegate: Rectangle {
                                            required property var modelData
                                            property bool selected: backend.sourceFilter === modelData.key
                                            implicitWidth: filterLbl.implicitWidth + 18
                                            implicitHeight: 26
                                            radius: theme.radius
                                            color: selected ? theme.accent : (filterMouse.containsMouse ? "#23232c" : "#18181f")
                                            border.color: selected ? theme.accent : "#2a2a35"
                                            border.width: 1

                                            Label {
                                                id: filterLbl
                                                anchors.centerIn: parent
                                                text: modelData.label
                                                color: selected ? theme.accentForeground : "#c4c4d2"
                                                font.pixelSize: 12
                                                font.weight: selected ? Font.DemiBold : Font.Medium
                                            }

                                            MouseArea {
                                                id: filterMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.setSourceFilter(modelData.key)
                                            }
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    Label {
                                        visible: !backend.searching && (backend.searchQuery.length > 0 || backend.searchResults.length > 0)
                                        text: qsTr("%n results", "", backend.searchResults.length)
                                        color: "#828294"
                                        font.pixelSize: 12
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: "#1f1f27"
                            }
                        }

                        // Loading indicator
                        Item {
                            visible: backend.searching && backend.searchResults.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 12
                                BusyIndicator {
                                    Layout.alignment: Qt.AlignHCenter
                                    running: parent.parent.visible
                                }
                                Label {
                                    text: qsTr("Searching repositories, Flathub, GitHub, and the web…")
                                    color: "#9898aa"
                                    font.pixelSize: 13
                                }
                            }
                        }

                        // Initial search guide
                        Item {
                            visible: !backend.searching && backend.searchQuery.length === 0 && backend.searchResults.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 540)
                                spacing: 14

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Find apps across repos, Flathub, GitHub & the web")
                                    color: "#f0f0f6"
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Arch & Omarchy repos, AUR, Flathub, GitHub Releases (.AppImage, .deb, archives, .pkg), local Downloads, or scan web pages for direct Linux downloads.")
                                    color: "#9494a6"
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }

                                Flow {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 8

                                    Repeater {
                                        model: ["ripgrep", "btop", "obsidian", "zed", "spotify", "vlc"]
                                        delegate: Rectangle {
                                            required property string modelData
                                            implicitWidth: chipLbl.implicitWidth + 20
                                            implicitHeight: 30
                                            radius: theme.radius
                                            color: chipMouse.containsMouse ? "#24242f" : "#17171e"
                                            border.color: "#2b2b38"
                                            border.width: 1

                                            Label {
                                                id: chipLbl
                                                anchors.centerIn: parent
                                                text: modelData
                                                color: "#d4d4e0"
                                                font.pixelSize: 12
                                                font.family: "monospace"
                                            }

                                            MouseArea {
                                                id: chipMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    searchField.text = modelData
                                                    win.selectedSearchIndex = 0
                                                    backend.search(modelData)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // No results state
                        Item {
                            visible: !backend.searching && backend.searchQuery.length > 0 && backend.searchResults.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 8
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("No results for \"%1\"").arg(backend.searchQuery)
                                    color: "#e6e6ee"
                                    font.pixelSize: 16
                                    font.weight: Font.Medium
                                }
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Try another keyword or switch source filters above.")
                                    color: "#88889a"
                                    font.pixelSize: 13
                                }
                            }
                        }

                        // Master-Detail results
                        RowLayout {
                            visible: backend.searchResults.length > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0

                            ListView {
                                id: resultsList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 8
                                topMargin: 12
                                bottomMargin: 20
                                model: backend.searchResults
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    property bool isInstallable: modelData.installable !== false
                                    width: resultsList.width
                                    height: resCard.implicitHeight

                                    Rectangle {
                                        id: resCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        implicitHeight: resCol.implicitHeight + 22
                                        radius: theme.radius
                                        opacity: isInstallable ? 1.0 : 0.48
                                        color: !isInstallable
                                               ? (index === win.selectedSearchIndex ? "#17171d" : "#121216")
                                               : (index === win.selectedSearchIndex ? "#1c1c25" : "#15151a")
                                        border.color: index === win.selectedSearchIndex
                                                      ? (isInstallable ? theme.accent : "#4c4c5c")
                                                      : (isInstallable ? "#24242e" : "#1c1c24")
                                        border.width: 1

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedSearchIndex = index
                                        }

                                        ColumnLayout {
                                            id: resCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 5

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: modelData.source === "github" && !modelData.assetName
                                                          ? (modelData.repository || modelData.name)
                                                          : (modelData.displayName || modelData.name)
                                                    color: isInstallable ? "#f4f4f8" : "#8e8e9e"
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                Rectangle {
                                                    visible: isInstallable && index === 0 && backend.searchResults.length > 1 && modelData.kind !== "webpage"
                                                    implicitWidth: bestTagLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e2e24"
                                                    Label {
                                                        id: bestTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Best")
                                                        color: "#8ce09b"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: !isInstallable
                                                    implicitWidth: unavailTagLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#2b1d20"
                                                    Label {
                                                        id: unavailTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Unavailable")
                                                        color: "#d4909a"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    implicitWidth: resSrcLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: modelData.repository === "omarchy" ? "#262838" : "#22222c"
                                                    Label {
                                                        id: resSrcLbl
                                                        anchors.centerIn: parent
                                                        text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                        color: modelData.repository === "omarchy" ? theme.accent : "#a8adc0"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.kind && modelData.kind !== modelData.source && modelData.source !== "local")
                                                    implicitWidth: resKindLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#202330"
                                                    Label {
                                                        id: resKindLbl
                                                        anchors.centerIn: parent
                                                        text: (modelData.kind || "").toUpperCase()
                                                        color: "#98a8cc"
                                                        font.pixelSize: 10
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.version || "").length > 0
                                                    implicitWidth: resVerLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: resVerLbl
                                                        anchors.centerIn: parent
                                                        text: modelData.version || ""
                                                        color: "#9898aa"
                                                        font.pixelSize: 11
                                                        font.family: "monospace"
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.votesOrStars || 0) > 0
                                                    implicitWidth: starsLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: starsLbl
                                                        anchors.centerIn: parent
                                                        text: (modelData.source === "github" ? "★ " : "▲ ") + win.formatCount(modelData.votesOrStars, translator.language)
                                                        color: "#b4b4c6"
                                                        font.pixelSize: 10
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.installedByParcel)
                                                    implicitWidth: parcelTagLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1c2e20"
                                                    Label {
                                                        id: parcelTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Installed")
                                                        color: "#8ce09b"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Medium
                                                    }
                                                }

                                                Rectangle {
                                                    visible: !modelData.installedByParcel && Boolean(modelData.installedOnSystem)
                                                    implicitWidth: sysTagLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#222430"
                                                    Label {
                                                        id: sysTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("On system")
                                                        color: "#9ea8c4"
                                                        font.pixelSize: 10
                                                    }
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                text: modelData.unavailableReason || ""
                                                color: "#c88d96"
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || "").length > 0
                                                text: modelData.description || ""
                                                color: isInstallable ? "#9494a8" : "#6c6c7c"
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                    }
                                }
                            }

                            DetailInspectorPane {
                                id: searchInspector
                                Layout.preferredWidth: 360
                                Layout.fillHeight: true
                                item: win.selectedSearchItem
                                onInstallRequested: function(it, mode, addMenu, cat) {
                                    backend.installAppWithOptions(it, mode, addMenu, cat)
                                }
                                onPreviewPkgbuildRequested: function(it, mode, cat) { pkgbuildDialog.openPreview(it, mode, cat) }
                                onScanPageRequested: function(url) { backend.scanWebpage(url) }
                                onScriptConfirmRequested: function(it) { win.promptScriptConfirm(it) }
                                onUninstallRequested: function(it) { win.promptUninstall(it) }
                            }
                        }
                    }
                }

                // TAB 2: Downloads (Master-Detail: .AppImage, .pkg.tar.*, .deb, Linux archives, .flatpakref, scripts)
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 56
                            color: "#111115"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        text: backend.downloadsCount > 0
                                              ? qsTr("%1 installable package(s) in Downloads").arg(win.formatCount(backend.downloadsCount, translator.language))
                                              : qsTr("Downloads Folder")
                                        color: "#ececf4"
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: backend.downloadsDir
                                        color: "#78788a"
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                }

                                Rectangle {
                                    implicitWidth: changeDirLbl.implicitWidth + 18
                                    implicitHeight: 32
                                    radius: theme.radius
                                    color: changeDirMouse.containsMouse ? "#25252e" : "#1c1c23"
                                    border.color: "#2c2c37"
                                    border.width: 1

                                    Label {
                                        id: changeDirLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Change Folder…")
                                        color: "#d4d4e0"
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }

                                    MouseArea {
                                        id: changeDirMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: folderDialog.open()
                                    }
                                }

                                Rectangle {
                                    implicitWidth: refreshDlLbl.implicitWidth + 18
                                    implicitHeight: 32
                                    radius: theme.radius
                                    color: refreshDlMouse.containsMouse ? "#25252e" : "#1c1c23"
                                    border.color: "#2c2c37"
                                    border.width: 1

                                    Label {
                                        id: refreshDlLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Refresh")
                                        color: "#d4d4e0"
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }

                                    MouseArea {
                                        id: refreshDlMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.refreshDownloads()
                                    }
                                }

                                Rectangle {
                                    implicitWidth: pickFileLbl.implicitWidth + 22
                                    implicitHeight: 32
                                    radius: theme.radius
                                    color: backend.busy ? "#2a2a32" : theme.accent
                                    opacity: pickFileMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                                    Label {
                                        id: pickFileLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Install File…")
                                        color: backend.busy ? "#8a8a98" : theme.accentForeground
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        id: pickFileMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.busy
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: fileDialog.open()
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: "#1f1f27"
                            }
                        }

                        // Empty Downloads state
                        Item {
                            visible: backend.downloadsCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 500)
                                spacing: 14

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("No packages found in Downloads")
                                    color: "#f0f0f5"
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Drop an .AppImage, .pkg.tar.*, .deb, .tar.gz/.tar.xz/.zip archive, or .flatpakref into %1 and it will appear here automatically.").arg(backend.downloadsDir)
                                    color: "#9494a6"
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    implicitWidth: emptyPickLbl.implicitWidth + 28
                                    implicitHeight: 38
                                    radius: theme.radius
                                    color: backend.busy ? "#2a2a32" : theme.accent
                                    opacity: emptyPickMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                                    Label {
                                        id: emptyPickLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Choose Package or Archive…")
                                        color: backend.busy ? "#8a8a98" : theme.accentForeground
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        id: emptyPickMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.busy
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: fileDialog.open()
                                    }
                                }
                            }
                        }

                        // Master-Detail Downloads list
                        RowLayout {
                            visible: backend.downloadsCount > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0

                            ListView {
                                id: downloadsList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 8
                                topMargin: 12
                                bottomMargin: 20
                                model: backend.downloadPackages
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    property bool isInstallable: modelData.installable !== false
                                    width: downloadsList.width
                                    height: dlCard.implicitHeight

                                    Rectangle {
                                        id: dlCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        implicitHeight: dlCol.implicitHeight + 22
                                        radius: theme.radius
                                        opacity: isInstallable ? 1.0 : 0.48
                                        color: !isInstallable
                                               ? (index === win.selectedDownloadIndex ? "#17171d" : "#121216")
                                               : (index === win.selectedDownloadIndex ? "#1c1c25" : "#15151a")
                                        border.color: index === win.selectedDownloadIndex
                                                      ? (isInstallable ? theme.accent : "#4c4c5c")
                                                      : (isInstallable ? "#24242e" : "#1c1c24")
                                        border.width: 1

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedDownloadIndex = index
                                        }

                                        ColumnLayout {
                                            id: dlCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 5

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: modelData.displayName || modelData.name
                                                    color: isInstallable ? "#f4f4f8" : "#8e8e9e"
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                Rectangle {
                                                    visible: !isInstallable
                                                    implicitWidth: dlUnavailLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#2b1d20"
                                                    Label {
                                                        id: dlUnavailLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Unavailable")
                                                        color: "#d4909a"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    implicitWidth: dlKindLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#252736"
                                                    Label {
                                                        id: dlKindLbl
                                                        anchors.centerIn: parent
                                                        text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                        color: theme.accent
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.version || "").length > 0
                                                    implicitWidth: dlVerLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: dlVerLbl
                                                        anchors.centerIn: parent
                                                        text: modelData.version || ""
                                                        color: "#9898aa"
                                                        font.pixelSize: 11
                                                        font.family: "monospace"
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.sizeLabel || "").length > 0
                                                    implicitWidth: dlSizeLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: dlSizeLbl
                                                        anchors.centerIn: parent
                                                        text: modelData.sizeLabel || ""
                                                        color: "#8e8ea2"
                                                        font.pixelSize: 10
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    implicitWidth: dlUpdLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: theme.accent
                                                    Label {
                                                        id: dlUpdLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Newer than %1").arg(modelData.installedVersion || "")
                                                        color: theme.accentForeground
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.installedByParcel) && !modelData.updateAvailable
                                                    implicitWidth: dlInstLbl.implicitWidth + 10
                                                    implicitHeight: 19
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1c2e20"
                                                    Label {
                                                        id: dlInstLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Installed")
                                                        color: "#8ce09b"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Medium
                                                    }
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                text: modelData.unavailableReason || ""
                                                color: "#c88d96"
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: modelData.fileName + (modelData.modifiedAt ? ("  ·  " + win.formatCheckedTime(modelData.modifiedAt, translator.language)) : "")
                                                color: "#7c7c90"
                                                font.pixelSize: 11
                                                font.family: "monospace"
                                                elide: Text.ElideMiddle
                                            }
                                        }
                                    }
                                }
                            }

                            DetailInspectorPane {
                                id: downloadsInspector
                                Layout.preferredWidth: 360
                                Layout.fillHeight: true
                                item: win.selectedDownloadItem
                                onInstallRequested: function(it, mode, addMenu, cat) {
                                    backend.installAppWithOptions(it, mode, addMenu, cat)
                                }
                                onPreviewPkgbuildRequested: function(it, mode, cat) { pkgbuildDialog.openPreview(it, mode, cat) }
                                onScanPageRequested: function(url) { backend.scanWebpage(url) }
                                onScriptConfirmRequested: function(it) { win.promptScriptConfirm(it) }
                                onUninstallRequested: function(it) { win.promptUninstall(it) }
                            }
                        }
                    }
                }

                // TAB 3: System Utilities (Repos, COPR, RPM Fusion, .rpmnew/.rpmsave, DNF History, Maintenance)
                UtilitiesPane {
                    onOpenDuplicateCleanerRequested: duplicateMenuDialog.open()
                }

                // TAB 4: Optional Firmware Updates (fwupd / LVFS)
                FirmwarePane {}
            }

            // Collapsible Activity Log drawer
            Rectangle {
                visible: win.logVisible
                Layout.fillWidth: true
                Layout.preferredHeight: 180
                color: "#0b0b0d"

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: "#262630"
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Activity Log")
                            color: "#c4c4d2"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: qsTr("Clear")
                            color: "#88889a"
                            font.pixelSize: 12
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.clearLog()
                            }
                        }
                        Label {
                            Layout.leftMargin: 12
                            text: qsTr("Close")
                            color: "#88889a"
                            font.pixelSize: 12
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.logVisible = false
                            }
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        TextArea {
                            readOnly: true
                            text: backend.activityLog.length > 0 ? backend.activityLog : qsTr("No activity yet.")
                            color: "#b4b8c8"
                            font.family: "monospace"
                            font.pixelSize: 12
                            background: null
                            wrapMode: TextArea.Wrap
                        }
                    }
                }
            }
        }

        // Options overlay
        OptionsOverlay {
            anchors.fill: parent
            visible: win.optionsVisible
            onDismissed: win.optionsVisible = false
        }

        // Keyboard shortcuts overlay
        ShortcutOverlay {
            anchors.fill: parent
            visible: win.helpVisible
            onDismissed: win.helpVisible = false
        }

        // Administrator password prompt
        AuthDialog {
            id: authDialog
            anchors.centerIn: parent
            onSubmitted: function(password) { backend.submitAuthPassword(password) }
            onCancelled: backend.cancelAuthPrompt()
        }

        // Online update source dialog
        OnlineSourceDialog {
            id: onlineSourceDialog
            anchors.centerIn: parent
            onSubmitted: function(appId, sourceText) { backend.setOnlineSource(appId, sourceText) }
        }

        // Publish verified converted package to the AUR
        AurPublishDialog {
            id: aurPublishDialog
            anchors.centerIn: parent
            onOpenAccountSetupRequested: { win.helpVisible = false; win.optionsVisible = true }
            onExportedDir: function(dirPath) { installedInspector.lastAurExportDir = dirPath }
        }

        // Duplicate / broken launcher entries cleanup dialog
        DuplicateMenuDialog {
            id: duplicateMenuDialog
            anchors.centerIn: parent
        }

        // Editable RPM .spec preview & rpmlint dialog
        PkgbuildPreviewDialog {
            id: pkgbuildDialog
            anchors.centerIn: parent
        }

        // Multi-version DNF package downgrade dialog
        DowngradeDialog {
            id: downgradeDialog
            anchors.centerIn: parent
        }

        // Window-wide Drag & Drop target for local .AppImage / .deb / .rpm / .pkg.tar.* / archives
        DropArea {
            id: fileDropArea
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: function(drop) {
                if (drop.hasUrls && drop.urls.length > 0) {
                    const loaded = backend.inspectDroppedFile(drop.urls[0].toString())
                    if (loaded && loaded.filePath) {
                        win.activeTab = 2
                        for (let i = 0; i < backend.downloadPackages.length; ++i) {
                            if (backend.downloadPackages[i].filePath === loaded.filePath) {
                                win.selectedDownloadIndex = i
                                break
                            }
                        }
                    }
                }
            }

            Rectangle {
                visible: fileDropArea.containsDrag
                anchors.fill: parent
                color: Qt.rgba(0.05, 0.06, 0.09, 0.86)
                z: 999

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 64, 440)
                    implicitHeight: dropCol.implicitHeight + 48
                    radius: theme.radius
                    color: "#171822"
                    border.color: theme.accent
                    border.width: 2

                    ColumnLayout {
                        id: dropCol
                        anchors.centerIn: parent
                        width: parent.width - 36
                        spacing: 10

                        Image {
                            Layout.alignment: Qt.AlignHCenter
                            source: "qrc:/parcel.png"
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 52
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Drop Package to Inspect & Install")
                            color: "#f4f4f8"
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Supports .AppImage, .deb, .rpm, .pkg.tar.*, Linux archives, and .flatpakref")
                            color: "#98a0b8"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }

        // Local package / AppImage / archive / .deb / .rpm file chooser
        FileDialog {
            id: fileDialog
            title: qsTr("Install Package, AppImage, .deb, .rpm, or Archive")
            currentFolder: "file://" + backend.downloadsDir
            nameFilters: [
                qsTr("All Linux packages (*.AppImage *.appimage *.pkg.tar.zst *.pkg.tar.xz *.pkg.tar.gz *.pkg.tar *.deb *.rpm *.tar.gz *.tgz *.tar.xz *.txz *.tar.bz2 *.tar.zst *.zip *.flatpakref *.sh *.run *.bin)"),
                qsTr("AppImage files (*.AppImage *.appimage)"),
                qsTr("Arch Linux packages (*.pkg.tar.zst *.pkg.tar.xz *.pkg.tar.gz *.pkg.tar)"),
                qsTr("Debian/Ubuntu packages (*.deb)"),
                qsTr("Fedora/RPM packages (*.rpm)"),
                qsTr("Linux archives (*.tar.gz *.tgz *.tar.xz *.txz *.tar.bz2 *.tar.zst *.zip)"),
                qsTr("All files (*)")
            ]
            onAccepted: backend.installLocalFile(selectedFile.toString())
        }

        // Downloads folder chooser
        FolderDialog {
            id: folderDialog
            title: qsTr("Choose Downloads Folder")
            currentFolder: "file://" + backend.downloadsDir
            onAccepted: backend.setDownloadsDir(selectedFolder.toString())
        }

        // Previous-version cleanup confirmation dialog
        ConfirmDialog {
            id: previousVersionDialog
            anchors.centerIn: parent
            width: Math.min(parent ? parent.width - 48 : 480, 480)
            mode: "previous-version"
            confirmLabel: qsTr("Remove Old Version")
            cancelLabel: qsTr("Keep Both")
            onConfirmed: backend.confirmRemovePreviousVersion()
            onCancelled: backend.dismissPreviousVersionPrompt()
            onRejected: backend.dismissPreviousVersionPrompt()
        }

        // Uninstall / forget / script / quit confirmation dialog
        ConfirmDialog {
            id: confirmDialog
            anchors.centerIn: parent
            onConfirmed: {
                if (mode === "uninstall") {
                    backend.uninstallApp(targetId)
                } else if (mode === "forget") {
                    backend.forgetApp(targetId)
                } else if (mode === "script" && win.pendingScriptItem) {
                    const it = win.pendingScriptItem
                    win.pendingScriptItem = null
                    backend.installAppWithOptions(it, "default", false, "Auto (Recommended)")
                } else if (mode === "quit") {
                    backend.cancelOperation()
                    Qt.quit()
                }
            }
        }
    }
}
