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

    property string message: ""
    property bool wasSubmitted: false

    signal submitted(string password)
    signal cancelled()

    function openForPrompt(promptText) {
        wasSubmitted = false
        message = promptText
        passwordField.text = ""
        open()
        passwordField.forceActiveFocus()
    }

    onClosed: {
        if (!wasSubmitted)
            cancelled()
        passwordField.text = ""
    }

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: qsTr("Authentication Required")
        subtitle: qsTr("Administrator privileges are required for this Fedora system action.")
        iconName: "shield"
        role: "primary"
        onCloseRequested: dialog.close()

        Label {
            Layout.fillWidth: true
            visible: dialog.message.length > 0
            text: dialog.message
            color: theme.textMuted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: theme.radiusMd
            color: theme.inputBg
            border.color: passwordField.activeFocus ? theme.accent : theme.inputBorder
            border.width: passwordField.activeFocus ? 2 : 1

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: passwordField.forceActiveFocus()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                ModernIcon {
                    name: "lock"
                    size: 15
                    color: passwordField.activeFocus ? theme.accent : theme.textMuted
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: passwordField.text.length === 0
                        text: qsTr("Enter your password")
                        color: theme.textFaint
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }

                    TextInput {
                        id: passwordField
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        echoMode: TextInput.Password
                        color: theme.text
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        selectByMouse: true
                        onAccepted: {
                            dialog.wasSubmitted = true
                            const pw = text
                            text = ""
                            dialog.close()
                            dialog.submitted(pw)
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 10

            Item { Layout.fillWidth: true }

            ModernButton {
                text: qsTr("Cancel")
                variant: "outline"
                onClicked: dialog.close()
            }

            ModernButton {
                text: qsTr("Authenticate")
                variant: "filled"
                role: "primary"
                iconName: "lock"
                onClicked: passwordField.accepted()
            }
        }
    }
}
