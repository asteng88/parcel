import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: pane
    color: theme.background
    Behavior on color { ColorAnimation { duration: theme.duration(280); easing.type: Easing.InOutQuad } }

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
        if (k === "repo") return it.repository === "omarchy" ? "OMARCHY" : (it.repository ? it.repository.toUpperCase() : "REPO")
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
        if (k === "appimage") {
            return [
                { key: "appimage_local", label: qsTr("Install AppImage Locally (No Root)") },
                { key: "appimage_pkg", label: qsTr("Convert AppImage to Native Arch Package (pacman)") }
            ]
        }
        if (k === "archive") {
            return [
                { key: "archive_local", label: qsTr("Install Locally to ~/.local/opt (No Root)") },
                { key: "archive_pkg", label: qsTr("Convert Archive to Native Arch Package (pacman)") }
            ]
        }
        if (k === "deb") {
            return [
                { key: "deb_local", label: qsTr("Extract Locally to ~/.local/opt (No Root)") },
                { key: "deb_pkg", label: qsTr("Convert .deb to Native Arch Package (pacman)") }
            ]
        }
        if (k === "rpm") {
            return [
                { key: "rpm_local", label: qsTr("Extract Locally to ~/.local/opt (No Root)") },
                { key: "rpm_pkg", label: qsTr("Convert .rpm to Native Arch Package (pacman)") }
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
        if (k === "appimage") {
            if (selectedMode === "appimage_pkg")
                return isRemote ? qsTr("Download & Convert to Pacman") : qsTr("Convert AppImage to Pacman")
            return isRemote ? qsTr("Download & Install AppImage") : qsTr("Install AppImage Locally")
        }
        if (k === "archive") {
            if (selectedMode === "archive_pkg")
                return isRemote ? qsTr("Download, Build & Install Pkg") : qsTr("Build & Install Arch Pkg")
            return isRemote ? qsTr("Download & Install Locally") : qsTr("Install to ~/.local/opt")
        }
        if (k === "deb") {
            if (selectedMode === "deb_pkg")
                return isRemote ? qsTr("Download & Convert .deb") : qsTr("Convert .deb to Pacman")
            return isRemote ? qsTr("Download & Extract Locally") : qsTr("Extract to ~/.local/opt")
        }
        if (k === "rpm") {
            if (selectedMode === "rpm_pkg")
                return isRemote ? qsTr("Download & Convert .rpm") : qsTr("Convert .rpm to Pacman")
            return isRemote ? qsTr("Download & Extract Locally") : qsTr("Extract to ~/.local/opt")
        }
        if (k === "flatpak" || k === "flatpakref")
            return qsTr("Install Flatpak")
        if (it.updateAvailable)
            return qsTr("Update")
        if (it.installedByParcel)
            return qsTr("Reinstall")
        if (it.installedOnSystem && (it.source === "repo" || it.source === "aur"))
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

    // Hairline divider against master list
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: theme.track
    }

    // Empty placeholder
    Item {
        visible: !pane.item
        anchors.fill: parent
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - theme.space(40)
            spacing: theme.space(8)
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Select an item")
                color: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Choose a package, release, or local file on the left to inspect options and install.")
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
                wrapMode: Text.Wrap
            }
        }
    }

    Flickable {
        visible: Boolean(pane.item)
        anchors.fill: parent
        anchors.margins: theme.space(16)
        contentWidth: width
        contentHeight: detailCol.implicitHeight
        clip: true
        ScrollBar.vertical: OmScrollBar { id: detailScroll; policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: detailCol
            width: parent.width - (detailScroll.visible ? theme.space(12) : 0)
            spacing: theme.space(12)

            // Title & badges
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: pane.item ? (pane.item.displayName || pane.item.name || "") : ""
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
                    text: pane.badgeLabel(pane.item)
                    tone: "accent"
                }

                OmBadge {
                    visible: Boolean(pane.item && pane.item.version)
                    text: pane.item ? (pane.item.version || "") : ""
                    tone: "muted"
                }

                OmBadge {
                    visible: Boolean(pane.item && pane.item.sizeLabel)
                    text: pane.item ? (pane.item.sizeLabel || "") : ""
                    tone: "muted"
                }
            }

            Text {
                Layout.fillWidth: true
                visible: Boolean(pane.item && pane.item.description)
                textFormat: Text.PlainText
                text: pane.item ? (pane.item.description || "") : ""
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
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
                color: theme.textFaint
                selectionColor: theme.selectionFill
                selectedTextColor: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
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
            OmCard {
                visible: Boolean(pane.item && !pane.itemInstallable)
                Layout.fillWidth: true
                implicitHeight: unavailCol.implicitHeight + theme.space(18)
                tone: "urgent"

                ColumnLayout {
                    id: unavailCol
                    anchors.fill: parent
                    anchors.margins: theme.space(9)
                    spacing: theme.space(4)

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("Cannot Install This Option")
                        color: theme.urgent
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: (pane.item && pane.item.unavailableReason)
                              ? pane.item.unavailableReason
                              : qsTr("This package is incompatible with this system.")
                        color: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBodySmall
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Install Mode selector (AppImage, Archives, .deb, .rpm, Flatpak)
            OmCard {
                visible: pane.itemInstallable && pane.modeChoices(pane.item).length > 0
                Layout.fillWidth: true
                implicitHeight: modeCol.implicitHeight + theme.space(20)

                ColumnLayout {
                    id: modeCol
                    anchors.fill: parent
                    anchors.margins: theme.space(10)
                    spacing: theme.space(8)

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("Install Mode")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: true
                    }

                    Repeater {
                        model: pane.modeChoices(pane.item)
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool active: pane.selectedMode === modelData.key
                            Layout.fillWidth: true
                            implicitHeight: modeChoice.implicitHeight + theme.space(12)
                            radius: theme.smallRadius
                            color: active ? theme.menuSelectedBackground : (modeMouse.containsMouse ? theme.hoverFill : "transparent")
                            border.color: active ? theme.accentColor : (modeMouse.containsMouse ? theme.hoverBorder : theme.track)
                            border.width: Math.max(1, theme.normalBorderWidth)
                            Behavior on color { ColorAnimation { duration: theme.duration(120) } }

                            OmCheckbox {
                                id: modeChoice
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: theme.space(10)
                                anchors.rightMargin: theme.space(10)
                                exclusive: true
                                checked: active
                                fontSize: theme.fontBodySmall
                                label: modelData.label
                                onToggled: pane.selectedMode = modelData.key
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

                    Text {
                        visible: Boolean(pane.item && (pane.item.kind === "flatpak" || pane.item.kind === "flatpakref") && !backend.flatpakAvailable)
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: qsTr("flatpak is not installed yet — Parcel will automatically install flatpak via pacman and add Flathub.")
                        color: theme.warning
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Inspected local package metadata card
            OmCard {
                visible: pane.hasInspectData && (backend.inspectedLocalInfo.kind === "archive" || backend.inspectedLocalInfo.kind === "deb" || backend.inspectedLocalInfo.kind === "rpm")
                Layout.fillWidth: true
                implicitHeight: inspCol.implicitHeight + theme.space(20)

                ColumnLayout {
                    id: inspCol
                    anchors.fill: parent
                    anchors.margins: theme.space(10)
                    spacing: theme.space(4)

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("Inspected Package Metadata")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        color: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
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
            OmCard {
                visible: pane.hasInspectData && Boolean(backend.inspectedLocalInfo.checksumSummary)
                Layout.fillWidth: true
                implicitHeight: csumCol.implicitHeight + theme.space(16)
                tone: backend.inspectedLocalInfo.checksumMismatch
                      ? "urgent"
                      : (backend.inspectedLocalInfo.checksumVerified ? "success" : "")

                ColumnLayout {
                    id: csumCol
                    anchors.fill: parent
                    anchors.margins: theme.space(8)
                    spacing: theme.space(3)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.inspectedLocalInfo.checksumSummary || ""
                        color: backend.inspectedLocalInfo.checksumMismatch
                               ? theme.urgent
                               : (backend.inspectedLocalInfo.checksumVerified ? theme.success : theme.textDim)
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        font.bold: Boolean(backend.inspectedLocalInfo.checksumVerified || backend.inspectedLocalInfo.checksumMismatch)
                        wrapMode: Text.Wrap
                    }

                    TextEdit {
                        Layout.fillWidth: true
                        visible: Boolean(backend.inspectedLocalInfo.sha256)
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: backend.inspectedLocalInfo.sha256 || ""
                        color: theme.textFaint
                        selectionColor: theme.selectionFill
                        selectedTextColor: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                    }
                }
            }

            // Online version check card for local files
            OmCard {
                visible: pane.hasInspectData && (backend.inspectingLocal || Boolean(backend.inspectedLocalInfo.onlineNote))
                Layout.fillWidth: true
                implicitHeight: onlineCol.implicitHeight + theme.space(18)
                tone: backend.inspectedLocalInfo.onlineUpdateAvailable ? "accent" : ""

                ColumnLayout {
                    id: onlineCol
                    anchors.fill: parent
                    anchors.margins: theme.space(9)
                    spacing: theme.space(8)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: backend.inspectingLocal
                              ? qsTr("Checking online sources for a newer version…")
                              : (backend.inspectedLocalInfo.onlineNote || "")
                        color: backend.inspectedLocalInfo.onlineUpdateAvailable ? theme.accentColor : theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBodySmall
                        font.bold: Boolean(backend.inspectedLocalInfo.onlineUpdateAvailable)
                        wrapMode: Text.Wrap
                    }

                    OmButton {
                        visible: Boolean(backend.inspectedLocalInfo.onlineUpdateAvailable && backend.inspectedLocalInfo.onlineUpdateUrl)
                        Layout.fillWidth: true
                        primary: true
                        compact: true
                        enabled: !backend.busy
                        text: qsTr("Download Latest (%1) & Install").arg(backend.inspectedLocalInfo.onlineLatestVersion || "")
                        onClicked: backend.downloadAndInstallLatestForLocal(pane.selectedMode, pane.addToMenu, pane.selectedCategory)
                    }
                }
            }

            // Application Launcher Integration box
            OmCard {
                visible: Boolean(pane.item && pane.item.kind !== "webpage" && pane.item.kind !== "script")
                Layout.fillWidth: true
                implicitHeight: menuCol.implicitHeight + theme.space(20)

                ColumnLayout {
                    id: menuCol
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

                    OmCheckbox {
                        Layout.fillWidth: true
                        checked: pane.addToMenu
                        fontSize: theme.fontBodySmall
                        label: qsTr("Add to application launcher under category")
                        onToggled: pane.addToMenu = !pane.addToMenu
                    }

                    OmDropdown {
                        Layout.fillWidth: true
                        enabled: pane.addToMenu
                        model: backend.menuCategoryChoices
                        currentValue: pane.selectedCategory
                        onActivated: function(v) { pane.selectedCategory = v }
                    }
                }
            }

            // Preview PKGBUILD button when a native pacman conversion mode is selected for a local file
            OmButton {
                visible: Boolean(pane.item && (pane.item.localPath || pane.item.filePath) &&
                                 (pane.selectedMode === "appimage_pkg" || pane.selectedMode === "archive_pkg" ||
                                  pane.selectedMode === "deb_pkg" || pane.selectedMode === "rpm_pkg"))
                Layout.fillWidth: true
                compact: true
                text: qsTr("Preview Generated PKGBUILD")
                onClicked: pane.previewPkgbuildRequested(pane.item, pane.selectedMode, pane.selectedCategory)
            }

            // Primary Action CTA
            OmButton {
                Layout.fillWidth: true
                primary: pane.itemInstallable
                enabled: !backend.busy && Boolean(pane.item) && pane.itemInstallable
                text: pane.primaryActionLabel(pane.item)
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

            // Secondary row: Open Browser / Folder + Uninstall if installed
            RowLayout {
                Layout.fillWidth: true
                spacing: theme.space(8)

                OmButton {
                    visible: Boolean(pane.item && (pane.item.url || pane.item.localPath || pane.item.filePath))
                    Layout.fillWidth: true
                    compact: true
                    text: (pane.item && pane.item.url) ? qsTr("Open in Browser") : qsTr("Open Folder")
                    onClicked: {
                        if (!pane.item) return
                        if (pane.item.url)
                            backend.openExternalUrl(pane.item.url)
                        else
                            backend.openLocalFolder(pane.item.localPath || pane.item.filePath)
                    }
                }

                OmButton {
                    visible: Boolean(pane.item && pane.item.installedByParcel)
                    compact: true
                    urgent: true
                    enabled: !backend.busy
                    text: qsTr("Uninstall")
                    onClicked: pane.uninstallRequested(pane.item)
                }
            }
        }
    }
}
