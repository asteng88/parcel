import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 420, 420)
    closePolicy: Popup.CloseOnEscape

    property string mode: "uninstall"
    property string targetId: ""
    property string titleText: ""
    property string bodyText: ""
    property string confirmLabel: qsTr("Uninstall")
    property string cancelLabel: qsTr("Cancel")

    signal confirmed()
    signal cancelled()

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    background: Rectangle {
        radius: theme.radius
        color: theme.background
        border.color: theme.popupBorder
        border.width: Math.max(1, theme.normalBorderWidth)
    }

    contentItem: ColumnLayout {
        spacing: theme.space(12)

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: dialog.titleText
            color: theme.foreground
            font.family: theme.fontFamily
            font.pixelSize: theme.fontTitle
            font.bold: true
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: dialog.bodyText
            color: theme.textDim
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBody
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: theme.space(4)
            spacing: theme.space(8)

            Item { Layout.fillWidth: true }

            OmButton {
                compact: true
                text: dialog.cancelLabel
                onClicked: {
                    dialog.close()
                    dialog.cancelled()
                }
            }

            OmButton {
                urgent: true
                compact: true
                text: dialog.confirmLabel
                onClicked: {
                    dialog.close()
                    dialog.confirmed()
                }
            }
        }
    }
}
