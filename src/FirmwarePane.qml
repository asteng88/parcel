import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Item {
    id: root

    onVisibleChanged: {
        if (visible && backend.firmwareDevices.length === 0)
            backend.refreshFirmware()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: qsTr("Device Firmware (LVFS / fwupd)")
                    color: theme.text
                    font.pixelSize: 17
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

            ModernButton {
                text: qsTr("Refresh LVFS")
                variant: "outline"
                iconName: "refresh"
                enabled: !backend.busy && backend.fwupdAvailable
                onClicked: backend.refreshFirmwareMetadata()
            }

            ModernButton {
                text: qsTr("Scan Devices")
                variant: "outline"
                iconName: "cpu"
                enabled: !backend.busy
                onClicked: backend.refreshFirmware()
            }

            ModernButton {
                text: qsTr("Update All (%1)").arg(backend.firmwareUpdateCount)
                variant: backend.firmwareUpdateCount > 0 ? "filled" : "outline"
                role: backend.firmwareUpdateCount > 0 ? "primary" : "secondary"
                iconName: "download"
                enabled: !backend.busy && backend.fwupdAvailable && backend.firmwareUpdateCount > 0
                onClicked: backend.updateFirmware("")
            }
        }

        SectionCard {
            visible: !backend.fwupdAvailable || backend.firmwareError.length > 0
            Layout.fillWidth: true
            title: !backend.fwupdAvailable ? qsTr("fwupd is not installed") : qsTr("Firmware status")
            iconName: "warning"
            badgeRole: "warning"
            border.color: theme.warningBorder

            Label {
                Layout.fillWidth: true
                text: backend.firmwareError.length > 0
                      ? backend.firmwareError
                      : qsTr("Install the optional 'fwupd' package from Fedora repos to update UEFI/BIOS and peripheral firmware directly from Parcel.")
                color: theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 10
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            model: backend.firmwareDevices

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width - 8
                implicitHeight: devRow.implicitHeight + 24
                radius: theme.radiusLg
                color: theme.surface
                border.color: modelData.updateAvailable ? theme.accentBorder : theme.border
                border.width: modelData.updateAvailable ? 1.5 : 1

                RowLayout {
                    id: devRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        radius: theme.radiusMd
                        color: modelData.updateAvailable ? theme.accentBg : theme.surfaceAlt

                        ModernIcon {
                            anchors.centerIn: parent
                            name: "cpu"
                            size: 18
                            color: modelData.updateAvailable ? theme.accent : theme.textMuted
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        RowLayout {
                            spacing: 8
                            Label {
                                text: modelData.name
                                color: theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            ModernBadge {
                                visible: Boolean(modelData.vendor)
                                text: modelData.vendor || ""
                                role: "neutral"
                                compact: true
                            }
                            ModernBadge {
                                visible: modelData.updateAvailable
                                text: qsTr("Update: %1").arg(modelData.latestVersion)
                                role: "primary"
                                compact: true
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

                    ModernButton {
                        visible: modelData.updateAvailable
                        text: qsTr("Update")
                        variant: "filled"
                        role: "primary"
                        iconName: "arrow_down"
                        enabled: !backend.busy
                        onClicked: backend.updateFirmware(modelData.deviceId)
                    }
                }
            }
        }
    }
}
