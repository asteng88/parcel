import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Item {
    id: root

    property int subTab: 0 // 0 = Repositories, 1 = DNF History, 2 = Config Diffs, 3 = Maintenance
    property string repoFilter: ""
    property int selectedDiffIndex: 0

    signal openDuplicateCleanerRequested()

    onVisibleChanged: {
        if (visible) {
            if (root.subTab === 0 && backend.repositories.length === 0)
                backend.refreshRepositories()
            else if (root.subTab === 1 && backend.dnfHistory.length === 0)
                backend.refreshDnfHistory()
            else if (root.subTab === 2 && backend.rpmConfigDiffs.length === 0)
                backend.refreshRpmConfigDiffs()
            else if (root.subTab === 3)
                backend.refreshMaintenanceInfo()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Sub-navigation header using ModernRust SegmentedPill
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            SegmentedPill {
                compact: true
                currentIndex: root.subTab
                items: [
                    { label: qsTr("Repositories & COPR"), icon: "layers" },
                    { label: qsTr("DNF History"), icon: "rotate_ccw" },
                    { label: qsTr("Config Diffs"), icon: "file_code", badge: backend.rpmConfigDiffs.length },
                    { label: qsTr("Maintenance"), icon: "wrench" }
                ]
                onActivated: function(idx) {
                    root.subTab = idx
                    if (idx === 0 && backend.repositories.length === 0) backend.refreshRepositories()
                    else if (idx === 1 && backend.dnfHistory.length === 0) backend.refreshDnfHistory()
                    else if (idx === 2 && backend.rpmConfigDiffs.length === 0) backend.refreshRpmConfigDiffs()
                    else if (idx === 3 && Object.keys(backend.maintenanceInfo).length === 0) backend.refreshMaintenanceInfo()
                }
            }

            Item { Layout.fillWidth: true }

            ModernBadge {
                text: qsTr("Fedora %1 · %2").arg(backend.fedoraVersion).arg(backend.maintenanceInfo.dnfBinary || "dnf5")
                role: "primary"
                iconName: "shield"
            }
        }

        // 0: Repositories, COPR & RPM Fusion
        ColumnLayout {
            visible: root.subTab === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    radius: theme.radiusMd
                    color: theme.inputBg
                    border.width: repoSearchField.activeFocus ? 2 : 1
                    border.color: repoSearchField.activeFocus ? theme.accent : theme.inputBorder

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 6

                        ModernIcon {
                            name: "search"
                            size: 14
                            color: theme.textMuted
                        }

                        TextField {
                            id: repoSearchField
                            Layout.fillWidth: true
                            placeholderText: qsTr("Filter Fedora repositories…")
                            color: theme.text
                            placeholderTextColor: theme.textFaint
                            font.pixelSize: 13
                            background: null
                            onTextChanged: root.repoFilter = text.trim().toLowerCase()
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 220
                    Layout.preferredHeight: 36
                    radius: theme.radiusMd
                    color: theme.inputBg
                    border.width: coprInput.activeFocus ? 2 : 1
                    border.color: coprInput.activeFocus ? theme.accent : theme.inputBorder

                    TextField {
                        id: coprInput
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        placeholderText: qsTr("Add COPR (owner/project)")
                        color: theme.text
                        placeholderTextColor: theme.textFaint
                        font.pixelSize: 13
                        background: null
                    }
                }

                ModernButton {
                    text: qsTr("Enable COPR")
                    variant: "filled"
                    role: "primary"
                    iconName: "check"
                    enabled: !backend.busy && coprInput.text.indexOf("/") > 0
                    onClicked: {
                        backend.enableCoprRepo(coprInput.text)
                        coprInput.text = ""
                    }
                }

                ModernButton {
                    text: qsTr("RPM Fusion")
                    variant: "outline"
                    iconName: "sparkles"
                    enabled: !backend.busy
                    onClicked: backend.installRpmFusion(true, true)
                }

                ModernButton {
                    text: qsTr("Refresh")
                    variant: "outline"
                    iconName: "refresh"
                    onClicked: backend.refreshRepositories()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                model: {
                    const all = backend.repositories
                    if (!root.repoFilter) return all
                    return all.filter(r =>
                        (r.id || "").toLowerCase().indexOf(root.repoFilter) >= 0 ||
                        (r.name || "").toLowerCase().indexOf(root.repoFilter) >= 0)
                }
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width - 8
                    height: 58
                    radius: theme.radiusLg
                    color: theme.surface
                    border.color: theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            RowLayout {
                                spacing: 8
                                Label {
                                    text: modelData.id
                                    color: theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    font.family: "monospace"
                                }
                                ModernBadge {
                                    visible: modelData.isCopr || modelData.isRpmFusion
                                    text: modelData.isCopr ? "COPR" : "RPM FUSION"
                                    role: "primary"
                                    compact: true
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: theme.textMuted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }

                        ModernBadge {
                            text: modelData.enabled ? qsTr("Enabled") : qsTr("Disabled")
                            role: modelData.enabled ? "success" : "neutral"
                            compact: true
                        }

                        FluentSwitch {
                            checked: Boolean(modelData.enabled)
                            enabled: !backend.busy
                            onToggled: function(nextVal) {
                                backend.setRepositoryEnabled(modelData.id, nextVal)
                            }
                        }
                    }
                }
            }
        }

        // 1: DNF Transaction History & Undo
        ColumnLayout {
            visible: root.subTab === 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Recent DNF transactions — undo any transaction cleanly if an update causes a regression.")
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                ModernButton {
                    text: qsTr("Refresh")
                    variant: "outline"
                    iconName: "refresh"
                    onClicked: backend.refreshDnfHistory()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                model: backend.dnfHistory
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width - 8
                    height: 62
                    radius: theme.radiusLg
                    color: theme.surface
                    border.color: theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        ModernBadge {
                            text: "#" + modelData.id
                            role: "primary"
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: modelData.commandLine || modelData.actions
                                color: theme.text
                                font.pixelSize: 12
                                font.family: "monospace"
                                elide: Text.ElideRight
                            }
                            Label {
                                text: qsTr("%1 · %2 · %3 package(s) altered")
                                      .arg(modelData.dateTime || "")
                                      .arg(modelData.actions || "")
                                      .arg(modelData.alteredCount || 0)
                                color: theme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        ModernButton {
                            text: qsTr("Undo")
                            variant: "outline"
                            role: "warning"
                            iconName: "undo"
                            compact: true
                            enabled: !backend.busy && modelData.id > 1
                            onClicked: backend.undoDnfTransaction(modelData.id)
                        }
                    }
                }
            }
        }

        // 2: Config Diffs (.rpmnew / .rpmsave)
        RowLayout {
            visible: root.subTab === 2
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            ColumnLayout {
                Layout.preferredWidth: 320
                Layout.fillHeight: true
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Config files in /etc")
                        color: theme.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    ModernButton {
                        text: qsTr("Scan")
                        variant: "outline"
                        iconName: "refresh"
                        compact: true
                        onClicked: backend.refreshRpmConfigDiffs()
                    }
                }

                SectionCard {
                    visible: backend.rpmConfigDiffs.length === 0
                    Layout.fillWidth: true

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ModernIcon { name: "circle_check"; size: 16; color: theme.success }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("No .rpmnew or .rpmsave files detected under /etc.")
                            color: theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    model: backend.rpmConfigDiffs
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        readonly property bool isSel: root.selectedDiffIndex === index
                        width: ListView.view.width
                        height: 56
                        radius: theme.radiusMd
                        color: isSel ? theme.cardSelected : theme.surface
                        border.color: isSel ? theme.accent : theme.border
                        border.width: isSel ? 1.5 : 1

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 4
                            Label {
                                Layout.fillWidth: true
                                text: modelData.configPath
                                color: theme.text
                                font.pixelSize: 12
                                font.family: "monospace"
                                elide: Text.ElideMiddle
                            }
                            ModernBadge {
                                text: "." + modelData.kind
                                role: "warning"
                                compact: true
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectedDiffIndex = index
                        }
                    }
                }
            }

            SectionCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: qsTr("Unified Diff")
                iconName: "file_code"

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: diffArea.implicitWidth
                    contentHeight: diffArea.implicitHeight
                    clip: true
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

                    TextEdit {
                        id: diffArea
                        readOnly: true
                        selectByMouse: true
                        font.family: "monospace"
                        font.pixelSize: 12
                        color: theme.text
                        text: {
                            if (backend.rpmConfigDiffs.length === 0)
                                return qsTr("Select a .rpmnew or .rpmsave file on the left to inspect its unified diff.")
                            const idx = Math.max(0, Math.min(root.selectedDiffIndex, backend.rpmConfigDiffs.length - 1))
                            return backend.rpmConfigDiffs[idx].diffText || ""
                        }
                    }
                }
            }
        }

        // 3: Maintenance & Repair Toolbox
        Flickable {
            visible: root.subTab === 3
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: maintCol.implicitHeight
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: maintCol
                width: parent.width - 8
                spacing: 14

                // Health Metrics Row
                SectionCard {
                    Layout.fillWidth: true
                    title: qsTr("Fedora System Health")
                    iconName: "hard_drive"

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: qsTr("Unneeded Packages"); color: theme.textMuted; font.pixelSize: 11 }
                            Label { text: String(backend.maintenanceInfo.orphanCount || 0); color: theme.text; font.pixelSize: 20; font.weight: Font.Bold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: qsTr("DNF Cache"); color: theme.textMuted; font.pixelSize: 11 }
                            Label { text: backend.maintenanceInfo.dnfCacheLabel || "0 B"; color: theme.text; font.pixelSize: 20; font.weight: Font.Bold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: qsTr("Stale Locks"); color: theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: String(backend.maintenanceInfo.staleLockCount || 0)
                                color: (backend.maintenanceInfo.staleLockCount || 0) > 0 ? theme.danger : theme.success
                                font.pixelSize: 20; font.weight: Font.Bold
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: qsTr("Duplicate Launchers"); color: theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: String(backend.duplicateMenuCount)
                                color: backend.duplicateMenuCount > 0 ? theme.warning : theme.success
                                font.pixelSize: 20; font.weight: Font.Bold
                            }
                        }
                    }
                }

                // Action Cards Grid
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 12

                    component MaintCard: SectionCard {
                        property string cardDesc: ""
                        property string actionText: ""
                        property string actionIcon: "wrench"
                        property bool actionEnabled: true
                        signal triggered()

                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            text: cardDesc
                            color: theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }

                        ModernButton {
                            text: actionText
                            variant: "outline"
                            iconName: actionIcon
                            enabled: !backend.busy && actionEnabled
                            onClicked: triggered()
                        }
                    }

                    MaintCard {
                        title: qsTr("Remove Unneeded Packages")
                        iconName: "trash"
                        cardDesc: qsTr("Runs 'dnf autoremove -y' to clear orphaned library dependencies.")
                        actionText: qsTr("Run dnf autoremove")
                        actionIcon: "trash"
                        onTriggered: backend.removeOrphanPackages()
                    }

                    MaintCard {
                        title: qsTr("Clean DNF Package Cache")
                        iconName: "hard_drive"
                        cardDesc: qsTr("Frees cached RPM downloads in /var/cache/libdnf5 and /var/cache/dnf.")
                        actionText: qsTr("Clean DNF Cache")
                        actionIcon: "trash"
                        onTriggered: backend.cleanPackageCaches()
                    }

                    MaintCard {
                        title: qsTr("Clean Unused Flatpak Runtimes")
                        iconName: "layers"
                        cardDesc: qsTr("Removes unreferenced Flatpak runtimes and extensions.")
                        actionText: qsTr("Clean Flatpaks")
                        actionIcon: "trash"
                        actionEnabled: backend.flatpakAvailable
                        onTriggered: backend.cleanFlatpakUnused()
                    }

                    MaintCard {
                        title: qsTr("Rebuild RPM Database")
                        iconName: "shield"
                        cardDesc: qsTr("Runs 'rpm --rebuilddb' if the RPM database was interrupted or corrupted.")
                        actionText: qsTr("Rebuild RPM DB")
                        actionIcon: "wrench"
                        onTriggered: backend.repairRpmDb()
                    }

                    MaintCard {
                        title: qsTr("Clear Stale DNF Locks")
                        iconName: "lock"
                        cardDesc: qsTr("Removes orphaned PID lock files left behind after a crash (never kills active DNF runs).")
                        actionText: qsTr("Check & Clear Locks")
                        actionIcon: "shield"
                        onTriggered: backend.clearStaleDnfLocks()
                    }

                    MaintCard {
                        title: qsTr("Launcher Hygiene")
                        iconName: "sparkles"
                        cardDesc: qsTr("Inspect and remove duplicate or broken .desktop entries in ~/.local/share/applications.")
                        actionText: qsTr("Clean Duplicates (%1)").arg(backend.duplicateMenuCount)
                        actionIcon: "layers"
                        onTriggered: root.openDuplicateCleanerRequested()
                    }
                }
            }
        }
    }
}
