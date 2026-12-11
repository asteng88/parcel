import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: Qt.rgba(0.03, 0.03, 0.05, 0.84)

    signal dismissed()

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 500)
        implicitHeight: sheetCol.implicitHeight + 40
        radius: theme.radius
        color: "#16161c"
        border.color: "#2c2c38"
        border.width: 1

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: sheetCol
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("Keyboard Shortcuts")
                    color: "#f4f4f8"
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                Label {
                    text: "Esc"
                    color: "#808092"
                    font.pixelSize: 12
                    font.family: "monospace"
                }
            }

            Repeater {
                model: [
                    { key: "1..5", desc: qsTr("Switch between Installed, Discover, Downloads, Utilities & Firmware") },
                    { key: "/  Ctrl+F", desc: qsTr("Search Fedora Repos, COPR, Flathub, GitHub, Web & Downloads") },
                    { key: "Space", desc: qsTr("Install, scan page, update selected app, or check updates") },
                    { key: "U", desc: qsTr("Check all Parcel apps for updates") },
                    { key: "Shift+U", desc: qsTr("Update selected outdated apps") },
                    { key: "D", desc: qsTr("Discover existing AppImages, local installs & Flatpaks") },
                    { key: "X", desc: qsTr("Uninstall selected app") },
                    { key: "J / K", desc: qsTr("Move selection down or up") },
                    { key: "L", desc: qsTr("Toggle Activity Log") },
                    { key: "O  Ctrl+,", desc: qsTr("Toggle Parcel Appearance, DNF & Update Options") },
                    { key: "?", desc: qsTr("Toggle this shortcut guide") },
                    { key: "Q", desc: qsTr("Quit Parcel") }
                ]

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        implicitWidth: Math.max(76, keyLbl.implicitWidth + 16)
                        implicitHeight: 24
                        radius: Math.min(4, theme.radius)
                        color: theme.surfaceAlt
                        border.color: theme.border
                        border.width: 1
                        Label {
                            id: keyLbl
                            anchors.centerIn: parent
                            text: modelData.key
                            color: theme.accent
                            font.pixelSize: 11
                            font.family: "monospace"
                            font.weight: Font.Bold
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: modelData.desc
                        color: theme.text
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
