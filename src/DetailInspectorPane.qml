import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Rectangle {
    id: pane
    color: theme.surface

    property var item: null
    property bool addToMenu: backend.defaultAddToMenu
    property string selectedCategory: "Auto (Recommended)"
    property string selectedMode: "default"

    signal installRequested(var item, string installMode, bool addToMenu, string menuCategory)
    signal previewSpecRequested(var item, string installMode, string menuCategory)
    signal scanPageRequested(string url)
    signal scriptConfirmRequested(var item)
    signal uninstallRequested(var item)

    function badgeLabel(it) {
        if (!it) return ""
        const k = it.kind || it.source || ""
        if (k === "repo") return it.repository ? it.repository.toUpperCase() : "FEDORA"
        if (k === "copr") return "COPR"
        if (k === "flatpak") return "FLATPAK"
        if (k === "flatpakbundle") return ".FLATPAK"
        if (k === "flatpakref") return ".FLATPAKREF"
        if (k === "appimage") return "APPIMAGE"
        if (k === "archive") return "ARCHIVE"
        if (k === "deb") return ".DEB"
        if (k === "rpm" || k === "pkg") return ".RPM"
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
        if (k === "flatpakbundle") {
            return [
                { key: "flatpak_user", label: qsTr("Install Flatpak for Current User (No Root)") },
                { key: "flatpak_system", label: qsTr("Install Flatpak System-Wide (Admin)") },
                { key: "flatpak_pkg", label: qsTr("Convert .flatpak to Native Fedora RPM (rpmbuild)") },
                { key: "flatpak_local", label: qsTr("Extract Locally to ~/.local/opt (No Root)") }
            ]
        }
        if (k === "flatpakref") {
            return [
                { key: "flatpak_user", label: qsTr("Install Flatpak for Current User (No Root)") },
                { key: "flatpak_system", label: qsTr("Install Flatpak System-Wide (Admin)") },
                { key: "flatpak_pkg", label: qsTr("Convert .flatpakref to Native Fedora RPM (rpmbuild)") }
            ]
        }
        if (k === "flatpak") {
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
        if (k === "flatpakbundle" || k === "flatpakref") {
            if (selectedMode === "flatpak_pkg")
                return isRemote ? qsTr("Download & Convert to RPM") : qsTr("Convert Flatpak to Fedora RPM")
            if (selectedMode === "flatpak_local")
                return isRemote ? qsTr("Download & Extract Locally") : qsTr("Extract to ~/.local/opt")
            return qsTr("Install Flatpak")
        }
        if (k === "flatpak")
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
    property string lastInspectedPath: ""

    function triggerLocalInspect() {
        if (!pane.visible || !pane.item)
            return
        const p = pane.item.localPath || pane.item.filePath || ""
        if (!p)
            return
        const k = pane.item.kind || ""
        if (k !== "archive" && k !== "deb" && k !== "rpm" && k !== "appimage" && k !== "flatpakbundle" && k !== "flatpakref")
            return
        if (p === lastInspectedPath && backend.inspectedLocalInfo && backend.inspectedLocalInfo.filePath === p)
            return
        lastInspectedPath = p
        backend.inspectLocalPackage(p)
    }

    onItemChanged: {
        const choices = modeChoices(item)
        selectedMode = choices.length > 0 ? choices[0].key : "default"
        addToMenu = backend.defaultAddToMenu
        selectedCategory = "Auto (Recommended)"
        triggerLocalInspect()
    }

    onVisibleChanged: {
        if (visible)
            triggerLocalInspect()
    }

    // Left hairline divider
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: theme.divider
    }

    // Empty placeholder
    Item {
        visible: !pane.item
        anchors.fill: parent

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: 10

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                radius: 22
                color: theme.accentBg

                ModernIcon {
                    anchors.centerIn: parent
                    name: "box"
                    size: 20
                    color: theme.accent
                }
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Select an item")
                color: theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Choose a Fedora package, release, or local file on the left to inspect options and install.")
                color: theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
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
            width: parent.width - 4
            spacing: 14

            // Title & badges
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: pane.item ? (pane.item.displayName || pane.item.name || "") : ""
                    color: theme.text
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    ModernBadge {
                        text: pane.badgeLabel(pane.item)
                        role: "primary"
                    }

                    ModernBadge {
                        visible: Boolean(pane.item && pane.item.version)
                        text: pane.item ? (pane.item.version || "") : ""
                        role: "neutral"
                    }

                    ModernBadge {
                        visible: Boolean(pane.item && pane.item.sizeLabel)
                        text: pane.item ? (pane.item.sizeLabel || "") : ""
                        role: "neutral"
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: Boolean(pane.item && pane.item.description)
                    text: pane.item ? (pane.item.description || "") : ""
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                }

                TextEdit {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: theme.textFaint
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
            }

            // Unavailable warning card
            SectionCard {
                visible: Boolean(pane.item && !pane.itemInstallable)
                Layout.fillWidth: true
                title: qsTr("Cannot Install This Option")
                iconName: "warning"
                badgeText: qsTr("Blocked")
                badgeRole: "danger"
                border.color: theme.dangerBorder
                color: theme.dangerBg

                Label {
                    Layout.fillWidth: true
                    text: (pane.item && pane.item.unavailableReason)
                          ? pane.item.unavailableReason
                          : qsTr("This package is incompatible with this Fedora system.")
                    color: theme.text
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }

            // Install Mode Card
            SectionCard {
                visible: pane.itemInstallable && pane.modeChoices(pane.item).length > 0
                Layout.fillWidth: true
                title: qsTr("Install Mode")
                iconName: "sliders"

                Repeater {
                    model: pane.modeChoices(pane.item)
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool active: pane.selectedMode === modelData.key
                        Layout.fillWidth: true
                        implicitHeight: modeItemLbl.implicitHeight + 16
                        radius: theme.radiusMd
                        color: active ? theme.accentBg : (modeMouse.containsMouse ? theme.surfaceHover : theme.surfaceAlt)
                        border.color: active ? theme.accentBorder : theme.border
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            Rectangle {
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                radius: 7
                                color: "transparent"
                                border.color: active ? theme.accent : theme.textFaint
                                border.width: 1.5
                                Rectangle {
                                    visible: active
                                    anchors.centerIn: parent
                                    width: 7
                                    height: 7
                                    radius: 4
                                    color: theme.accent
                                }
                            }

                            Label {
                                id: modeItemLbl
                                Layout.fillWidth: true
                                text: modelData.label
                                color: active ? theme.text : theme.textMuted
                                font.pixelSize: 12
                                font.weight: active ? Font.Medium : Font.Normal
                                wrapMode: Text.WordWrap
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
                    visible: pane.selectedMode === "appimage_pkg" || pane.selectedMode === "archive_pkg" ||
                             pane.selectedMode === "deb_pkg" || pane.selectedMode === "flatpak_pkg"
                    Layout.fillWidth: true
                    text: qsTr("The converted .rpm package will also be saved to %1.").arg(backend.downloadsDir)
                    color: theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Label {
                    visible: Boolean(pane.item && (pane.item.kind === "flatpak" || pane.item.kind === "flatpakbundle" || pane.item.kind === "flatpakref") && !backend.flatpakAvailable)
                    Layout.fillWidth: true
                    text: (pane.selectedMode === "flatpak_pkg" || pane.selectedMode === "flatpak_local")
                          ? qsTr("flatpak is required to extract or convert .flatpak files — install 'flatpak' via DNF first, or use Install Flatpak mode.")
                          : qsTr("flatpak is not installed yet — Parcel will automatically install flatpak via DNF and add Flathub.")
                    color: theme.warning
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }

            // Inspected local package metadata
            SectionCard {
                visible: pane.hasInspectData && (backend.inspectedLocalInfo.kind === "archive" || backend.inspectedLocalInfo.kind === "deb" || backend.inspectedLocalInfo.kind === "rpm" || backend.inspectedLocalInfo.kind === "flatpakbundle" || backend.inspectedLocalInfo.kind === "flatpakref")
                Layout.fillWidth: true
                title: qsTr("Inspected Package Metadata")
                iconName: "info"

                Label {
                    Layout.fillWidth: true
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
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
                        } else if (info.kind === "flatpakbundle" || info.kind === "flatpakref") {
                            if (info.appId)
                                lines.push(qsTr("App ID: %1  |  Arch: %2  |  Branch: %3").arg(info.appId).arg(info.architecture || "x86_64").arg(info.branch || "stable"))
                            if (info.runtime)
                                lines.push(qsTr("Runtime: %1").arg(info.runtime))
                            if (info.command)
                                lines.push(qsTr("Command: %1").arg(info.command))
                            if (info.runtimeRepo)
                                lines.push(qsTr("Runtime Repo: %1").arg(info.runtimeRepo))
                            else if (info.refUrl)
                                lines.push(qsTr("Remote URL: %1").arg(info.refUrl))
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

            // SHA-256 Checksum verification card
            SectionCard {
                visible: pane.hasInspectData && Boolean(backend.inspectedLocalInfo.checksumSummary)
                Layout.fillWidth: true
                title: qsTr("SHA-256 Verification")
                iconName: "shield"
                badgeText: backend.inspectedLocalInfo.checksumMismatch
                           ? qsTr("Mismatch")
                           : (backend.inspectedLocalInfo.checksumVerified ? qsTr("Verified") : qsTr("Computed"))
                badgeRole: backend.inspectedLocalInfo.checksumMismatch
                           ? "danger"
                           : (backend.inspectedLocalInfo.checksumVerified ? "success" : "neutral")
                border.color: backend.inspectedLocalInfo.checksumMismatch
                              ? theme.dangerBorder
                              : (backend.inspectedLocalInfo.checksumVerified ? theme.successBorder : theme.border)

                Label {
                    Layout.fillWidth: true
                    text: backend.inspectedLocalInfo.checksumSummary || ""
                    color: backend.inspectedLocalInfo.checksumMismatch
                           ? theme.danger
                           : (backend.inspectedLocalInfo.checksumVerified ? theme.success : theme.textMuted)
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                TextEdit {
                    Layout.fillWidth: true
                    visible: Boolean(backend.inspectedLocalInfo.sha256)
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    text: backend.inspectedLocalInfo.sha256 || ""
                    color: theme.textFaint
                    font.family: "monospace"
                    font.pixelSize: 10
                }
            }

            // Online version check card for local files
            SectionCard {
                visible: pane.hasInspectData && (backend.inspectingLocal || Boolean(backend.inspectedLocalInfo.onlineNote))
                Layout.fillWidth: true
                title: qsTr("Upstream Release Check")
                iconName: "refresh"
                badgeText: backend.inspectedLocalInfo.onlineUpdateAvailable ? qsTr("Newer Available") : ""
                badgeRole: "warning"
                border.color: backend.inspectedLocalInfo.onlineUpdateAvailable ? theme.warningBorder : theme.border

                Label {
                    Layout.fillWidth: true
                    text: backend.inspectingLocal
                          ? qsTr("Checking online sources for a newer version…")
                          : (backend.inspectedLocalInfo.onlineNote || "")
                    color: backend.inspectedLocalInfo.onlineUpdateAvailable ? theme.warning : theme.textMuted
                    font.pixelSize: 12
                    font.weight: backend.inspectedLocalInfo.onlineUpdateAvailable ? Font.Medium : Font.Normal
                    wrapMode: Text.WordWrap
                }

                ModernButton {
                    visible: Boolean(backend.inspectedLocalInfo.onlineUpdateAvailable && backend.inspectedLocalInfo.onlineUpdateUrl)
                    Layout.fillWidth: true
                    text: qsTr("Download Latest (%1) & Install").arg(backend.inspectedLocalInfo.onlineLatestVersion || "")
                    variant: "filled"
                    role: "primary"
                    iconName: "download"
                    enabled: !backend.busy
                    onClicked: backend.downloadAndInstallLatestForLocal(pane.selectedMode, pane.addToMenu, pane.selectedCategory)
                }
            }

            // Application Launcher Integration Card
            SectionCard {
                visible: Boolean(pane.item && pane.item.kind !== "webpage" && pane.item.kind !== "script")
                Layout.fillWidth: true
                title: qsTr("App Launcher Entry")
                iconName: "layers"

                FluentSwitch {
                    Layout.fillWidth: true
                    checked: pane.addToMenu
                    text: qsTr("Add to application launcher")
                    onToggled: function(v) { pane.addToMenu = v }
                }

                ComboBox {
                    Layout.fillWidth: true
                    enabled: pane.addToMenu
                    model: backend.menuCategoryChoices
                    currentIndex: Math.max(0, backend.menuCategoryChoices.indexOf(pane.selectedCategory))
                    onActivated: pane.selectedCategory = currentText
                }
            }

            // Preview Generated RPM .spec button
            ModernButton {
                visible: Boolean(pane.item && (pane.item.localPath || pane.item.filePath) &&
                                 (pane.selectedMode === "appimage_pkg" || pane.selectedMode === "archive_pkg" ||
                                  pane.selectedMode === "deb_pkg" || pane.selectedMode === "flatpak_pkg"))
                Layout.fillWidth: true
                text: qsTr("Preview Generated RPM .spec")
                variant: "outline"
                iconName: "file_code"
                onClicked: pane.previewSpecRequested(pane.item, pane.selectedMode, pane.selectedCategory)
            }

            // Primary Action CTA
            ModernButton {
                Layout.fillWidth: true
                implicitHeight: 38
                text: pane.primaryActionLabel(pane.item)
                variant: "filled"
                role: "primary"
                iconName: (pane.item && pane.item.kind === "webpage") ? "search" : "download"
                enabled: !backend.busy && Boolean(pane.item) && pane.itemInstallable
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

            // Secondary row: Open Browser / Folder + Uninstall
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ModernButton {
                    visible: Boolean(pane.item && (pane.item.url || pane.item.localPath || pane.item.filePath))
                    Layout.fillWidth: true
                    text: (pane.item && pane.item.url) ? qsTr("Open in Browser") : qsTr("Open Folder")
                    variant: "outline"
                    iconName: (pane.item && pane.item.url) ? "external_link" : "folder"
                    onClicked: {
                        if (!pane.item) return
                        if (pane.item.url)
                            backend.openExternalUrl(pane.item.url)
                        else
                            backend.openLocalFolder(pane.item.localPath || pane.item.filePath)
                    }
                }

                ModernButton {
                    visible: Boolean(pane.item && pane.item.installedByParcel)
                    text: qsTr("Uninstall")
                    variant: "outline"
                    role: "danger"
                    iconName: "trash"
                    enabled: !backend.busy
                    onClicked: pane.uninstallRequested(pane.item)
                }
            }
        }
    }
}
