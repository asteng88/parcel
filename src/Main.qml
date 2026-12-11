import QtQuick
import QtQuick.Controls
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
    color: theme.background
    font.family: theme.fontFamily
    font.pixelSize: theme.fontBody

    Behavior on color { ColorAnimation { duration: theme.duration(280); easing.type: Easing.InOutQuad } }

    property int activeTab: 0 // 0 = Installed, 1 = Discover, 2 = Downloads
    property bool helpVisible: false
    property bool optionsVisible: false
    property bool logVisible: false
    property int selectedInstalledIndex: 0
    property int selectedSearchIndex: 0
    property int selectedDownloadIndex: 0
    property var pendingScriptItem: null
    property bool typingActive: searchField.inputFocus || authDialog.opened || confirmDialog.opened || previousVersionDialog.opened || onlineSourceDialog.opened || aurPublishDialog.opened || duplicateMenuDialog.opened || pkgbuildDialog.opened || win.optionsVisible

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
            return repo === "omarchy" ? "OMARCHY" : (repo ? repo.toUpperCase() : "REPO")
        if (source === "aur")
            return "AUR"
        if (source === "flatpak")
            return "FLATHUB"
        if (source === "github")
            return "GITHUB"
        if (source === "web")
            return "WEB"
        if (source === "local-pkg" || kind === "pkg")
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
            if (backend.authPromptPending) {
                authDialog.syncPrompt(
                    backend.authPromptMessage,
                    backend.authFingerprintActive,
                    backend.authFingerprintMessage,
                    backend.authPasswordRequired,
                    backend.authPasswordQueued,
                    backend.authPromptError,
                    backend.authPromptAttempt
                )
            } else if (authDialog.opened) {
                authDialog.dismissFromBackend()
            }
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
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceInputFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+F"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceInputFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1; searchField.forceInputFocus(); searchField.selectAll() } }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 0 } }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 1 } }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.optionsVisible = false; win.activeTab = 2; backend.refreshDownloads() } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: backend.checkUpdates() }
    Shortcut { sequence: "Shift+U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible && !win.optionsVisible; onActivated: if (backend.updateCount > 0 && !backend.busy) backend.updateAll() }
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
            } else if (searchField.inputFocus) {
                rootContent.forceActiveFocus()
            } else if (win.logVisible) {
                win.logVisible = false
            }
        }
    }

    // Native Omarchy underline tab button (spec/components/navigation.md: Tabs)
    component NavTab: Rectangle {
        id: navTab
        property string label: ""
        property int badgeCount: 0
        property bool badgeAccent: false
        property bool selected: false
        signal activated()

        readonly property bool hot: navMouse.containsMouse

        implicitWidth: navRow.implicitWidth + theme.space(22)
        Layout.fillHeight: true
        color: navMouse.pressed ? theme.pressedFill : (hot ? theme.hoverFill : "transparent")
        Behavior on color { ColorAnimation { duration: theme.duration(120) } }

        RowLayout {
            id: navRow
            anchors.centerIn: parent
            spacing: theme.space(6)

            Text {
                textFormat: Text.PlainText
                text: navTab.label
                color: navTab.selected ? theme.selectedText : (navTab.hot ? theme.foreground : theme.textDim)
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBody
                font.bold: navTab.selected
            }

            OmBadge {
                visible: navTab.badgeCount > 0
                text: win.formatCount(navTab.badgeCount, translator.language)
                tone: navTab.badgeAccent ? "accent" : (navTab.selected ? "accent" : "")
                filled: navTab.badgeAccent
            }
        }

        // Accent bottom bar marks the active tab (Omarchy Tabs pattern)
        Rectangle {
            visible: navTab.selected
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: theme.space(2)
            color: theme.accentColor
        }

        MouseArea {
            id: navMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: navTab.activated()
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

            // Top bar (window chrome on darkBackground, hairline track divider)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: theme.space(48)
                color: theme.darkBackground
                Behavior on color { ColorAnimation { duration: theme.duration(280); easing.type: Easing.InOutQuad } }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: theme.space(18)
                    anchors.rightMargin: theme.space(18)
                    spacing: theme.space(10)

                    // Brand mark + title
                    RowLayout {
                        spacing: theme.space(8)
                        Image {
                            source: "qrc:/parcel.png"
                            Layout.preferredWidth: theme.space(22)
                            Layout.preferredHeight: theme.space(22)
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: "Parcel"
                            color: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontTitle
                            font.bold: true
                        }
                    }

                    // Hairline vertical separator
                    Rectangle {
                        Layout.leftMargin: theme.space(6)
                        Layout.rightMargin: theme.space(4)
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: theme.space(20)
                        color: theme.track
                    }

                    // Omarchy underline tabs
                    RowLayout {
                        Layout.fillHeight: true
                        spacing: theme.space(2)

                        NavTab {
                            label: qsTr("Installed")
                            badgeCount: backend.installedCount
                            badgeAccent: backend.updateCount > 0
                            selected: win.activeTab === 0
                            onActivated: win.activeTab = 0
                        }

                        NavTab {
                            label: qsTr("Discover")
                            selected: win.activeTab === 1
                            onActivated: {
                                win.activeTab = 1
                                searchField.forceInputFocus()
                            }
                        }

                        NavTab {
                            label: qsTr("Downloads")
                            badgeCount: backend.downloadsCount
                            selected: win.activeTab === 2
                            onActivated: {
                                win.activeTab = 2
                                backend.refreshDownloads()
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Update All CTA
                    OmButton {
                        visible: backend.updateCount > 0
                        text: qsTr("Update All (%1)").arg(win.formatCount(backend.updateCount, translator.language))
                        primary: true
                        compact: true
                        enabled: !backend.busy
                        onClicked: backend.updateAll()
                    }

                    // Check Updates button (with flat OmSpinner while checking)
                    Rectangle {
                        implicitWidth: checkRow.implicitWidth + theme.space(20)
                        implicitHeight: theme.space(28)
                        radius: theme.radius
                        color: checkMouse.pressed ? theme.pressedFill
                             : (checkMouse.containsMouse && !backend.checkingUpdates ? theme.hoverFill : theme.normalFill)
                        border.width: Math.max(1, theme.normalBorderWidth)
                        border.color: checkMouse.containsMouse && !backend.checkingUpdates ? theme.hoverBorder : theme.normalBorder
                        Behavior on color { ColorAnimation { duration: theme.duration(120) } }

                        RowLayout {
                            id: checkRow
                            anchors.centerIn: parent
                            spacing: theme.space(6)
                            OmSpinner {
                                visible: backend.checkingUpdates
                                running: backend.checkingUpdates
                                size: theme.space(12)
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: backend.checkingUpdates ? qsTr("Checking…") : qsTr("Check Updates")
                                color: theme.foreground
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBodySmall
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
                    OmButton {
                        text: qsTr("Options")
                        compact: true
                        selected: win.optionsVisible
                        onClicked: {
                            win.helpVisible = false
                            win.optionsVisible = !win.optionsVisible
                        }
                    }

                    // Activity Log toggle
                    OmButton {
                        text: qsTr("Log")
                        compact: true
                        selected: win.logVisible
                        onClicked: win.logVisible = !win.logVisible
                    }

                    // Shortcuts help toggle
                    OmButton {
                        text: "?"
                        compact: true
                        horizontalPadding: theme.space(8)
                        selected: win.helpVisible
                        onClicked: {
                            win.optionsVisible = false
                            win.helpVisible = !win.helpVisible
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.track
                }
            }

            // In-App Toast Notification Banner (Omarchy flat Banner style)
            Rectangle {
                visible: backend.toastMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: toastRow.implicitHeight + theme.space(14)
                color: theme.withAlpha(theme.accentColor, 0.08)

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: theme.space(3)
                    color: theme.accentColor
                }

                RowLayout {
                    id: toastRow
                    anchors.fill: parent
                    anchors.leftMargin: theme.space(18)
                    anchors.rightMargin: theme.space(18)
                    spacing: theme.space(10)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.toastMessage
                        color: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        wrapMode: Text.Wrap
                    }

                    OmButton {
                        visible: backend.toastShowUpdatesAction
                        text: qsTr("View Updates")
                        primary: true
                        compact: true
                        onClicked: {
                            win.activeTab = 0
                            backend.dismissToast()
                        }
                    }

                    OmButton {
                        text: qsTr("Dismiss")
                        compact: true
                        onClicked: backend.dismissToast()
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.withAlpha(theme.accentColor, 0.45)
                }
            }

            // Error banner (Omarchy flat urgent Banner)
            Rectangle {
                visible: backend.errorMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: errorRow.implicitHeight + theme.space(14)
                color: theme.withAlpha(theme.urgent, 0.10)

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: theme.space(3)
                    color: theme.urgent
                }

                RowLayout {
                    id: errorRow
                    anchors.fill: parent
                    anchors.leftMargin: theme.space(18)
                    anchors.rightMargin: theme.space(18)
                    spacing: theme.space(10)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.errorMessage
                        color: theme.urgent
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        wrapMode: Text.Wrap
                    }

                    OmButton {
                        text: qsTr("Dismiss")
                        urgent: true
                        compact: true
                        onClicked: backend.clearError()
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.withAlpha(theme.urgent, 0.45)
                }
            }

            // Active operation or status banner
            Rectangle {
                visible: backend.busy || backend.statusMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: backend.busy ? theme.space(56) : theme.space(36)
                color: theme.darkBackground

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: theme.space(18)
                    anchors.rightMargin: theme.space(18)
                    anchors.topMargin: backend.busy ? theme.space(8) : 0
                    anchors.bottomMargin: backend.busy ? theme.space(8) : 0
                    spacing: theme.space(6)

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: !backend.busy
                        spacing: theme.space(8)

                        OmSpinner {
                            visible: backend.busy
                            running: backend.busy
                            size: theme.space(13)
                        }

                        Text {
                            Layout.fillWidth: !(backend.busy && backend.busyDetail.length > 0)
                            textFormat: Text.PlainText
                            text: backend.busy ? backend.busyAction : backend.statusMessage
                            color: backend.busy ? theme.foreground : theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                            font.bold: backend.busy
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: backend.busy && backend.busyDetail.length > 0
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: "· " + backend.busyDetail
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBodySmall
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: backend.busy && backend.busyProgress >= 0
                            textFormat: Text.PlainText
                            text: Math.round(Math.max(0, Math.min(1, backend.busyProgress)) * 100) + "%"
                            color: theme.accentColor
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBodySmall
                            font.bold: true
                        }

                        OmButton {
                            visible: backend.busy
                            text: qsTr("Cancel")
                            compact: true
                            onClicked: backend.cancelOperation()
                        }

                        OmButton {
                            visible: !backend.busy && backend.statusMessage.length > 0
                            text: "×"
                            bordered: false
                            compact: true
                            horizontalPadding: theme.space(6)
                            onClicked: backend.clearStatus()
                        }
                    }

                    // Flat Omarchy ProgressBar (meterThickness = 6)
                    Rectangle {
                        id: progressTrack
                        visible: backend.busy
                        Layout.fillWidth: true
                        Layout.preferredHeight: theme.space(5)
                        radius: theme.smallRadius
                        color: theme.track
                        clip: true

                        Rectangle {
                            visible: backend.busyProgress >= 0
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            width: Math.max(0, Math.min(1, backend.busyProgress)) * parent.width
                            radius: parent.radius
                            color: theme.accentColor
                            Behavior on width { NumberAnimation { duration: theme.duration(180); easing.type: Easing.OutCubic } }
                        }

                        Rectangle {
                            id: indeterminateBar
                            visible: backend.busy && backend.busyProgress < 0
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            x: theme.reduceMotion ? (progressTrack.width - width) / 2 : 0
                            width: Math.max(48, parent.width * 0.25)
                            radius: parent.radius
                            color: theme.accentColor
                            NumberAnimation on x {
                                from: -indeterminateBar.width
                                to: progressTrack.width
                                duration: 1300
                                loops: Animation.Infinite
                                easing.type: Easing.InOutQuad
                                running: backend.busy && backend.busyProgress < 0 && progressTrack.width > 0 && !theme.reduceMotion
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.track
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
                            Layout.preferredHeight: theme.space(42)
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: theme.space(18)
                                anchors.rightMargin: theme.space(18)
                                spacing: theme.space(10)

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("%n apps", "", backend.installedCount)
                                    color: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    font.bold: true
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: "·"
                                    color: theme.textFaint
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: backend.updateCount > 0
                                          ? qsTr("%n updates available", "", backend.updateCount)
                                          : qsTr("All apps are up to date")
                                    color: backend.updateCount > 0 ? theme.accentColor : theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    font.bold: backend.updateCount > 0
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    visible: backend.lastCheckedAt.length > 0
                                    textFormat: Text.PlainText
                                    text: qsTr("Checked %1").arg(win.formatCheckedTime(backend.lastCheckedAt, translator.language))
                                    color: theme.textFaint
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBodySmall
                                }

                                OmButton {
                                    visible: backend.duplicateMenuCount > 0
                                    text: qsTr("Clean Duplicates (%1)").arg(backend.duplicateMenuCount)
                                    urgent: true
                                    compact: true
                                    onClicked: duplicateMenuDialog.open()
                                }

                                OmButton {
                                    text: qsTr("Discover Installed")
                                    compact: true
                                    onClicked: backend.discoverInstalledApps()
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: theme.track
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
                                spacing: theme.space(12)

                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    source: "qrc:/parcel.png"
                                    Layout.preferredWidth: theme.space(56)
                                    Layout.preferredHeight: theme.space(56)
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    mipmap: true
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("No apps tracked in Parcel yet")
                                    color: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontHeading
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("Search Arch & Omarchy repos, AUR, Flathub, GitHub Releases, and the web — or install AppImages, .deb, and archives from Downloads.")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    wrapMode: Text.Wrap
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: theme.space(6)
                                    spacing: theme.space(10)

                                    OmButton {
                                        text: qsTr("Search for Apps")
                                        primary: true
                                        onClicked: {
                                            win.activeTab = 1
                                            searchField.forceInputFocus()
                                        }
                                    }

                                    OmButton {
                                        text: qsTr("Discover Installed")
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
                                spacing: theme.space(6)
                                topMargin: theme.space(12)
                                bottomMargin: theme.space(18)
                                model: backend.installedApps
                                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isSelected: index === win.selectedInstalledIndex
                                    width: installedList.width
                                    height: appCard.implicitHeight

                                    Rectangle {
                                        id: appCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: theme.space(16)
                                        anchors.rightMargin: theme.space(16)
                                        implicitHeight: cardCol.implicitHeight + theme.space(20)
                                        radius: theme.radius
                                        color: isSelected ? theme.menuSelectedBackground
                                             : cardMouse.containsMouse ? theme.hoverFill
                                             : theme.normalFill
                                        border.color: isSelected ? theme.accentColor
                                                    : cardMouse.containsMouse ? theme.hoverBorder
                                                    : (modelData.updateAvailable ? theme.withAlpha(theme.accentColor, 0.50) : theme.track)
                                        border.width: Math.max(1, theme.normalBorderWidth)

                                        Behavior on color { ColorAnimation { duration: theme.duration(80) } }
                                        Behavior on border.color { ColorAnimation { duration: theme.duration(80) } }

                                        Rectangle {
                                            visible: isSelected
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.topMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            anchors.bottomMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            width: theme.space(3)
                                            radius: theme.radius > 0 ? 1 : 0
                                            color: theme.accentColor
                                        }

                                        MouseArea {
                                            id: cardMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.selectedInstalledIndex = index
                                        }

                                        ColumnLayout {
                                            id: cardCol
                                            anchors.fill: parent
                                            anchors.leftMargin: theme.space(14)
                                            anchors.rightMargin: theme.space(12)
                                            anchors.topMargin: theme.space(10)
                                            anchors.bottomMargin: theme.space(10)
                                            spacing: theme.space(5)

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: theme.space(6)

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: modelData.displayName || modelData.name
                                                    color: isSelected ? theme.selectedText : theme.foreground
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontSubtitle
                                                    font.bold: true
                                                }

                                                OmBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    tone: modelData.repository === "omarchy" ? "accent" : ""
                                                }

                                                OmBadge {
                                                    visible: (modelData.installedVersion || "").length > 0
                                                    text: modelData.installedVersion || ""
                                                    tone: "muted"
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    text: qsTr("Update: %1").arg(modelData.latestVersion || "")
                                                    tone: "accent"
                                                    filled: true
                                                }

                                                OmBadge {
                                                    text: modelData.inMenu
                                                          ? (modelData.menuCategory || qsTr("In Launcher"))
                                                          : qsTr("Not in Launcher")
                                                    tone: modelData.inMenu ? "success" : "warning"
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.missingFromSystem)
                                                    text: qsTr("Removed externally")
                                                    tone: "urgent"
                                                }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || modelData.updateNote || "").length > 0
                                                textFormat: Text.PlainText
                                                text: modelData.description || modelData.updateNote || ""
                                                color: theme.textDim
                                                font.family: theme.fontFamily
                                                font.pixelSize: theme.fontBodySmall
                                                elide: Text.ElideRight
                                                maximumLineCount: 1
                                            }
                                        }
                                    }
                                }
                            }

                            InstalledDetailPane {
                                id: installedInspector
                                Layout.preferredWidth: theme.space(370)
                                Layout.fillHeight: true
                                app: win.selectedInstalledApp
                                onSetOnlineSourceRequested: function(a) { onlineSourceDialog.openForApp(a) }
                                onPublishAurRequested: function(a) { aurPublishDialog.openForApp(a) }
                                onInspectPkgbuildRequested: function(a) { pkgbuildDialog.openForInstalledApp(a) }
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
                            Layout.preferredHeight: searchHeaderCol.implicitHeight + theme.space(20)
                            color: "transparent"

                            ColumnLayout {
                                id: searchHeaderCol
                                anchors.fill: parent
                                anchors.leftMargin: theme.space(18)
                                anchors.rightMargin: theme.space(18)
                                anchors.topMargin: theme.space(10)
                                anchors.bottomMargin: theme.space(10)
                                spacing: theme.space(8)

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: theme.space(8)

                                    OmTextField {
                                        id: searchField
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: theme.space(34)
                                        placeholderText: qsTr("Search Repos, AUR, Flathub, GitHub, Web & Downloads (e.g. obsidian, owner/repo)…")
                                        clearable: true
                                        onAccepted: {
                                            win.selectedSearchIndex = 0
                                            backend.search(text)
                                        }
                                        onCleared: backend.search("")
                                    }

                                    OmButton {
                                        text: qsTr("Search")
                                        primary: true
                                        Layout.preferredHeight: theme.space(34)
                                        onClicked: {
                                            win.selectedSearchIndex = 0
                                            backend.search(searchField.text)
                                        }
                                    }
                                }

                                // Source filter chips (Omarchy ButtonGroup style)
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: theme.space(6)

                                    Repeater {
                                        model: [
                                            { key: "all", label: qsTr("All Sources") },
                                            { key: "downloads", label: qsTr("Downloads") },
                                            { key: "repo", label: qsTr("Repos") },
                                            { key: "aur", label: qsTr("AUR") },
                                            { key: "flatpak", label: qsTr("Flathub") },
                                            { key: "github", label: qsTr("GitHub") },
                                            { key: "web", label: qsTr("Web") }
                                        ]

                                        delegate: OmButton {
                                            required property var modelData
                                            text: modelData.label
                                            compact: true
                                            selected: backend.sourceFilter === modelData.key
                                            primary: backend.sourceFilter === modelData.key
                                            onClicked: backend.setSourceFilter(modelData.key)
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    Text {
                                        visible: !backend.searching && (backend.searchQuery.length > 0 || backend.searchResults.length > 0)
                                        textFormat: Text.PlainText
                                        text: qsTr("%n results", "", backend.searchResults.length)
                                        color: theme.textFaint
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontBodySmall
                                    }
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: theme.track
                            }
                        }

                        // Loading indicator
                        Item {
                            visible: backend.searching && backend.searchResults.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: theme.space(12)
                                OmSpinner {
                                    Layout.alignment: Qt.AlignHCenter
                                    running: parent.parent.visible
                                    size: theme.space(22)
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Searching repositories, Flathub, GitHub, and the web…")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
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
                                spacing: theme.space(12)

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("Find apps across repos, Flathub, GitHub & the web")
                                    color: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontHeading
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("Search Arch & Omarchy repos, AUR, Flathub, GitHub Releases (.AppImage, .deb, archives, .pkg), local Downloads, or scan web pages for direct Linux downloads.")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    wrapMode: Text.Wrap
                                }

                                Flow {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: theme.space(6)
                                    spacing: theme.space(8)

                                    Repeater {
                                        model: ["ripgrep", "btop", "obsidian", "zed", "spotify", "vlc"]
                                        delegate: OmButton {
                                            required property string modelData
                                            text: modelData
                                            compact: true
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
                            visible: !backend.searching && backend.searchQuery.length > 0 && backend.searchResults.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: theme.space(8)
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("No results for \"%1\"").arg(backend.searchQuery)
                                    color: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontTitle
                                    font.bold: true
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("Try another keyword or switch source filters above.")
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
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
                                spacing: theme.space(6)
                                topMargin: theme.space(12)
                                bottomMargin: theme.space(18)
                                model: backend.searchResults
                                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isInstallable: modelData.installable !== false
                                    readonly property bool isSelected: index === win.selectedSearchIndex
                                    width: resultsList.width
                                    height: resCard.implicitHeight

                                    Rectangle {
                                        id: resCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: theme.space(16)
                                        anchors.rightMargin: theme.space(16)
                                        implicitHeight: resCol.implicitHeight + theme.space(20)
                                        radius: theme.radius
                                        opacity: isInstallable ? 1.0 : 0.48
                                        color: isSelected ? theme.menuSelectedBackground
                                             : resMouse.containsMouse ? theme.hoverFill
                                             : theme.normalFill
                                        border.color: isSelected
                                                      ? (isInstallable ? theme.accentColor : theme.normalBorder)
                                                      : (resMouse.containsMouse ? theme.hoverBorder : theme.track)
                                        border.width: Math.max(1, theme.normalBorderWidth)

                                        Behavior on color { ColorAnimation { duration: theme.duration(80) } }
                                        Behavior on border.color { ColorAnimation { duration: theme.duration(80) } }

                                        Rectangle {
                                            visible: isSelected && isInstallable
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.topMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            anchors.bottomMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            width: theme.space(3)
                                            radius: theme.radius > 0 ? 1 : 0
                                            color: theme.accentColor
                                        }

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
                                            anchors.leftMargin: theme.space(14)
                                            anchors.rightMargin: theme.space(12)
                                            anchors.topMargin: theme.space(10)
                                            anchors.bottomMargin: theme.space(10)
                                            spacing: theme.space(5)

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: theme.space(6)

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: modelData.source === "github" && !modelData.assetName
                                                          ? (modelData.repository || modelData.name)
                                                          : (modelData.displayName || modelData.name)
                                                    color: isInstallable ? (isSelected ? theme.selectedText : theme.foreground) : theme.textDim
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontSubtitle
                                                    font.bold: true
                                                }

                                                OmBadge {
                                                    visible: isInstallable && index === 0 && backend.searchResults.length > 1 && modelData.kind !== "webpage"
                                                    text: qsTr("Best")
                                                    tone: "success"
                                                }

                                                OmBadge {
                                                    visible: !isInstallable
                                                    text: qsTr("Unavailable")
                                                    tone: "urgent"
                                                }

                                                OmBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    tone: modelData.repository === "omarchy" ? "accent" : ""
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.kind && modelData.kind !== modelData.source && modelData.source !== "local")
                                                    text: (modelData.kind || "").toUpperCase()
                                                    tone: "accent"
                                                }

                                                OmBadge {
                                                    visible: (modelData.version || "").length > 0
                                                    text: modelData.version || ""
                                                    tone: "muted"
                                                }

                                                OmBadge {
                                                    visible: (modelData.votesOrStars || 0) > 0
                                                    text: (modelData.source === "github" ? "★ " : "▲ ") + win.formatCount(modelData.votesOrStars, translator.language)
                                                    tone: "muted"
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.installedByParcel)
                                                    text: qsTr("Installed")
                                                    tone: "success"
                                                }

                                                OmBadge {
                                                    visible: !modelData.installedByParcel && Boolean(modelData.installedOnSystem)
                                                    text: qsTr("On system")
                                                    tone: "muted"
                                                }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                textFormat: Text.PlainText
                                                text: modelData.unavailableReason || ""
                                                color: theme.urgent
                                                font.family: theme.fontFamily
                                                font.pixelSize: theme.fontBodySmall
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || "").length > 0
                                                textFormat: Text.PlainText
                                                text: modelData.description || ""
                                                color: isInstallable ? theme.textDim : theme.textFaint
                                                font.family: theme.fontFamily
                                                font.pixelSize: theme.fontBodySmall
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
                                Layout.preferredWidth: theme.space(370)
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

                // TAB 2: Downloads (Master-Detail)
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: theme.space(50)
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: theme.space(18)
                                anchors.rightMargin: theme.space(18)
                                spacing: theme.space(8)

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: theme.space(2)

                                    Text {
                                        textFormat: Text.PlainText
                                        text: backend.downloadsCount > 0
                                              ? qsTr("%1 installable package(s) in Downloads").arg(win.formatCount(backend.downloadsCount, translator.language))
                                              : qsTr("Downloads Folder")
                                        color: theme.foreground
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontBody
                                        font.bold: true
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: backend.downloadsDir
                                        color: theme.textFaint
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontCaption
                                        elide: Text.ElideMiddle
                                    }
                                }

                                OmButton {
                                    text: qsTr("Change Folder…")
                                    compact: true
                                    onClicked: folderDialog.open()
                                }

                                OmButton {
                                    text: qsTr("Refresh")
                                    compact: true
                                    onClicked: backend.refreshDownloads()
                                }

                                OmButton {
                                    text: qsTr("Install File…")
                                    primary: true
                                    compact: true
                                    enabled: !backend.busy
                                    onClicked: fileDialog.open()
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: theme.track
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
                                spacing: theme.space(12)

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("No packages found in Downloads")
                                    color: theme.foreground
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontHeading
                                    font.bold: true
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: qsTr("Drop an .AppImage, .pkg.tar.*, .deb, .tar.gz/.tar.xz/.zip archive, or .flatpakref into %1 and it will appear here automatically.").arg(backend.downloadsDir)
                                    color: theme.textDim
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    wrapMode: Text.Wrap
                                }

                                OmButton {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: theme.space(6)
                                    text: qsTr("Choose Package or Archive…")
                                    primary: true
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
                                spacing: theme.space(6)
                                topMargin: theme.space(12)
                                bottomMargin: theme.space(18)
                                model: backend.downloadPackages
                                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Item {
                                    required property var modelData
                                    required property int index
                                    readonly property bool isInstallable: modelData.installable !== false
                                    readonly property bool isSelected: index === win.selectedDownloadIndex
                                    width: downloadsList.width
                                    height: dlCard.implicitHeight

                                    Rectangle {
                                        id: dlCard
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: theme.space(16)
                                        anchors.rightMargin: theme.space(16)
                                        implicitHeight: dlCol.implicitHeight + theme.space(20)
                                        radius: theme.radius
                                        opacity: isInstallable ? 1.0 : 0.48
                                        color: isSelected ? theme.menuSelectedBackground
                                             : dlMouse.containsMouse ? theme.hoverFill
                                             : theme.normalFill
                                        border.color: isSelected
                                                      ? (isInstallable ? theme.accentColor : theme.normalBorder)
                                                      : (dlMouse.containsMouse ? theme.hoverBorder : theme.track)
                                        border.width: Math.max(1, theme.normalBorderWidth)

                                        Behavior on color { ColorAnimation { duration: theme.duration(80) } }
                                        Behavior on border.color { ColorAnimation { duration: theme.duration(80) } }

                                        Rectangle {
                                            visible: isSelected && isInstallable
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            anchors.topMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            anchors.bottomMargin: theme.radius > 0 ? Math.min(theme.radius, 5) : 0
                                            width: theme.space(3)
                                            radius: theme.radius > 0 ? 1 : 0
                                            color: theme.accentColor
                                        }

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
                                            anchors.leftMargin: theme.space(14)
                                            anchors.rightMargin: theme.space(12)
                                            anchors.topMargin: theme.space(10)
                                            anchors.bottomMargin: theme.space(10)
                                            spacing: theme.space(5)

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: theme.space(6)

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: modelData.displayName || modelData.name
                                                    color: isInstallable ? (isSelected ? theme.selectedText : theme.foreground) : theme.textDim
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontSubtitle
                                                    font.bold: true
                                                }

                                                OmBadge {
                                                    visible: !isInstallable
                                                    text: qsTr("Unavailable")
                                                    tone: "urgent"
                                                }

                                                OmBadge {
                                                    text: win.sourceBadgeLabel(modelData.source, modelData.repository, modelData.kind)
                                                    tone: "accent"
                                                }

                                                OmBadge {
                                                    visible: (modelData.version || "").length > 0
                                                    text: modelData.version || ""
                                                    tone: "muted"
                                                }

                                                OmBadge {
                                                    visible: (modelData.sizeLabel || "").length > 0
                                                    text: modelData.sizeLabel || ""
                                                    tone: "muted"
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.updateAvailable)
                                                    text: qsTr("Newer than %1").arg(modelData.installedVersion || "")
                                                    tone: "accent"
                                                    filled: true
                                                }

                                                OmBadge {
                                                    visible: Boolean(modelData.installedByParcel) && !modelData.updateAvailable
                                                    text: qsTr("Installed")
                                                    tone: "success"
                                                }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                visible: !isInstallable && (modelData.unavailableReason || "").length > 0
                                                textFormat: Text.PlainText
                                                text: modelData.unavailableReason || ""
                                                color: theme.urgent
                                                font.family: theme.fontFamily
                                                font.pixelSize: theme.fontBodySmall
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                textFormat: Text.PlainText
                                                text: modelData.fileName + (modelData.modifiedAt ? ("  ·  " + win.formatCheckedTime(modelData.modifiedAt, translator.language)) : "")
                                                color: theme.textFaint
                                                font.family: theme.fontFamily
                                                font.pixelSize: theme.fontCaption
                                                elide: Text.ElideMiddle
                                            }
                                        }
                                    }
                                }
                            }

                            DetailInspectorPane {
                                id: downloadsInspector
                                Layout.preferredWidth: theme.space(370)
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
            }

            // Collapsible Activity Log drawer
            Rectangle {
                visible: win.logVisible
                Layout.fillWidth: true
                Layout.preferredHeight: theme.space(180)
                color: theme.darkBackground

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: theme.track
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: theme.space(12)
                    spacing: theme.space(6)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.space(6)

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Activity Log")
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            font.bold: true
                        }
                        Item { Layout.fillWidth: true }
                        OmButton {
                            text: qsTr("Clear")
                            bordered: false
                            compact: true
                            onClicked: backend.clearLog()
                        }
                        OmButton {
                            text: qsTr("Close")
                            bordered: false
                            compact: true
                            onClicked: win.logVisible = false
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                        TextArea {
                            readOnly: true
                            text: backend.activityLog.length > 0 ? backend.activityLog : qsTr("No activity yet.")
                            color: theme.foreground
                            selectionColor: theme.selectionFill
                            selectedTextColor: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBodySmall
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

        // Editable PKGBUILD preview & namcap lint dialog
        PkgbuildPreviewDialog {
            id: pkgbuildDialog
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
                color: theme.scrim
                z: 999

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 64, 440)
                    implicitHeight: dropCol.implicitHeight + theme.space(44)
                    radius: theme.radius
                    color: theme.background
                    border.color: theme.accentColor
                    border.width: theme.space(2)

                    ColumnLayout {
                        id: dropCol
                        anchors.centerIn: parent
                        width: parent.width - theme.space(36)
                        spacing: theme.space(10)

                        Image {
                            Layout.alignment: Qt.AlignHCenter
                            source: "qrc:/parcel.png"
                            Layout.preferredWidth: theme.space(48)
                            Layout.preferredHeight: theme.space(48)
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            text: qsTr("Drop Package to Inspect & Install")
                            color: theme.foreground
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontHeading
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            text: qsTr("Supports .AppImage, .deb, .rpm, .pkg.tar.*, Linux archives, and .flatpakref")
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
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
