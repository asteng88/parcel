import QtQuick
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: theme.scrim

    signal dismissed()

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 540)
        height: sheetCol.implicitHeight + theme.space(36)
        radius: theme.radius
        color: theme.background
        border.color: theme.popupBorder
        border.width: Math.max(1, theme.normalBorderWidth)

        MouseArea { anchors.fill: parent }

        Column {
            id: sheetCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: theme.space(18)
            spacing: theme.space(10)

            Item {
                width: parent.width
                height: Math.max(titleLbl.implicitHeight, escCap.implicitHeight)

                Text {
                    id: titleLbl
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: qsTr("Keyboard Shortcuts")
                    color: theme.foreground
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontHeading
                    font.bold: true
                }

                OmKeycap {
                    id: escCap
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    keyText: "Esc"
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: theme.track
            }

            Repeater {
                model: [
                    { key: "1 / 2 / 3", desc: qsTr("Switch between Installed, Discover, and Downloads") },
                    { key: "/  Ctrl+F", desc: qsTr("Search Repos, AUR, Flathub, GitHub, Web & Downloads") },
                    { key: "Space", desc: qsTr("Install, scan page, update selected app, or check updates") },
                    { key: "U", desc: qsTr("Check all Parcel apps for updates") },
                    { key: "Shift+U", desc: qsTr("Update all outdated apps") },
                    { key: "D", desc: qsTr("Discover existing AppImages, local installs & Flatpaks") },
                    { key: "X", desc: qsTr("Uninstall selected app") },
                    { key: "J / K", desc: qsTr("Move selection down or up") },
                    { key: "L", desc: qsTr("Toggle Activity Log") },
                    { key: "O  Ctrl+,", desc: qsTr("Toggle Parcel & AUR Options") },
                    { key: "?", desc: qsTr("Toggle this shortcut guide") },
                    { key: "Q", desc: qsTr("Quit Parcel") }
                ]

                delegate: Item {
                    required property var modelData
                    width: sheetCol.width
                    height: Math.max(keyCap.height, descLbl.implicitHeight)

                    OmKeycap {
                        id: keyCap
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: theme.space(92)
                        height: theme.space(22)
                        keyText: modelData.key
                    }

                    Text {
                        id: descLbl
                        anchors.left: keyCap.right
                        anchors.right: parent.right
                        anchors.leftMargin: theme.space(12)
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        text: modelData.desc
                        color: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
