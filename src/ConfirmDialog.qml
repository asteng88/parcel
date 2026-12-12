import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: 0
    width: Math.min(parent ? parent.width - 48 : 440, 440)
    closePolicy: Popup.CloseOnEscape

    property string mode: "uninstall"
    property string targetId: ""
    property string titleText: ""
    property string bodyText: ""
    property string confirmLabel: qsTr("Uninstall")
    property string cancelLabel: qsTr("Cancel")

    signal confirmed()
    signal cancelled()

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: dialog.titleText
        iconName: dialog.mode === "uninstall" ? "trash" : "warning"
        role: "danger"
        onCloseRequested: {
            dialog.close()
            dialog.cancelled()
        }

        Label {
            Layout.fillWidth: true
            text: dialog.bodyText
            color: theme.textMuted
            font.pixelSize: 13
            lineHeight: 1.4
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10

            Item { Layout.fillWidth: true }

            ModernButton {
                text: dialog.cancelLabel
                variant: "outline"
                onClicked: {
                    dialog.close()
                    dialog.cancelled()
                }
            }

            ModernButton {
                text: dialog.confirmLabel
                variant: "filled"
                role: "danger"
                iconName: dialog.mode === "uninstall" ? "trash" : "check"
                onClicked: {
                    dialog.close()
                    dialog.confirmed()
                }
            }
        }
    }
}
