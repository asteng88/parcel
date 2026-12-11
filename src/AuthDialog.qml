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

    property string message: ""
    property bool wasSubmitted: false

    signal submitted(string password)
    signal cancelled()

    function openForPrompt(promptText) {
        wasSubmitted = false
        message = promptText
        passwordField.text = ""
        open()
        passwordField.forceInputFocus()
    }

    onClosed: {
        if (!wasSubmitted)
            cancelled()
        passwordField.text = ""
    }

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
            text: qsTr("Authentication Required")
            color: theme.foreground
            font.family: theme.fontFamily
            font.pixelSize: theme.fontTitle
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: dialog.message
            color: theme.textDim
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBody
            wrapMode: Text.Wrap
        }

        OmTextField {
            id: passwordField
            Layout.fillWidth: true
            Layout.preferredHeight: theme.space(36)
            password: true
            placeholderText: qsTr("Password")
            onAccepted: {
                dialog.wasSubmitted = true
                const pw = text
                text = ""
                dialog.close()
                dialog.submitted(pw)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: theme.space(4)
            spacing: theme.space(8)

            Item { Layout.fillWidth: true }

            OmButton {
                compact: true
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }

            OmButton {
                primary: true
                compact: true
                text: qsTr("Authenticate")
                onClicked: passwordField.accepted()
            }
        }
    }
}
