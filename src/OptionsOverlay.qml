import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: Qt.rgba(0.03, 0.03, 0.05, 0.80)

    signal dismissed()

    onVisibleChanged: {
        if (visible && Object.keys(backend.maintenanceInfo).length === 0)
            backend.refreshMaintenanceInfo()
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

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 660)
        height: Math.min(parent.height - 48, sheetCol.implicitHeight + 40)
        radius: theme.radius
        color: theme.surface
        border.color: theme.border
        border.width: 1

        MouseArea { anchors.fill: parent }

        Flickable {
            anchors.fill: parent
            anchors.margins: 20
            contentWidth: width
            contentHeight: sheetCol.implicitHeight
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: sheetCol
                width: parent.width - 6
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Label {
                            text: qsTr("Parcel Appearance, DNF & Upgrade Options")
                            color: theme.text
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Live Fedora themes, corner rounding, combined upgrade exclusions, notifications, and DNF5/DNF flags.")
                            color: theme.textMuted
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }
                    Label {
                        Layout.alignment: Qt.AlignTop
                        text: "Esc"
                        color: theme.textFaint
                        font.pixelSize: 12
                        font.family: "monospace"
                    }
                }

                // Appearance & Theme (Shelly-inspired live palette & corner radius selector)
                Label {
                    text: qsTr("Appearance & Theme")
                    color: theme.textMuted
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: themeBox.implicitHeight + 20
                    radius: Math.min(6, theme.radius)
                    color: theme.card
                    border.color: theme.border
                    border.width: 1

                    ColumnLayout {
                        id: themeBox
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: theme.availablePresets
                                delegate: Rectangle {
                                    required property string modelData
                                    implicitWidth: presetLbl.implicitWidth + 18
                                    implicitHeight: 28
                                    radius: Math.min(5, theme.radius)
                                    color: theme.preset === modelData ? theme.accent : theme.surfaceAlt
                                    border.color: theme.preset === modelData ? theme.accent : theme.border
                                    border.width: 1

                                    Label {
                                        id: presetLbl
                                        anchors.centerIn: parent
                                        text: theme.presetDisplayName(modelData)
                                        color: theme.preset === modelData ? theme.accentForeground : theme.text
                                        font.pixelSize: 11
                                        font.weight: theme.preset === modelData ? Font.Bold : Font.Normal
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: theme.setPreset(modelData)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                text: qsTr("Corner Radius")
                                color: theme.textMuted
                                font.pixelSize: 12
                            }
                            Repeater {
                                model: [0, 4, 6, 10]
                                delegate: Rectangle {
                                    required property int modelData
                                    implicitWidth: 44
                                    implicitHeight: 26
                                    radius: Math.min(4, modelData)
                                    color: theme.radius === modelData ? theme.accent : theme.surfaceAlt
                                    border.color: theme.radius === modelData ? theme.accent : theme.border
                                    border.width: 1
                                    Label {
                                        anchors.centerIn: parent
                                        text: modelData === 0 ? qsTr("Sharp") : (modelData + "px")
                                        color: theme.radius === modelData ? theme.accentForeground : theme.text
                                        font.pixelSize: 11
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: theme.setRadius(modelData)
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }

                component OptionRow: Rectangle {
                    id: optRow
                    property string label: ""
                    property string flagText: ""
                    property bool checked: false
                    signal toggled(bool nextValue)

                    Layout.fillWidth: true
                    implicitHeight: rowLayout.implicitHeight + 14
                    radius: Math.min(6, theme.radius)
                    color: rowMouse.containsMouse ? theme.surfaceAlt : theme.card
                    border.color: theme.border
                    border.width: 1

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: optRow.toggled(!optRow.checked)
                    }

                    RowLayout {
                        id: rowLayout
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        anchors.topMargin: 7
                        anchors.bottomMargin: 7
                        spacing: 10

                        Rectangle {
                            implicitWidth: 18
                            implicitHeight: 18
                            radius: Math.min(4, theme.radius)
                            color: optRow.checked ? theme.accent : theme.surface
                            border.color: optRow.checked ? theme.accent : theme.border
                            border.width: 1.5
                            Label {
                                anchors.centerIn: parent
                                visible: optRow.checked
                                text: "✓"
                                color: theme.accentForeground
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: optRow.label
                            color: theme.text
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            visible: optRow.flagText.length > 0
                            implicitWidth: flagLbl.implicitWidth + 12
                            implicitHeight: 22
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            border.color: theme.border
                            border.width: 1
                            Label {
                                id: flagLbl
                                anchors.centerIn: parent
                                text: optRow.flagText
                                color: theme.textMuted
                                font.pixelSize: 11
                                font.family: "monospace"
                            }
                        }
                    }
                }

                Label {
                    text: qsTr("Updates & Notifications")
                    color: theme.textMuted
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                OptionRow {
                    label: qsTr("Check for updates on startup")
                    flagText: "auto"
                    checked: backend.autoCheckUpdates
                    onToggled: function(v) { backend.setAutoCheckUpdates(v) }
                }

                OptionRow {
                    label: qsTr("Desktop toast notifications")
                    flagText: "notify-send"
                    checked: backend.desktopNotifications
                    onToggled: function(v) { backend.setDesktopNotifications(v) }
                }

                OptionRow {
                    label: qsTr("Add installed apps to launcher by default")
                    flagText: ".desktop"
                    checked: backend.defaultAddToMenu
                    onToggled: function(v) { backend.setDefaultAddToMenu(v) }
                }

                OptionRow {
                    label: qsTr("Skip Flatpak during combined updates")
                    flagText: "--no-flatpak"
                    checked: backend.skipFlatpakUpdates
                    onToggled: function(v) { backend.setSkipFlatpakUpdates(v) }
                }

                OptionRow {
                    label: qsTr("Skip AppImage during combined updates")
                    flagText: "--no-appimage"
                    checked: backend.skipAppImageUpdates
                    onToggled: function(v) { backend.setSkipAppImageUpdates(v) }
                }

                Label {
                    text: qsTr("DNF Transaction Flags")
                    color: theme.textMuted
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }

                OptionRow {
                    label: qsTr("Prefer newest available package version")
                    flagText: "--best"
                    checked: backend.dnfBestAvailable
                    onToggled: function(v) { backend.setDnfBestAvailable(v) }
                }

                OptionRow {
                    label: qsTr("Skip packages with broken dependencies")
                    flagText: "--skip-broken"
                    checked: backend.dnfSkipBroken
                    onToggled: function(v) { backend.setDnfSkipBroken(v) }
                }

                OptionRow {
                    label: qsTr("Plain-text command log")
                    flagText: "color=never"
                    checked: backend.plainTextLog
                    onToggled: function(v) { backend.setPlainTextLog(v) }
                }

                // Live DNF preview
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cmdLbl.implicitHeight + 16
                    radius: Math.min(6, theme.radius)
                    color: theme.bg
                    border.color: theme.border
                    border.width: 1
                    Label {
                        id: cmdLbl
                        anchors.fill: parent
                        anchors.margins: 8
                        text: "$ " + overlay.previewDnfCommand()
                        color: theme.accent
                        font.pixelSize: 11
                        font.family: "monospace"
                        wrapMode: Text.WrapAnywhere
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Button {
                        text: qsTr("Reset Defaults")
                        onClicked: {
                            backend.resetAurOptions()
                            theme.setPreset("system")
                            theme.setRadius(6)
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        text: qsTr("Done")
                        highlighted: true
                        onClicked: overlay.dismissed()
                    }
                }
            }
        }
    }
}
