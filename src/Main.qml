import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import "modernrust"

ApplicationWindow {
    id: win
    width: 1220
    height: 760
    minimumWidth: 920
    minimumHeight: 540
    visible: true
    title: "Parcel"
    color: theme.bg

    Material.theme: theme.isDark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property int activeTab: 0 // 0 = Installed, 1 = Discover, 2 = Downloads, 3 = Utilities, 4 = Firmware, 5 = Settings
    property int lastNonSettingsTab: 0
    property bool helpVisible: false
    property bool logVisible: false
    property int selectedInstalledIndex: 0
    property int selectedSearchIndex: 0
    property int selectedDownloadIndex: 0
    property var pendingScriptItem: null
    property bool typingActive: searchField.activeFocus || authDialog.opened || confirmDialog.opened || previousVersionDialog.opened || onlineSourceDialog.opened || duplicateMenuDialog.opened || specDialog.opened || downgradeDialog.opened || coprPublishDialog.opened || win.activeTab === 5

    function openSettings() {
        win.helpVisible = false
        if (win.activeTab !== 5)
            win.lastNonSettingsTab = win.activeTab
        win.activeTab = 5
    }

    function closeSettings() {
        if (win.activeTab === 5)
            win.activeTab = win.lastNonSettingsTab
    }

    function toggleSettings() {
        if (win.activeTab === 5)
            closeSettings()
        else
            openSettings()
    }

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

    function formatKindBadge(kind) {
        if (kind === "flatpakbundle") return ".FLATPAK"
        if (kind === "flatpakref") return ".FLATPAKREF"
        if (kind === "rpm") return ".RPM"
        if (kind === "deb") return ".DEB"
        if (kind === "appimage") return "APPIMAGE"
        if (kind === "archive") return "ARCHIVE"
        if (kind === "webpage") return "WEBSITE"
        if (kind === "script") return "SCRIPT"
        return (kind || "").toUpperCase()
    }

    function sourceBadgeLabel(source, repo, kind) {
        if (source === "repo")
            return repo ? repo.toUpperCase() : "FEDORA"
        if (source === "copr")
            return "COPR"
        if (source === "github")
            return "GITHUB"
        if (source === "web")
            return repo ? repo : "WEB"
        if (source === "flatpak") {
            if (kind === "flatpakbundle") return ".FLATPAK"
            if (kind === "flatpakref") return ".FLATPAKREF"
            return "FLATHUB"
        }
        if (source === "local-pkg")
            return "RPM"
        if (source === "local") {
            if (kind === "archive" || repo === "archive") return "ARCHIVE"
            if (kind === "deb" || repo === "deb") return ".DEB"
            if (kind === "rpm" || repo === "rpm") return ".RPM"
            if (kind === "script" || repo === "script") return "SCRIPT"
            if (kind === "flatpakbundle") return ".FLATPAK"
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
                backend.checkUpdates(false)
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
            if (win.selectedSearchIndex >= backend.searchResultsCount)
                win.selectedSearchIndex = Math.max(0, backend.searchResultsCount - 1)
        }
        function onDownloadsChanged() {
            if (win.selectedDownloadIndex >= backend.downloadPackages.length)
                win.selectedDownloadIndex = Math.max(0, backend.downloadPackages.length - 1)
        }
    }

    // Application shortcuts; single-character keys yield while typing in inputs.
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = !win.helpVisible } }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: win.toggleSettings() }
    Shortcut { sequence: "Ctrl+,"; context: Qt.ApplicationShortcut; onActivated: win.toggleSettings() }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: theme.toggleDarkMode() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: win.runPrimaryAction() }
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+F"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 0 } }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 1 } }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 2; if (backend.downloadsCount === 0) backend.refreshDownloads() } }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 3 } }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 4 } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: backend.checkUpdates(false) }
    Shortcut { sequence: "Shift+U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: if (backend.selectedUpdateCount > 0 && !backend.busy) backend.updateSelected() }
    Shortcut { sequence: "D"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && win.activeTab === 0; onActivated: backend.discoverInstalledApps() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: win.logVisible = !win.logVisible }
    Shortcut {
        sequence: "X"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible && win.activeTab === 0
        onActivated: {
            if (win.selectedInstalledApp && !backend.busy)
                win.promptUninstall(win.selectedInstalledApp)
        }
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible
        onActivated: {
            if (win.activeTab === 0)
                win.selectedInstalledIndex = Math.min(Math.max(0, backend.installedApps.length - 1), win.selectedInstalledIndex + 1)
            else if (win.activeTab === 1)
                win.selectedSearchIndex = Math.min(Math.max(0, backend.searchResultsCount - 1), win.selectedSearchIndex + 1)
            else
                win.selectedDownloadIndex = Math.min(Math.max(0, backend.downloadPackages.length - 1), win.selectedDownloadIndex + 1)
        }
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible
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
            if (win.activeTab === 5) {
                win.closeSettings()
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

            // ModernRust Fluent Header Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                color: theme.surface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 8

                    // Brand mark + title
                    RowLayout {
                        spacing: 8
                        Image {
                            source: "qrc:/parcel.png"
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                        Label {
                            text: "Parcel"
                            color: theme.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                    }

                    // ModernRust SegmentedPill Navigation
                    SegmentedPill {
                        Layout.leftMargin: 4
                        compact: true
                        currentIndex: win.activeTab < 5 ? win.activeTab : -1
                        items: [
                            { label: qsTr("Installed"), icon: "package", badge: backend.installedCount },
                            { label: qsTr("Discover"), icon: "search" },
                            { label: qsTr("Downloads"), icon: "download", badge: backend.downloadsCount },
                            { label: qsTr("Utilities"), icon: "wrench" },
                            { label: qsTr("Firmware"), icon: "cpu", badge: backend.firmwareUpdateCount }
                        ]
                        onActivated: function(idx) {
                            win.activeTab = idx
                            if (idx === 1)
                                searchField.forceActiveFocus()
                            else if (idx === 2 && backend.downloadsCount === 0)
                                backend.refreshDownloads()
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Update Selected CTA
                    ModernButton {
                        visible: backend.updateCount > 0
                        compact: true
                        text: qsTr("Update (%1)").arg(win.formatCount(backend.selectedUpdateCount, translator.language))
                        variant: "filled"
                        role: "primary"
                        iconName: "arrow_down"
                        enabled: !backend.busy && backend.selectedUpdateCount > 0
                        onClicked: backend.updateSelected()
                    }

                    // Check Updates button (non-blocking background check)
                    ModernButton {
                        compact: true
                        text: backend.checkingUpdates ? qsTr("Checking…") : qsTr("Check Updates")
                        variant: "outline"
                        iconName: "refresh"
                        enabled: !backend.checkingUpdates
                        tooltipText: qsTr("Check all packages for updates (U)")
                        onClicked: backend.checkUpdates(false)
                    }

                    // Light / Dark Mode FluentSwitch
                    FluentSwitch {
                        checked: theme.isDark
                        iconName: theme.isDark ? "moon" : "sun"
                        onToggled: function(dark) { theme.setDarkMode(dark) }
                    }

                    // Settings Page button
                    ModernButton {
                        compact: true
                        variant: win.activeTab === 5 ? "filled" : "ghost"
                        role: win.activeTab === 5 ? "primary" : "secondary"
                        iconName: "settings"
                        tooltipText: qsTr("Settings & Developer Mode (O / Ctrl+,)")
                        onClicked: win.toggleSettings()
                    }

                    // Activity Log button
                    ModernButton {
                        compact: true
                        variant: win.logVisible ? "filled" : "ghost"
                        role: win.logVisible ? "primary" : "secondary"
                        iconName: "terminal"
                        tooltipText: qsTr("Activity Log (L)")
                        onClicked: win.logVisible = !win.logVisible
                    }

                    // Shortcuts Help button
                    ModernButton {
                        compact: true
                        variant: win.helpVisible ? "filled" : "ghost"
                        role: win.helpVisible ? "primary" : "secondary"
                        iconName: "info"
                        tooltipText: qsTr("Keyboard Shortcuts (?)")
                        onClicked: {
                            win.helpVisible = !win.helpVisible
                        }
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

            // Single ModernRust Toast Notification Banner (with Dismiss button; no duplicate second bar)
            Item {
                visible: backend.toastMessage.length > 0 || backend.errorMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: toastBanner.implicitHeight + 16

                ModernToast {
                    id: toastBanner
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    role: backend.errorMessage.length > 0 ? "danger" : (backend.toastShowUpdatesAction ? "info" : "success")
                    message: backend.errorMessage.length > 0 ? backend.errorMessage : backend.toastMessage
                    actionText: (backend.errorMessage.length === 0 && backend.toastShowUpdatesAction) ? qsTr("View Updates") : ""
                    onActionClicked: {
                        win.activeTab = 0
                        backend.dismissToast()
                    }
                    onDismissed: {
                        if (backend.errorMessage.length > 0)
                            backend.clearError()
                        else
                            backend.dismissToast()
                    }
                }
            }

            // Active operation progress banner (shown only while an operation is actively running)
            Rectangle {
                visible: backend.busy
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                color: theme.surface

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        ModernIcon {
                            name: "refresh"
                            size: 15
                            color: theme.accent
                            RotationAnimator on rotation {
                                from: 0
                                to: 360
                                duration: 1000
                                loops: Animation.Infinite
                                running: backend.busy
                            }
                        }

                        Label {
                            Layout.fillWidth: !(backend.busyDetail.length > 0)
                            text: backend.busyAction
                            color: theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }

                        Label {
                            visible: backend.busyDetail.length > 0
                            Layout.fillWidth: true
                            text: "· " + backend.busyDetail
                            color: theme.textFaint
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }

                        ModernButton {
                            text: qsTr("Cancel")
                            variant: "outline"
                            role: "danger"
                            compact: true
                            onClicked: backend.cancelOperation()
                        }
                    }

                    ModernProgressBar {
                        Layout.fillWidth: true
                        value: backend.busyProgress
                        showPercentage: backend.busyProgress >= 0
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
                            Layout.preferredHeight: 50
                            color: theme.surface

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                spacing: 10

                                Label {
                                    text: qsTr("%n apps", "", backend.installedCount)
                                    color: theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    text: "·"
                                    color: theme.textFaint
                                    font.pixelSize: 13
                                }

                                Label {
                                    text: backend.updateCount > 0
                                          ? qsTr("%n updates available", "", backend.updateCount)
                                          : qsTr("All apps are up to date")
                                    color: backend.updateCount > 0 ? theme.accent : theme.textMuted
                                    font.pixelSize: 13
                                    font.weight: backend.updateCount > 0 ? Font.DemiBold : Font.Normal
                                }

                                ModernChip {
                                    compact: true
                                    text: qsTr("Explicit Only")
                                    selected: backend.explicitOnlyFilter
                                    onClicked: backend.setExplicitOnlyFilter(!backend.explicitOnlyFilter)
                                }

                                ModernChip {
                                    visible: backend.updateCount > 0
                                    property bool allSelected: backend.selectedUpdateCount >= backend.updateCount && backend.updateCount > 0
                                    compact: true
                                    text: allSelected ? qsTr("Select None") : qsTr("Select All")
                                    selected: allSelected
                                    onClicked: backend.selectAllUpdates(!allSelected)
                                }

                                Item { Layout.fillWidth: true }

                                Label {
                                    visible: backend.lastCheckedAt.length > 0
                                    text: qsTr("Checked %1").arg(win.formatCheckedTime(backend.lastCheckedAt, translator.language))
                                    color: theme.textFaint
                                    font.pixelSize: 12
                                }

                                ModernButton {
                                    visible: backend.duplicateMenuCount > 0
                                    text: qsTr("Clean Duplicates (%1)").arg(backend.duplicateMenuCount)
                                    variant: "outline"
                                    role: "danger"
                                    iconName: "layers"
                                    compact: true
                                    onClicked: duplicateMenuDialog.open()
                                }

                                ModernButton {
                                    text: qsTr("Discover Installed")
                                    variant: "outline"
                                    iconName: "sparkles"
                                    compact: true
                                    onClicked: backend.discoverInstalledApps()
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
                                    color: theme.text
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Fedora repos, RPM Fusion, COPR, Flathub, GitHub Releases, and the web — or install native .rpm, AppImages, .deb, and archives from Downloads.")
                                    color: theme.textMuted
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 10

                                    ModernButton {
                                        text: qsTr("Search for Apps")
                                        variant: "filled"
                                        role: "primary"
                                        iconName: "search"
                                        onClicked: {
                                            win.activeTab = 1
                                            searchField.forceActiveFocus()
                                        }
                                    }

                                    ModernButton {
                                        text: qsTr("Discover Installed")
                                        variant: "outline"
                                        iconName: "sparkles"
                                        onClicked: backend.discoverInstalledApps()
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
                                spacing: 10
                                topMargin: 14
                                bottomMargin: 20
                                model: backend.installedApps
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isSel: index === win.selectedInstalledIndex
                                    width: installedList.width
                                    height: appCard.implicitHeight

                                    Rectangle {
                                        id: appCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 18
                                        anchors.rightMargin: 18
                                        implicitHeight: cardCol.implicitHeight + 24
                                        radius: theme.radiusLg
                                        color: isSel ? theme.cardSelected : (appMouse.containsMouse ? theme.surfaceHover : theme.surface)
                                        border.color: isSel ? theme.accent : (modelData.updateAvailable ? theme.warningBorder : theme.border)
                                        border.width: isSel ? 1.5 : 1

                                        Behavior on color { ColorAnimation { duration: 100 } }

                                        MouseArea {
                                            id: appMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedInstalledIndex = index
                                        }

                                        ColumnLayout {
                                            id: cardCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 6

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Rectangle {
                                                    visible: Boolean(modelData.updateAvailable && !modelData.versionLocked)
                                                    implicitWidth: 18
                                                    implicitHeight: 18
                                                    radius: theme.radiusSm
                                                    color: modelData.selectedForUpdate ? theme.accent : theme.inputBg
                                                    border.color: modelData.selectedForUpdate ? theme.accent : theme.borderStrong
                                                    border.width: 1

                                                    ModernIcon {
                                                        anchors.centerIn: parent
                                                        visible: Boolean(modelData.selectedForUpdate)
                                                        name: "check"
                                                        size: 11
                                                        color: theme.accentForeground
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
                                                    color: theme.text
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                ModernBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: (modelData.installedVersion || "").length > 0
                                                    text: modelData.installedVersion || ""
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.versionLocked)
                                                    text: qsTr("LOCKED")
                                                    role: "warning"
                                                    iconName: "lock"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    text: qsTr("Update: %1").arg(modelData.latestVersion || "")
                                                    role: "primary"
                                                    iconName: "arrow_down"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    text: modelData.inMenu
                                                          ? (modelData.menuCategory || qsTr("In Launcher"))
                                                          : qsTr("Not in Launcher")
                                                    role: modelData.inMenu ? "success" : "warning"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.missingFromSystem)
                                                    text: qsTr("Removed externally")
                                                    role: "danger"
                                                    compact: true
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || modelData.updateNote || "").length > 0
                                                text: modelData.description || modelData.updateNote || ""
                                                color: theme.textMuted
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
                                Layout.preferredWidth: 370
                                Layout.fillHeight: true
                                app: win.selectedInstalledApp
                                onSetOnlineSourceRequested: function(a) { onlineSourceDialog.openForApp(a) }
                                onInspectSpecRequested: function(a) { specDialog.openForInstalledApp(a) }
                                onDowngradeRequested: function(a) { downgradeDialog.openForPackage(a.packageId || a.name, a.installedVersion || "") }
                                onPublishCoprRequested: function(a) { coprPublishDialog.openForApp(a) }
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
                            Layout.preferredHeight: searchHeaderCol.implicitHeight + 24
                            color: theme.surface

                            ColumnLayout {
                                id: searchHeaderCol
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 20
                                anchors.topMargin: 12
                                anchors.bottomMargin: 12
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 40
                                        radius: theme.radiusMd
                                        color: theme.inputBg
                                        border.color: searchField.activeFocus ? theme.accent : theme.inputBorder
                                        border.width: searchField.activeFocus ? 2 : 1

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.IBeamCursor
                                            onClicked: searchField.forceActiveFocus()
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 10
                                            spacing: 8

                                            ModernIcon {
                                                name: "search"
                                                size: 16
                                                color: searchField.activeFocus ? theme.accent : theme.textMuted
                                            }

                                            Item {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                clip: true

                                                Text {
                                                    anchors.fill: parent
                                                    verticalAlignment: Text.AlignVCenter
                                                    visible: searchField.text.length === 0
                                                    text: qsTr("Search apps, owner/repo, or website URL (e.g. artcraft, obsidian, getartcraft.com)…")
                                                    color: theme.textFaint
                                                    font.pixelSize: 13
                                                    elide: Text.ElideRight
                                                }

                                                TextInput {
                                                    id: searchField
                                                    anchors.fill: parent
                                                    verticalAlignment: TextInput.AlignVCenter
                                                    color: theme.text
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

                                            ModernButton {
                                                visible: searchField.text.length > 0
                                                variant: "ghost"
                                                iconName: "close"
                                                compact: true
                                                onClicked: {
                                                    searchField.text = ""
                                                    backend.search("")
                                                    searchField.forceActiveFocus()
                                                }
                                            }
                                        }
                                    }

                                    ModernButton {
                                        implicitHeight: 40
                                        text: qsTr("Search")
                                        variant: "filled"
                                        role: "primary"
                                        iconName: "search"
                                        onClicked: {
                                            win.selectedSearchIndex = 0
                                            backend.search(searchField.text)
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

                                        delegate: ModernChip {
                                            required property var modelData
                                            compact: true
                                            text: modelData.label
                                            selected: backend.sourceFilter === modelData.key
                                            onClicked: backend.setSourceFilter(modelData.key)
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    Label {
                                        visible: !backend.searching && (backend.searchQuery.length > 0 || backend.searchResultsCount > 0)
                                        text: qsTr("%n results", "", backend.searchResultsCount)
                                        color: theme.textFaint
                                        font.pixelSize: 12
                                    }
                                }

                                // Dynamic Discover Category filter bar (visible once categorized results arrive)
                                Flow {
                                    visible: backend.searchCategories.length > 1
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Label {
                                        text: qsTr("Category:")
                                        color: theme.textFaint
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                        topPadding: 5
                                        rightPadding: 2
                                    }

                                    Repeater {
                                        model: backend.searchCategories
                                        delegate: ModernChip {
                                            required property var modelData
                                            compact: true
                                            text: modelData.label + " (" + modelData.count + ")"
                                            selected: backend.categoryFilter === modelData.key
                                            onClicked: {
                                                win.selectedSearchIndex = 0
                                                backend.setCategoryFilter(modelData.key)
                                            }
                                        }
                                    }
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

                        // Loading indicator
                        Item {
                            visible: backend.searching && backend.searchResultsCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: 320
                                spacing: 12

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Searching Fedora repos, COPR, Flathub, GitHub & Web…")
                                    color: theme.textMuted
                                    font.pixelSize: 13
                                }

                                ModernProgressBar {
                                    Layout.fillWidth: true
                                    value: -1
                                }
                            }
                        }

                        // Initial search guide
                        Item {
                            visible: !backend.searching && backend.searchQuery.length === 0 && backend.searchResultsCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 540)
                                spacing: 14

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 52
                                    Layout.preferredHeight: 52
                                    radius: 26
                                    color: theme.accentBg

                                    ModernIcon {
                                        anchors.centerIn: parent
                                        name: "search"
                                        size: 24
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Find apps across Fedora, COPR, Flathub, GitHub & Web")
                                    color: theme.text
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Fedora repositories, RPM Fusion, COPR, Flathub, GitHub Releases (.rpm, .AppImage, .deb, archives), local Downloads, or scan web pages for Linux downloads.")
                                    color: theme.textMuted
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }

                                Flow {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 8

                                    Repeater {
                                        model: ["ripgrep", "btop", "obsidian", "zed", "spotify", "vlc"]
                                        delegate: ModernChip {
                                            required property string modelData
                                            text: modelData
                                            iconName: "search"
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

                        // No results state
                        Item {
                            visible: !backend.searching && backend.searchQuery.length > 0 && backend.searchResultsCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 8
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("No results for \"%1\"").arg(backend.searchQuery)
                                    color: theme.text
                                    font.pixelSize: 16
                                    font.weight: Font.Medium
                                }
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Try another keyword or switch source filters above.")
                                    color: theme.textMuted
                                    font.pixelSize: 13
                                }
                            }
                        }

                        // Master-Detail results
                        RowLayout {
                            visible: backend.searchResultsCount > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 0

                            ListView {
                                id: resultsList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 10
                                topMargin: 10
                                bottomMargin: 20
                                model: backend.searchResults
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                section.property: "categoryLabel"
                                section.criteria: ViewSection.FullString
                                section.delegate: Item {
                                    required property string section
                                    width: resultsList.width
                                    height: 36

                                    RowLayout {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.leftMargin: 20
                                        anchors.rightMargin: 20
                                        anchors.bottomMargin: 4
                                        spacing: 8

                                        Rectangle {
                                            width: 6
                                            height: 6
                                            radius: 3
                                            color: section === "Unavailable" ? theme.danger : theme.accent
                                        }

                                        Label {
                                            text: section.toUpperCase()
                                            color: theme.textMuted
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.7
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            height: 1
                                            color: theme.divider
                                        }
                                    }
                                }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isInstallable: modelData.installable !== false
                                    readonly property bool isSel: index === win.selectedSearchIndex
                                    width: resultsList.width
                                    height: resCard.implicitHeight

                                    Rectangle {
                                        id: resCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 18
                                        anchors.rightMargin: 18
                                        implicitHeight: resCol.implicitHeight + 24
                                        radius: theme.radiusLg
                                        opacity: isInstallable ? 1.0 : 0.55
                                        color: isSel ? theme.cardSelected : (resMouse.containsMouse ? theme.surfaceHover : theme.surface)
                                        border.color: isSel ? (isInstallable ? theme.accent : theme.borderStrong) : theme.border
                                        border.width: isSel ? 1.5 : 1

                                        Behavior on color { ColorAnimation { duration: 100 } }

                                        MouseArea {
                                            id: resMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedSearchIndex = index
                                        }

                                        ColumnLayout {
                                            id: resCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 6

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: modelData.source === "github" && !modelData.assetName
                                                          ? (modelData.repository || modelData.name)
                                                          : (modelData.displayName || modelData.name)
                                                    color: isInstallable ? theme.text : theme.textFaint
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                ModernBadge {
                                                    visible: isInstallable && Boolean(modelData.bestMatch) && backend.totalSearchResultsCount > 1
                                                    text: qsTr("Best")
                                                    role: "success"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: !isInstallable
                                                    text: qsTr("Unavailable")
                                                    role: "danger"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    role: modelData.source === "repo" ? "primary" : "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.kind && modelData.kind !== modelData.source && modelData.source !== "local" &&
                                                                     !(modelData.source === "flatpak" && (modelData.kind === "flatpakbundle" || modelData.kind === "flatpakref")))
                                                    text: win.formatKindBadge(modelData.kind)
                                                    role: "info"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: (modelData.version || "").length > 0
                                                    text: modelData.version || ""
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: (modelData.votesOrStars || 0) > 0
                                                    text: (modelData.source === "github" ? "★ " : "▲ ") + win.formatCount(modelData.votesOrStars, translator.language)
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.installedByParcel)
                                                    text: qsTr("Installed")
                                                    role: "success"
                                                    iconName: "circle_check"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: !modelData.installedByParcel && Boolean(modelData.installedOnSystem)
                                                    text: qsTr("On system")
                                                    role: "neutral"
                                                    compact: true
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                text: modelData.unavailableReason || ""
                                                color: theme.danger
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.WordWrap
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || "").length > 0
                                                text: modelData.description || ""
                                                color: isInstallable ? theme.textMuted : theme.textFaint
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.WordWrap
                                            }
                                        }
                                    }
                                }
                            }

                            DetailInspectorPane {
                                id: searchInspector
                                Layout.preferredWidth: 370
                                Layout.fillHeight: true
                                item: win.selectedSearchItem
                                onInstallRequested: function(it, mode, addMenu, cat) {
                                    backend.installAppWithOptions(it, mode, addMenu, cat)
                                }
                                onPreviewSpecRequested: function(it, mode, cat) { specDialog.openPreview(it, mode, cat) }
                                onScanPageRequested: function(url) { backend.scanWebpage(url) }
                                onScriptConfirmRequested: function(it) { win.promptScriptConfirm(it) }
                                onUninstallRequested: function(it) { win.promptUninstall(it) }
                            }
                        }
                    }
                }

                // TAB 2: Downloads (Master-Detail: .rpm, .AppImage, .deb, Linux archives, .flatpakref, scripts)
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 58
                            color: theme.surface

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
                                        color: theme.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    Label {
                                        text: backend.downloadsDir
                                        color: theme.textFaint
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                }

                                ModernButton {
                                    text: qsTr("Change Folder…")
                                    variant: "outline"
                                    iconName: "folder"
                                    compact: true
                                    onClicked: folderDialog.open()
                                }

                                ModernButton {
                                    text: qsTr("Refresh")
                                    variant: "outline"
                                    iconName: "refresh"
                                    compact: true
                                    onClicked: backend.refreshDownloads()
                                }

                                ModernButton {
                                    text: qsTr("Install File…")
                                    variant: "filled"
                                    role: "primary"
                                    iconName: "download"
                                    enabled: !backend.busy
                                    onClicked: fileDialog.open()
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

                        // Empty Downloads state
                        Item {
                            visible: backend.downloadsCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 500)
                                spacing: 14

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 52
                                    Layout.preferredHeight: 52
                                    radius: 26
                                    color: theme.accentBg

                                    ModernIcon {
                                        anchors.centerIn: parent
                                        name: "download"
                                        size: 24
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("No packages found in Downloads")
                                    color: theme.text
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Drop an .rpm, .AppImage, .deb, .flatpak, .flatpakref, or .tar.gz/.tar.xz/.zip archive into %1 and it will appear here automatically.").arg(backend.downloadsDir)
                                    color: theme.textMuted
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }

                                ModernButton {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    text: qsTr("Choose Package or Archive…")
                                    variant: "filled"
                                    role: "primary"
                                    iconName: "folder"
                                    enabled: !backend.busy
                                    onClicked: fileDialog.open()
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
                                spacing: 10
                                topMargin: 14
                                bottomMargin: 20
                                model: backend.downloadPackages
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isInstallable: modelData.installable !== false
                                    readonly property bool isSel: index === win.selectedDownloadIndex
                                    width: downloadsList.width
                                    height: dlCard.implicitHeight

                                    Rectangle {
                                        id: dlCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 18
                                        anchors.rightMargin: 18
                                        implicitHeight: dlCol.implicitHeight + 24
                                        radius: theme.radiusLg
                                        opacity: isInstallable ? 1.0 : 0.55
                                        color: isSel ? theme.cardSelected : (dlMouse.containsMouse ? theme.surfaceHover : theme.surface)
                                        border.color: isSel ? (isInstallable ? theme.accent : theme.borderStrong) : theme.border
                                        border.width: isSel ? 1.5 : 1

                                        Behavior on color { ColorAnimation { duration: 100 } }

                                        MouseArea {
                                            id: dlMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedDownloadIndex = index
                                        }

                                        ColumnLayout {
                                            id: dlCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 6

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: modelData.displayName || modelData.name
                                                    color: isInstallable ? theme.text : theme.textFaint
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                }

                                                ModernBadge {
                                                    visible: !isInstallable
                                                    text: qsTr("Unavailable")
                                                    role: "danger"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    role: "primary"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: (modelData.version || "").length > 0
                                                    text: modelData.version || ""
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: (modelData.sizeLabel || "").length > 0
                                                    text: modelData.sizeLabel || ""
                                                    role: "neutral"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    text: qsTr("Newer than %1").arg(modelData.installedVersion || "")
                                                    role: "warning"
                                                    compact: true
                                                }

                                                ModernBadge {
                                                    visible: Boolean(modelData.installedByParcel) && !modelData.updateAvailable
                                                    text: qsTr("Installed")
                                                    role: "success"
                                                    iconName: "circle_check"
                                                    compact: true
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                text: modelData.unavailableReason || ""
                                                color: theme.danger
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.WordWrap
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                text: modelData.fileName + (modelData.modifiedAt ? ("  ·  " + win.formatCheckedTime(modelData.modifiedAt, translator.language)) : "")
                                                color: theme.textFaint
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
                                Layout.preferredWidth: 370
                                Layout.fillHeight: true
                                item: win.selectedDownloadItem
                                onInstallRequested: function(it, mode, addMenu, cat) {
                                    backend.installAppWithOptions(it, mode, addMenu, cat)
                                }
                                onPreviewSpecRequested: function(it, mode, cat) { specDialog.openPreview(it, mode, cat) }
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

                // TAB 5: Settings Page (Themes, Updates, DNF Flags & Developer Mode / COPR RPM Repo Publishing)
                SettingsPane {
                    onBackRequested: win.closeSettings()
                }
            }

            // Collapsible Activity Log drawer
            Rectangle {
                visible: win.logVisible
                Layout.fillWidth: true
                Layout.preferredHeight: 190
                color: theme.surfaceAlt

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: theme.divider
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ModernIcon {
                            name: "terminal"
                            size: 14
                            color: theme.accent
                        }

                        Label {
                            text: qsTr("Activity Log")
                            color: theme.text
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        Item { Layout.fillWidth: true }

                        ModernButton {
                            text: qsTr("Clear")
                            variant: "ghost"
                            compact: true
                            onClicked: backend.clearLog()
                        }

                        ModernButton {
                            variant: "ghost"
                            iconName: "close"
                            compact: true
                            onClicked: win.logVisible = false
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        TextArea {
                            readOnly: true
                            text: backend.activityLog.length > 0 ? backend.activityLog : qsTr("No activity yet.")
                            color: theme.textMuted
                            font.family: "monospace"
                            font.pixelSize: 12
                            background: null
                            wrapMode: TextArea.Wrap
                        }
                    }
                }
            }
        }

        // Keyboard shortcuts overlay
        ShortcutOverlay {
            anchors.fill: parent
            visible: win.helpVisible
            onDismissed: win.helpVisible = false
        }

        // Developer Mode: Register & Publish to Fedora COPR RPM repository
        CoprPublishDialog {
            id: coprPublishDialog
            anchors.centerIn: parent
            onOpenSettingsRequested: win.openSettings()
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

        // Duplicate / broken launcher entries cleanup dialog
        DuplicateMenuDialog {
            id: duplicateMenuDialog
            anchors.centerIn: parent
        }

        // Editable Fedora RPM .spec preview & rpmlint dialog
        SpecPreviewDialog {
            id: specDialog
            anchors.centerIn: parent
        }

        // Multi-version DNF package downgrade dialog
        DowngradeDialog {
            id: downgradeDialog
            anchors.centerIn: parent
        }

        // Window-wide Drag & Drop target for local .rpm / .AppImage / .deb / archives / .flatpakref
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
                color: theme.scrim
                z: 999

                SectionCard {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 64, 440)
                    border.color: theme.accent
                    border.width: 2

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
                        color: theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Supports .rpm, .AppImage, .deb, .flatpak, .flatpakref, and Linux archives")
                        color: theme.textMuted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }

        // Local package / RPM / AppImage / archive / .deb file chooser
        FileDialog {
            id: fileDialog
            title: qsTr("Install Fedora RPM, Flatpak, AppImage, .deb, or Archive")
            currentFolder: "file://" + backend.downloadsDir
            nameFilters: [
                qsTr("All Linux packages (*.rpm *.AppImage *.appimage *.deb *.flatpak *.flatpakref *.tar.gz *.tgz *.tar.xz *.txz *.tar.bz2 *.tar.zst *.zip *.sh *.run *.bin)"),
                qsTr("Fedora RPM packages (*.rpm)"),
                qsTr("Flatpak bundles & refs (*.flatpak *.flatpakref)"),
                qsTr("AppImage files (*.AppImage *.appimage)"),
                qsTr("Debian/Ubuntu packages (*.deb)"),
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
