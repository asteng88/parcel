import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 980
    height: 680
    minimumWidth: 680
    minimumHeight: 480
    visible: true
    title: "Parcel"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property int activeTab: 0 // 0 = Installed, 1 = Discover
    property bool helpVisible: false
    property bool logVisible: false
    property int selectedInstalledIndex: 0
    property int selectedSearchIndex: 0
    property bool typingActive: searchField.activeFocus || authDialog.opened || confirmDialog.opened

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

    function sourceBadgeLabel(source, repo) {
        if (source === "repo")
            return repo === "omarchy" ? "OMARCHY" : (repo ? repo.toUpperCase() : "REPO")
        if (source === "aur")
            return "AUR"
        if (source === "github")
            return "GITHUB"
        return source.toUpperCase()
    }

    function promptUninstall(item) {
        if (!item || !item.id)
            return
        confirmDialog.mode = "uninstall"
        confirmDialog.targetId = item.id
        confirmDialog.titleText = qsTr("Uninstall %1?").arg(item.displayName || item.name)
        confirmDialog.bodyText = item.missingFromSystem
                ? qsTr("Remove %1 from Parcel's list? It is no longer installed on the system.").arg(item.displayName || item.name)
                : item.source === "github"
                    ? qsTr("This removes the downloaded AppImage, command symlink, and launcher entry for %1.").arg(item.displayName || item.name)
                    : qsTr("This removes %1 and its unneeded dependencies via pacman.").arg(item.displayName || item.name)
        confirmDialog.confirmLabel = qsTr("Uninstall")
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
            const apps = backend.installedApps
            if (apps.length > 0 && selectedInstalledIndex >= 0 && selectedInstalledIndex < apps.length) {
                const app = apps[selectedInstalledIndex]
                if (app.updateAvailable && !backend.busy) {
                    backend.updateApp(app.id)
                    return
                }
            }
            if (!backend.checkingUpdates)
                backend.checkUpdates()
        } else {
            const items = backend.searchResults
            if (items.length > 0 && selectedSearchIndex >= 0 && selectedSearchIndex < items.length) {
                const item = items[selectedSearchIndex]
                if (!item.installedByParcel && !backend.busy)
                    backend.installApp(item)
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
    }

    // Application shortcuts; single-character keys yield while typing in inputs.
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: win.runPrimaryAction() }
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+F"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.activeTab = 1; searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 0 } }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.typingActive; onActivated: { win.helpVisible = false; win.activeTab = 1 } }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: backend.checkUpdates() }
    Shortcut { sequence: "Shift+U"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: if (backend.updateCount > 0 && !backend.busy) backend.updateAll() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; enabled: !win.typingActive && !win.helpVisible; onActivated: win.logVisible = !win.logVisible }
    Shortcut {
        sequence: "X"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible && win.activeTab === 0
        onActivated: {
            const apps = backend.installedApps
            if (apps.length > 0 && win.selectedInstalledIndex >= 0 && win.selectedInstalledIndex < apps.length && !backend.busy)
                win.promptUninstall(apps[win.selectedInstalledIndex])
        }
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible
        onActivated: {
            if (win.activeTab === 0)
                win.selectedInstalledIndex = Math.min(Math.max(0, backend.installedApps.length - 1), win.selectedInstalledIndex + 1)
            else
                win.selectedSearchIndex = Math.min(Math.max(0, backend.searchResults.length - 1), win.selectedSearchIndex + 1)
        }
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.typingActive && !win.helpVisible
        onActivated: {
            if (win.activeTab === 0)
                win.selectedInstalledIndex = Math.max(0, win.selectedInstalledIndex - 1)
            else
                win.selectedSearchIndex = Math.max(0, win.selectedSearchIndex - 1)
        }
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) {
                win.helpVisible = false
            } else if (searchField.activeFocus) {
                rootContent.forceActiveFocus()
            } else if (win.logVisible) {
                win.logVisible = false
            }
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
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
                        Rectangle {
                            width: 26
                            height: 26
                            radius: Math.min(6, theme.radius)
                            color: theme.accent
                            Text {
                                anchors.centerIn: parent
                                text: "P"
                                color: theme.accentForeground
                                font.pixelSize: 14
                                font.weight: Font.Bold
                            }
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
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Update All CTA when updates exist
                    Rectangle {
                        visible: backend.updateCount > 0
                        implicitWidth: updateAllLabel.implicitWidth + 24
                        implicitHeight: 34
                        radius: theme.radius
                        color: backend.busy ? "#2a2a32" : theme.accent
                        opacity: updateAllMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                        Label {
                            id: updateAllLabel
                            anchors.centerIn: parent
                            text: qsTr("Update All (%1)").arg(win.formatCount(backend.updateCount, translator.language))
                            color: backend.busy ? "#8a8a98" : theme.accentForeground
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: updateAllMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.updateAll()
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
                            onClicked: backend.checkUpdates()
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
                            onClicked: win.helpVisible = !win.helpVisible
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
                Layout.preferredHeight: 42
                color: "#121216"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 12

                    Item {
                        visible: backend.busy && backend.busyProgress < 0
                        implicitWidth: 16
                        implicitHeight: 16
                        Rectangle {
                            anchors.fill: parent
                            radius: 8
                            color: "transparent"
                            border.width: 2
                            border.color: "#2e2e3a"
                        }
                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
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
                            running: backend.busy && backend.busyProgress < 0
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: backend.busy ? backend.busyAction : backend.statusMessage
                        color: backend.busy ? "#f0f0f5" : "#a8b0c4"
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }

                    ProgressBar {
                        visible: backend.busy && backend.busyProgress >= 0
                        Layout.preferredWidth: 160
                        value: backend.busyProgress
                    }

                    Rectangle {
                        visible: backend.busy
                        implicitWidth: cancelOpLbl.implicitWidth + 18
                        implicitHeight: 26
                        radius: theme.radius
                        color: "#25252e"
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
                            anchors.fill: parent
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

                // TAB 0: Installed Apps
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Subheader when apps exist
                        Item {
                            visible: backend.installedCount > 0
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 24
                                anchors.rightMargin: 24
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

                                Item { Layout.fillWidth: true }

                                Label {
                                    visible: backend.lastCheckedAt.length > 0
                                    text: qsTr("Checked %1").arg(win.formatCheckedTime(backend.lastCheckedAt, translator.language))
                                    color: "#727282"
                                    font.pixelSize: 12
                                }
                            }
                        }

                        // Empty state
                        Item {
                            visible: backend.installedCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 460)
                                spacing: 14

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 56
                                    height: 56
                                    radius: theme.radius
                                    color: "#17171d"
                                    border.color: "#282834"
                                    border.width: 1
                                    Label {
                                        anchors.centerIn: parent
                                        text: "P"
                                        color: theme.accent
                                        font.pixelSize: 24
                                        font.weight: Font.Bold
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("No apps installed with Parcel yet")
                                    color: "#f0f0f5"
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Arch & Omarchy repos, AUR, or GitHub Releases to install apps and track their updates here.")
                                    color: "#9494a6"
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    implicitWidth: startSearchLbl.implicitWidth + 32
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
                            }
                        }

                        // Installed apps list
                        ListView {
                            id: installedList
                            visible: backend.installedCount > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 10
                            topMargin: 4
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
                                    anchors.leftMargin: 24
                                    anchors.rightMargin: 24
                                    implicitHeight: cardRow.implicitHeight + 28
                                    radius: theme.radius
                                    color: index === win.selectedInstalledIndex ? "#1b1b22" : "#15151a"
                                    border.color: index === win.selectedInstalledIndex ? theme.accent : (modelData.updateAvailable ? "#3b3622" : "#24242e")
                                    border.width: 1

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: win.selectedInstalledIndex = index
                                    }

                                    RowLayout {
                                        id: cardRow
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 16

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 5

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Label {
                                                    text: modelData.displayName || modelData.name
                                                    color: "#f4f4f8"
                                                    font.pixelSize: 15
                                                    font.weight: Font.DemiBold
                                                }

                                                Rectangle {
                                                    implicitWidth: srcBadgeLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#22222c"
                                                    Label {
                                                        id: srcBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: win.sourceBadgeLabel(modelData.source, modelData.repository)
                                                        color: "#a8adc0"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.installedVersion || "").length > 0
                                                    implicitWidth: verLbl.implicitWidth + 12
                                                    implicitHeight: 20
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
                                                    visible: Boolean(modelData.updateAvailable)
                                                    implicitWidth: updVerLbl.implicitWidth + 14
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: theme.accent
                                                    Label {
                                                        id: updVerLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Update: %1").arg(modelData.latestVersion || "")
                                                        color: theme.accentForeground
                                                        font.pixelSize: 11
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.missingFromSystem)
                                                    implicitWidth: missingLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#3b2316"
                                                    Label {
                                                        id: missingLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Removed externally")
                                                        color: "#f2b880"
                                                        font.pixelSize: 11
                                                        font.weight: Font.Medium
                                                    }
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || "").length > 0
                                                text: modelData.description || ""
                                                color: "#9b9bad"
                                                font.pixelSize: 13
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }

                                            Label {
                                                visible: modelData.source === "github" && (modelData.repository || "").length > 0
                                                text: modelData.repository || ""
                                                color: "#6e6e80"
                                                font.pixelSize: 11
                                                font.family: "monospace"
                                            }
                                        }

                                        RowLayout {
                                            spacing: 8

                                            Rectangle {
                                                visible: Boolean(modelData.updateAvailable) && !modelData.missingFromSystem
                                                implicitWidth: updBtnLbl.implicitWidth + 22
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: backend.busy ? "#2a2a32" : theme.accent
                                                opacity: updBtnMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                                                Label {
                                                    id: updBtnLbl
                                                    anchors.centerIn: parent
                                                    text: qsTr("Update")
                                                    color: backend.busy ? "#8a8a98" : theme.accentForeground
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                }

                                                MouseArea {
                                                    id: updBtnMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    enabled: !backend.busy
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.updateApp(modelData.id)
                                                }
                                            }

                                            Rectangle {
                                                visible: (modelData.url || "").length > 0
                                                implicitWidth: webBtnLbl.implicitWidth + 18
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: webBtnMouse.containsMouse ? "#252530" : "#1d1d25"
                                                border.color: "#2d2d39"
                                                border.width: 1

                                                Label {
                                                    id: webBtnLbl
                                                    anchors.centerIn: parent
                                                    text: qsTr("Web")
                                                    color: "#c8c8d6"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                }

                                                MouseArea {
                                                    id: webBtnMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.openExternalUrl(modelData.url)
                                                }
                                            }

                                            Rectangle {
                                                implicitWidth: rmBtnLbl.implicitWidth + 20
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: rmBtnMouse.containsMouse && !backend.busy ? "#4a1e25" : "#22191c"
                                                border.color: rmBtnMouse.containsMouse && !backend.busy ? "#8c3542" : "#3a252a"
                                                border.width: 1

                                                Label {
                                                    id: rmBtnLbl
                                                    anchors.centerIn: parent
                                                    text: modelData.missingFromSystem ? qsTr("Forget") : qsTr("Uninstall")
                                                    color: backend.busy ? "#6e5a5f" : "#f29ba7"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                }

                                                MouseArea {
                                                    id: rmBtnMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    enabled: !backend.busy
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: win.promptUninstall(modelData)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // TAB 1: Discover / Search
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Search bar + source filters
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: searchHeaderCol.implicitHeight + 24
                            color: "#111115"

                            ColumnLayout {
                                id: searchHeaderCol
                                anchors.fill: parent
                                anchors.leftMargin: 24
                                anchors.rightMargin: 24
                                anchors.topMargin: 14
                                anchors.bottomMargin: 10
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 40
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
                                                    text: qsTr("Search repos, AUR, or GitHub (e.g. ripgrep, owner/repo)…")
                                                    color: "#6e6e80"
                                                    font.pixelSize: 14
                                                    elide: Text.ElideRight
                                                }

                                                TextInput {
                                                    id: searchField
                                                    anchors.fill: parent
                                                    verticalAlignment: TextInput.AlignVCenter
                                                    color: "#f4f4f8"
                                                    selectionColor: theme.accent
                                                    selectedTextColor: theme.accentForeground
                                                    font.pixelSize: 14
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
                                        implicitHeight: 40
                                        radius: theme.radius
                                        color: theme.accent
                                        opacity: searchBtnMouse.containsMouse ? 0.9 : 1.0

                                        Label {
                                            id: searchBtnLbl
                                            anchors.centerIn: parent
                                            text: qsTr("Search")
                                            color: theme.accentForeground
                                            font.pixelSize: 14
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
                                    spacing: 8

                                    Repeater {
                                        model: [
                                            { key: "all", label: qsTr("All Sources") },
                                            { key: "repo", label: qsTr("Repos") },
                                            { key: "aur", label: qsTr("AUR") },
                                            { key: "github", label: qsTr("GitHub") }
                                        ]

                                        delegate: Rectangle {
                                            required property var modelData
                                            property bool selected: backend.sourceFilter === modelData.key
                                            implicitWidth: filterLbl.implicitWidth + 22
                                            implicitHeight: 28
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
                                        visible: !backend.searching && backend.searchQuery.length > 0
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
                                    text: qsTr("Searching repositories and GitHub…")
                                    color: "#9898aa"
                                    font.pixelSize: 13
                                }
                            }
                        }

                        // Initial search guide
                        Item {
                            visible: !backend.searching && backend.searchQuery.length === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 64, 520)
                                spacing: 14

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Find apps across repos and the web")
                                    color: "#f0f0f6"
                                    font.pixelSize: 18
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Search Arch & Omarchy repositories, the AUR, or GitHub Releases (Linux AppImages). Paste any owner/repo or GitHub URL directly.")
                                    color: "#9494a6"
                                    font.pixelSize: 13
                                    wrapMode: Text.Wrap
                                }

                                Flow {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 8

                                    Repeater {
                                        model: ["ripgrep", "btop", "bat", "obsidian", "zed", "spotify"]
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

                        // Search results list
                        ListView {
                            id: resultsList
                            visible: backend.searchResults.length > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 10
                            topMargin: 12
                            bottomMargin: 20
                            model: backend.searchResults
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Item {
                                required property var modelData
                                required property int index
                                width: resultsList.width
                                height: resCard.implicitHeight

                                Rectangle {
                                    id: resCard
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 24
                                    anchors.rightMargin: 24
                                    implicitHeight: resRow.implicitHeight + 26
                                    radius: theme.radius
                                    color: index === win.selectedSearchIndex ? "#1b1b22" : "#15151a"
                                    border.color: index === win.selectedSearchIndex ? theme.accent : "#24242e"
                                    border.width: 1

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: win.selectedSearchIndex = index
                                    }

                                    RowLayout {
                                        id: resRow
                                        anchors.fill: parent
                                        anchors.margins: 13
                                        spacing: 16

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 5

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Label {
                                                    text: modelData.source === "github"
                                                          ? (modelData.repository || modelData.name)
                                                          : (modelData.displayName || modelData.name)
                                                    color: "#f4f4f8"
                                                    font.pixelSize: 15
                                                    font.weight: Font.DemiBold
                                                }

                                                Rectangle {
                                                    implicitWidth: resSrcLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: modelData.repository === "omarchy" ? "#262838" : "#22222c"
                                                    Label {
                                                        id: resSrcLbl
                                                        anchors.centerIn: parent
                                                        text: win.sourceBadgeLabel(modelData.source, modelData.repository)
                                                        color: modelData.repository === "omarchy" ? theme.accent : "#a8adc0"
                                                        font.pixelSize: 10
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Rectangle {
                                                    visible: (modelData.version || "").length > 0
                                                    implicitWidth: resVerLbl.implicitWidth + 12
                                                    implicitHeight: 20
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
                                                    implicitWidth: starsLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1e1e26"
                                                    Label {
                                                        id: starsLbl
                                                        anchors.centerIn: parent
                                                        text: (modelData.source === "github" ? "★ " : "▲ ") + win.formatCount(modelData.votesOrStars, translator.language)
                                                        color: "#b4b4c6"
                                                        font.pixelSize: 11
                                                    }
                                                }

                                                Rectangle {
                                                    visible: Boolean(modelData.installedByParcel)
                                                    implicitWidth: parcelTagLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#1c2e20"
                                                    Label {
                                                        id: parcelTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("Installed by Parcel")
                                                        color: "#8ce09b"
                                                        font.pixelSize: 11
                                                        font.weight: Font.Medium
                                                    }
                                                }

                                                Rectangle {
                                                    visible: !modelData.installedByParcel && Boolean(modelData.installedOnSystem)
                                                    implicitWidth: sysTagLbl.implicitWidth + 12
                                                    implicitHeight: 20
                                                    radius: Math.min(4, theme.radius)
                                                    color: "#222430"
                                                    Label {
                                                        id: sysTagLbl
                                                        anchors.centerIn: parent
                                                        text: qsTr("On system")
                                                        color: "#9ea8c4"
                                                        font.pixelSize: 11
                                                    }
                                                }
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                visible: (modelData.description || "").length > 0
                                                text: modelData.description || ""
                                                color: "#9b9bad"
                                                font.pixelSize: 13
                                                elide: Text.ElideRight
                                                maximumLineCount: 2
                                                wrapMode: Text.Wrap
                                            }
                                        }

                                        RowLayout {
                                            spacing: 8

                                            Rectangle {
                                                visible: (modelData.url || "").length > 0
                                                implicitWidth: resWebLbl.implicitWidth + 18
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: resWebMouse.containsMouse ? "#252530" : "#1d1d25"
                                                border.color: "#2d2d39"
                                                border.width: 1

                                                Label {
                                                    id: resWebLbl
                                                    anchors.centerIn: parent
                                                    text: qsTr("Web")
                                                    color: "#c8c8d6"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                }

                                                MouseArea {
                                                    id: resWebMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.openExternalUrl(modelData.url)
                                                }
                                            }

                                            Rectangle {
                                                visible: Boolean(modelData.installedByParcel)
                                                implicitWidth: resRmLbl.implicitWidth + 20
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: resRmMouse.containsMouse && !backend.busy ? "#4a1e25" : "#22191c"
                                                border.color: resRmMouse.containsMouse && !backend.busy ? "#8c3542" : "#3a252a"
                                                border.width: 1

                                                Label {
                                                    id: resRmLbl
                                                    anchors.centerIn: parent
                                                    text: qsTr("Uninstall")
                                                    color: backend.busy ? "#6e5a5f" : "#f29ba7"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                }

                                                MouseArea {
                                                    id: resRmMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    enabled: !backend.busy
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: win.promptUninstall(modelData)
                                                }
                                            }

                                            Rectangle {
                                                visible: !modelData.installedByParcel
                                                implicitWidth: installBtnLbl.implicitWidth + 22
                                                implicitHeight: 32
                                                radius: theme.radius
                                                color: backend.busy ? "#2a2a32" : theme.accent
                                                opacity: installBtnMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                                                Label {
                                                    id: installBtnLbl
                                                    anchors.centerIn: parent
                                                    text: modelData.installedOnSystem ? qsTr("Track") : qsTr("Install")
                                                    color: backend.busy ? "#8a8a98" : theme.accentForeground
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                }

                                                MouseArea {
                                                    id: installBtnMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    enabled: !backend.busy
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.installApp(modelData)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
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

        // Uninstall / quit confirmation dialog
        ConfirmDialog {
            id: confirmDialog
            anchors.centerIn: parent
            onConfirmed: {
                if (mode === "uninstall") {
                    backend.uninstallApp(targetId)
                } else if (mode === "quit") {
                    backend.cancelOperation()
                    Qt.quit()
                }
            }
        }
    }
}
