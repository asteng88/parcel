import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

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
        anchors.margins: 18
        spacing: 12

        // Sub-navigation header
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: [
                    { idx: 0, label: qsTr("Repositories & COPR") },
                    { idx: 1, label: qsTr("DNF History") },
                    { idx: 2, label: qsTr("Config Diffs (%1)").arg(backend.rpmConfigDiffs.length) },
                    { idx: 3, label: qsTr("Maintenance & Repair") }
                ]
                delegate: Rectangle {
                    required property var modelData
                    implicitWidth: subLbl.implicitWidth + 22
                    implicitHeight: 32
                    radius: Math.min(6, theme.radius)
                    color: root.subTab === modelData.idx ? theme.accent : theme.card
                    border.color: root.subTab === modelData.idx ? theme.accent : theme.border
                    border.width: 1
                    Label {
                        id: subLbl
                        anchors.centerIn: parent
                        text: modelData.label
                        color: root.subTab === modelData.idx ? theme.accentForeground : theme.text
                        font.pixelSize: 12
                        font.weight: root.subTab === modelData.idx ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.subTab = modelData.idx
                            if (modelData.idx === 0 && backend.repositories.length === 0) backend.refreshRepositories()
                            else if (modelData.idx === 1 && backend.dnfHistory.length === 0) backend.refreshDnfHistory()
                            else if (modelData.idx === 2 && backend.rpmConfigDiffs.length === 0) backend.refreshRpmConfigDiffs()
                            else if (modelData.idx === 3 && Object.keys(backend.maintenanceInfo).length === 0) backend.refreshMaintenanceInfo()
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Label {
                text: qsTr("Fedora %1 · %2").arg(backend.fedoraVersion).arg(backend.maintenanceInfo.dnfBinary || "dnf5")
                color: theme.textMuted
                font.pixelSize: 11
                font.family: "monospace"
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

                TextField {
                    id: repoSearchField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Filter repositories…")
                    color: theme.text
                    onTextChanged: root.repoFilter = text.trim().toLowerCase()
                }

                TextField {
                    id: coprInput
                    Layout.preferredWidth: 220
                    placeholderText: qsTr("Add COPR (owner/project)")
                    color: theme.text
                }

                Button {
                    text: qsTr("Enable COPR")
                    enabled: !backend.busy && coprInput.text.indexOf("/") > 0
                    onClicked: {
                        backend.enableCoprRepo(coprInput.text)
                        coprInput.text = ""
                    }
                }

                Button {
                    text: qsTr("RPM Fusion")
                    enabled: !backend.busy
                    onClicked: backend.installRpmFusion(true, true)
                }

                Button {
                    text: qsTr("Refresh")
                    onClicked: backend.refreshRepositories()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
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
                    height: 52
                    radius: Math.min(6, theme.radius)
                    color: theme.card
                    border.color: theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                spacing: 6
                                Label {
                                    text: modelData.id
                                    color: theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    font.family: "monospace"
                                }
                                Rectangle {
                                    visible: modelData.isCopr || modelData.isRpmFusion
                                    implicitWidth: tagLbl.implicitWidth + 10
                                    implicitHeight: 18
                                    radius: Math.min(4, theme.radius)
                                    color: theme.surfaceAlt
                                    Label {
                                        id: tagLbl
                                        anchors.centerIn: parent
                                        text: modelData.isCopr ? "COPR" : "RPM FUSION"
                                        color: theme.accent
                                        font.pixelSize: 9
                                        font.weight: Font.Bold
                                    }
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

                        Label {
                            text: modelData.enabled ? qsTr("Enabled") : qsTr("Disabled")
                            color: modelData.enabled ? theme.success : theme.textFaint
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }

                        Button {
                            text: modelData.enabled ? qsTr("Disable") : qsTr("Enable")
                            enabled: !backend.busy
                            onClicked: backend.setRepositoryEnabled(modelData.id, !modelData.enabled)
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
                    wrapMode: Text.Wrap
                }
                Button {
                    text: qsTr("Refresh")
                    onClicked: backend.refreshDnfHistory()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                model: backend.dnfHistory
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width - 8
                    height: 58
                    radius: Math.min(6, theme.radius)
                    color: theme.card
                    border.color: theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12

                        Label {
                            text: "#" + modelData.id
                            color: theme.accent
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            font.family: "monospace"
                            Layout.preferredWidth: 44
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

                        Button {
                            text: qsTr("Undo")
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
            spacing: 12

            ColumnLayout {
                Layout.preferredWidth: 320
                Layout.fillHeight: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Config files in /etc")
                        color: theme.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Button {
                        text: qsTr("Scan")
                        onClicked: backend.refreshRpmConfigDiffs()
                    }
                }

                Label {
                    visible: backend.rpmConfigDiffs.length === 0
                    Layout.fillWidth: true
                    text: qsTr("No .rpmnew or .rpmsave config files detected under /etc. Your configuration files are clean.")
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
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
                        width: ListView.view.width
                        height: 54
                        radius: Math.min(6, theme.radius)
                        color: root.selectedDiffIndex === index ? theme.surfaceAlt : theme.card
                        border.color: root.selectedDiffIndex === index ? theme.accent : theme.border
                        border.width: 1
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: modelData.configPath
                                color: theme.text
                                font.pixelSize: 12
                                font.family: "monospace"
                                elide: Text.ElideMiddle
                            }
                            Label {
                                text: "." + modelData.kind
                                color: theme.warning
                                font.pixelSize: 10
                                font.weight: Font.Bold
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

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Math.min(6, theme.radius)
                color: theme.surface
                border.color: theme.border
                border.width: 1

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 12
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
                spacing: 10

                // Summary row
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: sumRow.implicitHeight + 24
                    radius: Math.min(6, theme.radius)
                    color: theme.card
                    border.color: theme.border
                    border.width: 1
                    RowLayout {
                        id: sumRow
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("Unneeded Packages"); color: theme.textMuted; font.pixelSize: 11 }
                            Label { text: String(backend.maintenanceInfo.orphanCount || 0); color: theme.text; font.pixelSize: 18; font.weight: Font.Bold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("DNF Cache"); color: theme.textMuted; font.pixelSize: 11 }
                            Label { text: backend.maintenanceInfo.dnfCacheLabel || "0 B"; color: theme.text; font.pixelSize: 18; font.weight: Font.Bold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("Stale Locks"); color: theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: String(backend.maintenanceInfo.staleLockCount || 0)
                                color: (backend.maintenanceInfo.staleLockCount || 0) > 0 ? theme.danger : theme.success
                                font.pixelSize: 18; font.weight: Font.Bold
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("Duplicate Launchers"); color: theme.textMuted; font.pixelSize: 11 }
                            Label { text: String(backend.duplicateMenuCount); color: backend.duplicateMenuCount > 0 ? theme.warning : theme.success; font.pixelSize: 18; font.weight: Font.Bold }
                        }
                    }
                }

                // Action cards
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 10

                    component MaintCard: Rectangle {
                        property string title: ""
                        property string subtitle: ""
                        property string actionText: ""
                        property bool actionEnabled: true
                        signal triggered()
                        Layout.fillWidth: true
                        implicitHeight: mcCol.implicitHeight + 24
                        radius: Math.min(6, theme.radius)
                        color: theme.card
                        border.color: theme.border
                        border.width: 1
                        ColumnLayout {
                            id: mcCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Label { text: title; color: theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                            Label { Layout.fillWidth: true; text: subtitle; color: theme.textMuted; font.pixelSize: 11; wrapMode: Text.Wrap }
                            Button {
                                text: actionText
                                enabled: !backend.busy && actionEnabled
                                onClicked: triggered()
                            }
                        }
                    }

                    MaintCard {
                        title: qsTr("Remove Unneeded Packages")
                        subtitle: qsTr("Runs 'dnf autoremove -y' to clear orphaned library dependencies.")
                        actionText: qsTr("Run dnf autoremove")
                        onTriggered: backend.removeOrphanPackages()
                    }

                    MaintCard {
                        title: qsTr("Clean DNF Package Cache")
                        subtitle: qsTr("Frees cached RPM downloads in /var/cache/libdnf5 and /var/cache/dnf.")
                        actionText: qsTr("Clean DNF Cache")
                        onTriggered: backend.cleanPackageCaches()
                    }

                    MaintCard {
                        title: qsTr("Clean Unused Flatpak Runtimes")
                        subtitle: qsTr("Removes unreferenced Flatpak runtimes and extensions.")
                        actionText: qsTr("Clean Flatpaks")
                        actionEnabled: backend.flatpakAvailable
                        onTriggered: backend.cleanFlatpakUnused()
                    }

                    MaintCard {
                        title: qsTr("Rebuild RPM Database")
                        subtitle: qsTr("Runs 'rpm --rebuilddb' if the RPM database was interrupted or corrupted.")
                        actionText: qsTr("Rebuild RPM DB")
                        onTriggered: backend.repairRpmDb()
                    }

                    MaintCard {
                        title: qsTr("Clear Stale DNF Locks")
                        subtitle: qsTr("Removes orphaned PID lock files left behind after a crash (never kills active DNF runs).")
                        actionText: qsTr("Check & Clear Locks")
                        onTriggered: backend.clearStaleDnfLocks()
                    }

                    MaintCard {
                        title: qsTr("Launcher Hygiene")
                        subtitle: qsTr("Inspect and remove duplicate or broken .desktop entries in ~/.local/share/applications.")
                        actionText: qsTr("Clean Duplicates (%1)").arg(backend.duplicateMenuCount)
                        onTriggered: root.openDuplicateCleanerRequested()
                    }
                }
            }
        }
    }
}
