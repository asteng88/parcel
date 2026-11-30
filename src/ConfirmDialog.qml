import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    width: Math.min(parent ? parent.width - 48 : 420, 420)
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius

    property string mode: "uninstall"
    property string targetId: ""
    property string titleText: ""
    property string bodyText: ""
    property string confirmLabel: qsTr("Uninstall")
    property string cancelLabel: qsTr("Cancel")

    signal confirmed()
    signal cancelled()

    background: Rectangle {
        radius: theme.radius
        color: "#16161c"
        border.color: "#2e2e3b"
        border.width: 1
    }

    contentItem: ColumnLayout {
        spacing: 14

        Label {
            Layout.fillWidth: true
            text: dialog.titleText
            color: "#f4f4f8"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }

        Label {
            Layout.fillWidth: true
            text: dialog.bodyText
            color: "#a8a8ba"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 10

            Item { Layout.fillWidth: true }

            Rectangle {
                implicitWidth: cancelLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: cancelMouse.containsMouse ? "#262632" : "#1e1e27"
                border.color: "#30303e"
                border.width: 1

                Label {
                    id: cancelLbl
                    anchors.centerIn: parent
                    text: dialog.cancelLabel
                    color: "#d0d0de"
                    font.pixelSize: 13
                }

                MouseArea {
                    id: cancelMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        dialog.close()
                        dialog.cancelled()
                    }
                }
            }

            Rectangle {
                implicitWidth: confirmBtnLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: confirmMouse.containsMouse ? "#9e2e3e" : "#7d2431"

                Label {
                    id: confirmBtnLbl
                    anchors.centerIn: parent
                    text: dialog.confirmLabel
                    color: "#fff0f2"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: confirmMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        dialog.close()
                        dialog.confirmed()
                    }
                }
            }
        }
    }
}
