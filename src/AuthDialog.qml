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
            text: qsTr("Authentication Required")
            color: "#f4f4f8"
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }

        Label {
            Layout.fillWidth: true
            text: dialog.message
            color: "#a8a8ba"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: theme.radius
            color: "#0e0e10"
            border.color: passwordField.activeFocus ? theme.accent : "#2c2c37"
            border.width: 1

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: passwordField.forceActiveFocus()
            }

            Item {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                clip: true

                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    visible: passwordField.text.length === 0
                    text: qsTr("Password")
                    color: "#6e6e80"
                    font.pixelSize: 14
                    elide: Text.ElideRight
                }

                TextInput {
                    id: passwordField
                    anchors.fill: parent
                    verticalAlignment: TextInput.AlignVCenter
                    echoMode: TextInput.Password
                    color: "#f4f4f8"
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 14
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
                    text: qsTr("Cancel")
                    color: "#d0d0de"
                    font.pixelSize: 13
                }

                MouseArea {
                    id: cancelMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dialog.close()
                }
            }

            Rectangle {
                implicitWidth: okLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: theme.accent
                opacity: okMouse.containsMouse ? 0.9 : 1.0

                Label {
                    id: okLbl
                    anchors.centerIn: parent
                    text: qsTr("Authenticate")
                    color: theme.accentForeground
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: okMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: passwordField.accepted()
                }
            }
        }
    }
}
