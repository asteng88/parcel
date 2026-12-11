import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: pane
    color: theme.surface

    property var item: null
    property bool addToMenu: backend.defaultAddToMenu
    property string selectedCategory: "Auto (Recommended)"
    property string selectedMode: "default"

    signal installRequested(var item, string installMode, bool addToMenu, string menuCategory)
    signal previewPkgbuildRequested(var item, string installMode, string menuCategory)
    signal scanPageRequested(string url)
    signal scriptConfirmRequested(var item)
    signal uninstallRequested(var item)

    function badgeLabel(it) {
        if (!it) return ""
        const k = it.kind || it.source || ""
        if (k === "repo") return it.repository ? it.repository.toUpperCase() : "FEDORA"
        if (k === "copr") return "COPR"
        if (k === "aur") return "AUR"
        if (k === "flatpak") return "FLATPAK"
        if (k === "flatpakref") return ".FLATPAKREF"
        if (k === "appimage") return "APPIMAGE"
        if (k === "pkg") return "ARCH PKG"
        if (k === "archive") return "ARCHIVE"
        if (k === "deb") return ".DEB"
        if (k === "rpm") return ".RPM"
        if (k === "script") return "SCRIPT"
        if (k === "webpage") return "WEB PAGE"
        return k.toUpperCase()
    }

    function modeChoices(it) {
        if (!it) return []
        const k = it.kind || it.source || ""
        if (k === "rpm") {
            return [
                { key: "default", label: qsTr("Install Native Fedora RPM (dnf)") },
                { key: "rpm_local", label: qsTr("Extract Locally to ~/.local/opt (No Root)") }
            ]
        }
        if (k === "appimage") {
            return [
                { key: "appimage_local", label: qsTr("Install AppImage Locally (No Root)") },
                { key: "appimage_pkg", label: qsTr("Convert AppImage to Native Fedora RPM (rpmbuild)") }
            ]
        }
        if (k === "archive") {
            return [
                { key: "archive_local", label: qsTr("Install Locally to ~/.local/opt (No Root)") },
                { key: "archive_pkg", label: qsTr("Convert Archive to Native Fedora RPM (rpmbuild)") }
            ]
        }
        if (k === "deb") {
            return [
                { key: "deb_local", label: qsTr("Extract Locally to ~/.local/opt (No Root)") },
                { key: "deb_pkg", label: qsTr("Convert .deb to Native Fedora RPM (rpmbuild)") }
            ]
        }
        if (k === "flatpak" || k === "flatpakref") {
            return [
                { key: "flatpak_user", label: qsTr("Install for Current User (No Root)") },
                { key: "flatpak_system", label: qsTr("Install System-Wide (Admin)") }
            ]
        }
        return []
    }

    function primaryActionLabel(it) {
        if (!it) return qsTr("Install")
        if (it.installable === false) return qsTr("Unavailable")
        const k = it.kind || it.source || ""
        const isRemote = !(it.localPath || it.filePath) && Boolean(it.downloadUrl)
        if (k === "webpage") return qsTr("Scan Page for Linux Downloads")
        if (k === "script") return qsTr("Run Installer Script…")
        if (k === "copr") return qsTr("Enable COPR & Install")
        if (k === "rpm") {
            if (selectedMode === "rpm_local")
                return isRemote ? qsTr("Download & Extract Locally") : qsTr("Extract to ~/.local/opt")
            return isRemote ? qsTr("Download & Install RPM (dnf)") : qsTr("Install RPM via DNF")
        }
        if (k === "appimage") {
            if (selectedMode === "appimage_pkg")
                return isRemote ? qsTr("Download & Convert to RPM") : qsTr("Convert AppImage to RPM")
            return isRemote ? qsTr("Download & Install AppImage") : qsTr("Install AppImage Locally")
        }
        if (k === "archive") {
            if (selectedMode === "archive_pkg")
                return isRemote ? qsTr("Download, Build & Install RPM") : qsTr("Build & Install Fedora RPM")
            return isRemote ? qsTr("Download & Install Locally") : qsTr("Install to ~/.local/opt")
        }
        if (k === "deb") {
            if (selectedMode === "deb_pkg")
                return isRemote ? qsTr("Download & Convert .deb to RPM") : qsTr("Convert .deb to Fedora RPM")
            return isRemote ? qsTr("Download & Extract Locally") : qsTr("Extract to ~/.local/opt")
        }
        if (k === "flatpak" || k === "flatpakref")
            return qsTr("Install Flatpak")
        if (it.updateAvailable)
            return qsTr("Update")
        if (it.installedByParcel)
            return qsTr("Reinstall")
        if (it.installedOnSystem && (it.source === "repo" || it.source === "copr"))
            return qsTr("Track in Parcel")
        return isRemote ? qsTr("Download & Install") : qsTr("Install")
    }

    property bool itemInstallable: !item || item.installable !== false
    property bool hasInspectData: Boolean(item && (item.localPath || item.filePath) &&
                                          backend.inspectedLocalInfo &&
                                          backend.inspectedLocalInfo.filePath === (item.localPath || item.filePath))

    onItemChanged: {
        const choices = modeChoices(item)
        selectedMode = choices.length > 0 ? choices[0].key : "default"
        addToMenu = backend.defaultAddToMenu
        selectedCategory = "Auto (Recommended)"
        if (item && (item.localPath || item.filePath)) {
            const p = item.localPath || item.filePath
            const k = item.kind || ""
            if (k === "archive" || k === "deb" || k === "rpm" || k === "appimage")
                backend.inspectLocalPackage(p)
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: "#22222c"
    }

    // Empty placeholder
    Item {
        visible: !pane.item
        anchors.fill: parent
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 8
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Select an item")
                color: "#c8c8d6"
                font.pixelSize: 15
                font.weight: Font.Medium
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Choose a package, release, or local file on the left to inspect options and install.")
                color: "#7a7a8e"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }

    Flickable {
        visible: Boolean(pane.item)
        anchors.fill: parent
        anchors.margins: 18
        contentWidth: width
        contentHeight: detailCol.implicitHeight
        clip: true
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: detailCol
            width: parent.width
            spacing: 12

            // Title & badges
            Label {
                Layout.fillWidth: true
                text: pane.item ? (pane.item.displayName || pane.item.name || "") : ""
                color: "#f4f4f8"
                font.pixelSize: 16
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    implicitWidth: kindLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#252736"
                    Label {
                        id: kindLbl
                        anchors.centerIn: parent
                        text: pane.badgeLabel(pane.item)
                        color: theme.accent
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }

                Rectangle {
                    visible: Boolean(pane.item && pane.item.version)
                    implicitWidth: verLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#1e1e26"
                    Label {
                        id: verLbl
                        anchors.centerIn: parent
                        text: pane.item ? (pane.item.version || "") : ""
                        color: "#a4a4b8"
                        font.pixelSize: 11
                        font.family: "monospace"
                    }
                }

                Rectangle {
                    visible: Boolean(pane.item && pane.item.sizeLabel)
                    implicitWidth: szLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: "#1e1e26"
                    Label {
                        id: szLbl
                        anchors.centerIn: parent
                        text: pane.item ? (pane.item.sizeLabel || "") : ""
                        color: "#8e8ea2"
                        font.pixelSize: 11
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: Boolean(pane.item && pane.item.description)
                text: pane.item ? (pane.item.description || "") : ""
                color: "#a8a8ba"
                font.pixelSize: 12
                wrapMode: Text.Wrap
                lineHeight: 1.3
            }

            // Location / URL
            TextEdit {
                Layout.fillWidth: true
                visible: text.length > 0
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: "#74788c"
                font.pixelSize: 11
                font.family: "monospace"
                text: {
                    if (!pane.item) return ""
                    if (pane.item.localPath || pane.item.filePath)
                        return qsTr("File: %1").arg(pane.item.localPath || pane.item.filePath)
                    if (pane.item.downloadUrl)
                        return qsTr("Download: %1").arg(pane.item.downloadUrl)
                    if (pane.item.url)
                        return qsTr("URL: %1").arg(pane.item.url)
                    if (pane.item.packageId)
                        return qsTr("Package: %1").arg(pane.item.packageId)
                    return ""
                }
            }

            // Unavailable banner when this option will not install cleanly on this system
            Rectangle {
                visible: Boolean(pane.item && !pane.itemInstallable)
                Layout.fillWidth: true
                implicitHeight: unavailCol.implicitHeight + 18
                radius: theme.radius
                color: "#26181c"
                border.color: "#5c2c36"
                border.width: 1

                ColumnLayout {
                    id: unavailCol
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 4

                    Label {
                        text: qsTr("Cannot Install This Option")
                        color: "#f29ba7"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        text: (pane.item && pane.item.unavailableReason)
                              ? pane.item.unavailableReason
                              : qsTr("This package is incompatible with this system.")
                        color: "#d4a4ac"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Install Mode selector (AppImage, Archives, .deb, .rpm, Flatpak)
            Rectangle {
                visible: pane.itemInstallable && pane.modeChoices(pane.item).length > 0
                Layout.fillWidth: true
                implicitHeight: modeCol.implicitHeight + 20
                radius: theme.radius
                color: "#17171f"
                border.color: "#272733"
                border.width: 1

                ColumnLayout {
                    id: modeCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        text: qsTr("Install Mode")
                        color: "#dcdce8"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Repeater {
                        model: pane.modeChoices(pane.item)
                        delegate: Rectangle {
                            required property var modelData
                            property bool active: pane.selectedMode === modelData.key
                            Layout.fillWidth: true
                            implicitHeight: modeItemLbl.implicitHeight + 14
                            radius: Math.min(4, theme.radius)
                            color: active ? "#222432" : (modeMouse.containsMouse ? "#1d1d26" : "#131319")
                            border.color: active ? theme.accent : "#2a2a36"
                            border.width: 1

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Rectangle {
                                    width: 12
                                    height: 12
                                    radius: 6
                                    color: "transparent"
                                    border.color: active ? theme.accent : "#5a5a70"
                                    border.width: 1.5
                                    Rectangle {
                                        visible: active
                                        anchors.centerIn: parent
                                        width: 6
                                        height: 6
                                        radius: 3
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    id: modeItemLbl
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    color: active ? "#f0f0f8" : "#b8b8c8"
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                            }

                            MouseArea {
                                id: modeMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: pane.selectedMode = modelData.key
                            }
                        }
                    }

                    Label {
                        visible: Boolean(pane.item && (pane.item.kind === "flatpak" || pane.item.kind === "flatpakref") && !backend.flatpakAvailable)
                        Layout.fillWidth: true
                        text: qsTr("flatpak is not installed yet — Parcel will automatically install flatpak via pacman and add Flathub.")
                        color: "#d4b46a"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Inspected local package metadata card
            Rectangle {
                visible: pane.hasInspectData && (backend.inspectedLocalInfo.kind === "archive" || backend.inspectedLocalInfo.kind === "deb" || backend.inspectedLocalInfo.kind === "rpm")
                Layout.fillWidth: true
                implicitHeight: inspCol.implicitHeight + 20
                radius: theme.radius
                color: "#161820"
                border.color: "#282c3a"
                border.width: 1

                ColumnLayout {
                    id: inspCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 4

                    Label {
                        text: qsTr("Inspected Package Metadata")
                        color: "#d4d8ec"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Label {
                        Layout.fillWidth: true
                        color: "#9aa0b8"
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                        text: {
                            const info = backend.inspectedLocalInfo
                            if (!info || !info.valid)
                                return info && info.error ? info.error : qsTr("Inspecting…")
                            let lines = []
                            lines.push(qsTr("App: %1 (slug: %2, version: %3)").arg(info.appName || "").arg(info.slug || "").arg(info.version || "—"))
                            if (info.kind === "archive") {
                                if (info.mainExecutable)
                                    lines.push(qsTr("Executable: %1").arg(info.mainExecutable) + (info.cliExecutable ? ("  |  CLI: " + info.cliExecutable) : ""))
                                if (info.iconRelpath || info.asarIconEntry)
                                    lines.push(qsTr("Icon: %1").arg(info.iconRelpath || (info.asarRelpath + ":" + info.asarIconEntry)))
                            } else if (info.kind === "deb" || info.kind === "rpm") {
                                lines.push(qsTr("Arch: %1").arg(info.architecture || (info.kind === "rpm" ? "x86_64" : "amd64")))
                            }
                            if (info.hasChromeSandbox)
                                lines.push(qsTr("Electron chrome-sandbox detected (handled automatically)"))
                            if (info.updateFeedUrl)
                                lines.push(qsTr("Update feed: %1").arg(info.updateFeedUrl))
                            else if (info.githubRepo)
                                lines.push(qsTr("GitHub: %1").arg(info.githubRepo))
                            else if (info.homepageUrl)
                                lines.push(qsTr("Homepage: %1").arg(info.homepageUrl))
                            return lines.join("\n")
                        }
                    }
                }
            }

            // SHA-256 checksum verification card for local files
            Rectangle {
                visible: pane.hasInspectData && Boolean(backend.inspectedLocalInfo.checksumSummary)
                Layout.fillWidth: true
                implicitHeight: csumCol.implicitHeight + 16
                radius: theme.radius
                color: backend.inspectedLocalInfo.checksumMismatch
                       ? "#2d171c"
                       : (backend.inspectedLocalInfo.checksumVerified ? "#16241b" : "#151720")
                border.color: backend.inspectedLocalInfo.checksumMismatch
                              ? "#8c3542"
                              : (backend.inspectedLocalInfo.checksumVerified ? "#2d5c3d" : "#252936")
                border.width: 1

                ColumnLayout {
                    id: csumCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 3

                    Label {
                        Layout.fillWidth: true
                        text: backend.inspectedLocalInfo.checksumSummary || ""
                        color: backend.inspectedLocalInfo.checksumMismatch
                               ? "#ff9ca8"
                               : (backend.inspectedLocalInfo.checksumVerified ? "#8ce09b" : "#969eb4")
                        font.pixelSize: 11
                        font.weight: (backend.inspectedLocalInfo.checksumVerified || backend.inspectedLocalInfo.checksumMismatch)
                                     ? Font.DemiBold : Font.Normal
                        wrapMode: Text.Wrap
                    }

                    TextEdit {
                        Layout.fillWidth: true
                        visible: Boolean(backend.inspectedLocalInfo.sha256)
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: backend.inspectedLocalInfo.sha256 || ""
                        color: "#72788e"
                        font.family: "monospace"
                        font.pixelSize: 10
                    }
                }
            }

            // Online version check card for local files
            Rectangle {
                visible: pane.hasInspectData && (backend.inspectingLocal || Boolean(backend.inspectedLocalInfo.onlineNote))
                Layout.fillWidth: true
                implicitHeight: onlineCol.implicitHeight + 18
                radius: theme.radius
                color: backend.inspectedLocalInfo.onlineUpdateAvailable ? "#2a2315" : "#151820"
                border.color: backend.inspectedLocalInfo.onlineUpdateAvailable ? theme.accent : "#262b38"
                border.width: 1

                ColumnLayout {
                    id: onlineCol
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: backend.inspectingLocal
                              ? qsTr("Checking online sources for a newer version…")
                              : (backend.inspectedLocalInfo.onlineNote || "")
                        color: backend.inspectedLocalInfo.onlineUpdateAvailable ? theme.accent : "#98a4bc"
                        font.pixelSize: 12
                        font.weight: backend.inspectedLocalInfo.onlineUpdateAvailable ? Font.DemiBold : Font.Normal
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        visible: Boolean(backend.inspectedLocalInfo.onlineUpdateAvailable && backend.inspectedLocalInfo.onlineUpdateUrl)
                        Layout.fillWidth: true
                        implicitHeight: 34
                        radius: theme.radius
                        color: backend.busy ? "#2a2a32" : theme.accent
                        opacity: dlLatestMouse.containsMouse && !backend.busy ? 0.9 : 1.0

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Download Latest (%1) & Install").arg(backend.inspectedLocalInfo.onlineLatestVersion || "")
                            color: backend.busy ? "#8a8a98" : theme.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: dlLatestMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !backend.busy
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.downloadAndInstallLatestForLocal(pane.selectedMode, pane.addToMenu, pane.selectedCategory)
                        }
                    }
                }
            }

            // Application Launcher Integration box (enabled by default, matching fedora-app-finder)
            Rectangle {
                visible: Boolean(pane.item && pane.item.kind !== "webpage" && pane.item.kind !== "script")
                Layout.fillWidth: true
                implicitHeight: menuCol.implicitHeight + 20
                radius: theme.radius
                color: "#17171f"
                border.color: "#272733"
                border.width: 1

                ColumnLayout {
                    id: menuCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        text: qsTr("App Launcher Entry")
                        color: "#dcdce8"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            width: 18
                            height: 18
                            radius: Math.min(4, theme.radius)
                            color: pane.addToMenu ? theme.accent : "#121218"
                            border.color: pane.addToMenu ? theme.accent : "#46465a"
                            border.width: 1.5
                            Label {
                                anchors.centerIn: parent
                                visible: pane.addToMenu
                                text: "✓"
                                color: theme.accentForeground
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: pane.addToMenu = !pane.addToMenu
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Add to application launcher under category")
                            color: "#c8c8d8"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: pane.addToMenu = !pane.addToMenu
                            }
                        }
                    }

                    ComboBox {
                        Layout.fillWidth: true
                        enabled: pane.addToMenu
                        model: backend.menuCategoryChoices
                        Material.roundedScale: theme.radius
                        currentIndex: Math.max(0, backend.menuCategoryChoices.indexOf(pane.selectedCategory))
                        onActivated: pane.selectedCategory = currentText
                    }
                }
            }

            // Preview PKGBUILD button when a native pacman conversion mode is selected for a local file
            Rectangle {
                visible: Boolean(pane.item && (pane.item.localPath || pane.item.filePath) &&
                                 (pane.selectedMode === "appimage_pkg" || pane.selectedMode === "archive_pkg" ||
                                  pane.selectedMode === "deb_pkg" || pane.selectedMode === "rpm_pkg"))
                Layout.fillWidth: true
                implicitHeight: 32
                radius: theme.radius
                color: prevPbMouse.containsMouse ? "#262836" : "#1b1d27"
                border.color: "#323548"
                border.width: 1

                Label {
                    anchors.centerIn: parent
                    text: qsTr("Preview Generated PKGBUILD")
                    color: "#c8d0e8"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: prevPbMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: pane.previewPkgbuildRequested(pane.item, pane.selectedMode, pane.selectedCategory)
                }
            }

            // Primary Action CTA
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 38
                radius: theme.radius
                color: (backend.busy || !pane.itemInstallable) ? "#262630" : theme.accent
                opacity: primaryMouse.containsMouse && !backend.busy && pane.itemInstallable ? 0.9 : 1.0

                Label {
                    anchors.centerIn: parent
                    text: pane.primaryActionLabel(pane.item)
                    color: (backend.busy || !pane.itemInstallable) ? "#78788a" : theme.accentForeground
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: primaryMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !backend.busy && Boolean(pane.item) && pane.itemInstallable
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (!pane.item) return
                        const k = pane.item.kind || pane.item.source || ""
                        if (k === "webpage" && pane.item.url) {
                            pane.scanPageRequested(pane.item.url)
                        } else if (k === "script") {
                            pane.scriptConfirmRequested(pane.item)
                        } else {
                            pane.installRequested(pane.item, pane.selectedMode, pane.addToMenu, pane.selectedCategory)
                        }
                    }
                }
            }

            // Secondary row: Open Browser / Folder + Uninstall if installed
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    visible: Boolean(pane.item && (pane.item.url || pane.item.localPath || pane.item.filePath))
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: theme.radius
                    color: secMouse.containsMouse ? "#252530" : "#1c1c24"
                    border.color: "#2e2e3a"
                    border.width: 1

                    Label {
                        anchors.centerIn: parent
                        text: (pane.item && pane.item.url) ? qsTr("Open in Browser") : qsTr("Open Folder")
                        color: "#d4d4e2"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: secMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!pane.item) return
                            if (pane.item.url)
                                backend.openExternalUrl(pane.item.url)
                            else
                                backend.openLocalFolder(pane.item.localPath || pane.item.filePath)
                        }
                    }
                }

                Rectangle {
                    visible: Boolean(pane.item && pane.item.installedByParcel)
                    implicitWidth: uninstLbl.implicitWidth + 24
                    implicitHeight: 34
                    radius: theme.radius
                    color: uninstMouse.containsMouse && !backend.busy ? "#4a1e25" : "#24181b"
                    border.color: uninstMouse.containsMouse && !backend.busy ? "#8c3542" : "#3a252a"
                    border.width: 1

                    Label {
                        id: uninstLbl
                        anchors.centerIn: parent
                        text: qsTr("Uninstall")
                        color: backend.busy ? "#6e5a5f" : "#f29ba7"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: uninstMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !backend.busy
                        cursorShape: Qt.PointingHandCursor
                        onClicked: pane.uninstallRequested(pane.item)
                    }
                }
            }
        }
    }
}
