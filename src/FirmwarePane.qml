import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    onVisibleChanged: {
        if (visible && backend.firmwareDevices.length === 0)
            backend.refreshFirmware()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: qsTr("Device Firmware (LVFS / fwupd)")
                    color: theme.text
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Label {
                    text: backend.fwupdAvailable
                          ? qsTr("%1 device(s) detected · %2 update(s) available")
                                .arg(backend.firmwareDevices.length)
                                .arg(backend.firmwareUpdateCount)
                          : qsTr("Optional firmware updates via fwupd (UEFI/BIOS, docks, NVMe, peripherals)")
                    color: theme.textMuted
                    font.pixelSize: 12
                }
            }

            Button {
                text: qsTr("Refresh LVFS")
                enabled: !backend.busy && backend.fwupdAvailable
                onClicked: backend.refreshFirmwareMetadata()
            }

            Button {
                text: qsTr("Scan Devices")
                enabled: !backend.busy
                onClicked: backend.refreshFirmware()
            }

            Button {
                text: qsTr("Update All (%1)").arg(backend.firmwareUpdateCount)
                highlighted: backend.firmwareUpdateCount > 0
                enabled: !backend.busy && backend.fwupdAvailable && backend.firmwareUpdateCount > 0
                onClicked: backend.updateFirmware("")
            }
        }

        // Graceful notice when fwupd is not installed (just like Shelly's optional fwupd support)
        Rectangle {
            visible: !backend.fwupdAvailable || backend.firmwareError.length > 0
            Layout.fillWidth: true
            implicitHeight: errCol.implicitHeight + 24
            radius: Math.min(6, theme.radius)
            color: theme.card
            border.color: theme.warning
            border.width: 1

            ColumnLayout {
                id: errCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6
                Label {
                    Layout.fillWidth: true
                    text: !backend.fwupdAvailable
                          ? qsTr("fwupd is not installed")
                          : qsTr("Firmware status")
                    color: theme.warning
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: backend.firmwareError.length > 0
                          ? backend.firmwareError
                          : qsTr("Install the optional 'fwupd' package from Fedora repos to update UEFI/BIOS and peripheral firmware directly from Parcel.")
                    color: theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 8
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            model: backend.firmwareDevices

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width - 8
                implicitHeight: devRow.implicitHeight + 22
                radius: Math.min(6, theme.radius)
                color: theme.card
                border.color: modelData.updateAvailable ? theme.accent : theme.border
                border.width: 1

                RowLayout {
                    id: devRow
                    anchors.fill: parent
                    anchors.margins: 11
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            spacing: 8
                            Label {
                                text: modelData.name
                                color: theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Rectangle {
                                visible: Boolean(modelData.vendor)
                                implicitWidth: venLbl.implicitWidth + 10
                                implicitHeight: 18
                                radius: Math.min(4, theme.radius)
                                color: theme.surfaceAlt
                                Label {
                                    id: venLbl
                                    anchors.centerIn: parent
                                    text: modelData.vendor
                                    color: theme.textMuted
                                    font.pixelSize: 10
                                }
                            }
                            Rectangle {
                                visible: modelData.updateAvailable
                                implicitWidth: updLbl.implicitWidth + 10
                                implicitHeight: 18
                                radius: Math.min(4, theme.radius)
                                color: theme.accent
                                Label {
                                    id: updLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Update: %1").arg(modelData.latestVersion)
                                    color: theme.accentForeground
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Current version: %1 · Plugin: %2")
                                  .arg(modelData.currentVersion || qsTr("unknown"))
                                  .arg(modelData.plugin || qsTr("generic"))
                            color: theme.textMuted
                            font.pixelSize: 11
                            font.family: "monospace"
                        }

                        Label {
                            visible: Boolean(modelData.summary || modelData.updateDescription)
                            Layout.fillWidth: true
                            text: modelData.updateDescription || modelData.summary
                            color: theme.textFaint
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }

                    Button {
                        visible: modelData.updateAvailable
                        text: qsTr("Update")
                        highlighted: true
                        enabled: !backend.busy
                        onClicked: backend.updateFirmware(modelData.deviceId)
                    }
                }
            }
        }
    }
}
