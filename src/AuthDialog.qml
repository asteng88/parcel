import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 440, 440)
    closePolicy: Popup.CloseOnEscape

    property string message: ""
    property bool fingerprintActive: false
    property string fingerprintMessage: ""
    property bool passwordRequired: false
    property bool passwordQueued: false
    property string errorText: ""
    property int lastAttempt: -1
    property bool dismissedByBackend: false

    signal submitted(string password)
    signal cancelled()

    function syncPrompt(promptText, fpActive, fpMessage, pwRequired, pwQueued, errText, attempt) {
        dismissedByBackend = false
        message = promptText
        fingerprintActive = fpActive
        fingerprintMessage = fpMessage
        passwordRequired = pwRequired
        passwordQueued = pwQueued
        errorText = errText

        const isNewPrompt = !opened || (attempt !== lastAttempt)
        lastAttempt = attempt
        if (isNewPrompt && !pwQueued)
            passwordField.text = ""

        if (!opened)
            open()

        if (!pwQueued && (isNewPrompt || pwRequired))
            Qt.callLater(function() {
                if (dialog.opened && !dialog.passwordQueued)
                    passwordField.forceInputFocus()
            })
    }

    function dismissFromBackend() {
        dismissedByBackend = true
        passwordField.text = ""
        if (opened)
            close()
    }

    function submitCurrentPassword() {
        if (passwordQueued || passwordField.text.length === 0)
            return
        const pw = passwordField.text
        passwordField.text = ""
        dialog.submitted(pw)
    }

    onClosed: {
        const fromBackend = dismissedByBackend
        dismissedByBackend = false
        passwordField.text = ""
        if (!fromBackend)
            cancelled()
    }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    background: Rectangle {
        radius: theme.radius
        color: theme.background
        border.color: dialog.errorText.length > 0 ? theme.urgent : theme.popupBorder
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

        // Active fingerprint reader prompt (touch sensor anytime)
        OmCard {
            Layout.fillWidth: true
            visible: dialog.fingerprintActive
            tone: dialog.errorText.length > 0 ? "urgent" : "accent"
            implicitHeight: fpRow.implicitHeight + theme.space(20)

            RowLayout {
                id: fpRow
                anchors.fill: parent
                anchors.margins: theme.space(10)
                spacing: theme.space(10)

                Text {
                    textFormat: Text.PlainText
                    text: "\udb80\ude37"
                    color: dialog.errorText.length > 0 ? theme.urgent : theme.accentColor
                    font.family: theme.fontFamily
                    font.pixelSize: theme.space(22)
                    Layout.alignment: Qt.AlignVCenter
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: theme.space(2)

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: dialog.fingerprintMessage.length > 0
                              ? dialog.fingerprintMessage
                              : qsTr("Place your finger on the fingerprint reader")
                        color: theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        font.bold: true
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: dialog.passwordQueued
                              ? qsTr("Touch sensor to authenticate immediately")
                              : qsTr("Touch sensor or enter your password below")
                        color: theme.textDim
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBodySmall
                        wrapMode: Text.Wrap
                    }
                }

                OmSpinner {
                    size: theme.space(14)
                    color: dialog.errorText.length > 0 ? theme.urgent : theme.accentColor
                    running: dialog.opened && dialog.fingerprintActive
                    Layout.alignment: Qt.AlignVCenter
                }
            }
        }

        // Inline error / retry notice (wrong password, fingerprint mismatch, timeout)
        OmCard {
            Layout.fillWidth: true
            visible: dialog.errorText.length > 0
            tone: "urgent"
            implicitHeight: errText.implicitHeight + theme.space(16)

            Text {
                id: errText
                anchors.fill: parent
                anchors.margins: theme.space(8)
                textFormat: Text.PlainText
                text: dialog.errorText
                color: theme.urgent
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
                wrapMode: Text.Wrap
            }
        }

        // Queued-password status while PAM finishes fingerprint step before SUDO_ASKPASS
        OmCard {
            Layout.fillWidth: true
            visible: dialog.passwordQueued
            tone: ""
            implicitHeight: queuedRow.implicitHeight + theme.space(16)

            RowLayout {
                id: queuedRow
                anchors.fill: parent
                anchors.margins: theme.space(8)
                spacing: theme.space(8)

                OmSpinner {
                    size: theme.space(13)
                    running: dialog.opened && dialog.passwordQueued
                    Layout.alignment: Qt.AlignVCenter
                }

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: dialog.fingerprintActive
                          ? qsTr("Password ready — waiting for fingerprint check to hand off to password…")
                          : qsTr("Verifying password…")
                    color: theme.textDim
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontBodySmall
                    wrapMode: Text.Wrap
                }
            }
        }

        // Separator between fingerprint and password options
        RowLayout {
            Layout.fillWidth: true
            visible: dialog.fingerprintActive && !dialog.passwordQueued
            spacing: theme.space(8)

            Rectangle { Layout.fillWidth: true; height: 1; color: theme.track }
            Text {
                textFormat: Text.PlainText
                text: qsTr("or enter password")
                color: theme.textFaint
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: theme.track }
        }

        OmTextField {
            id: passwordField
            visible: !dialog.passwordQueued
            Layout.fillWidth: true
            Layout.preferredHeight: theme.space(36)
            password: true
            placeholderText: qsTr("Password")
            onAccepted: dialog.submitCurrentPassword()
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
                visible: !dialog.passwordQueued
                primary: true
                compact: true
                enabled: passwordField.text.length > 0
                text: qsTr("Authenticate")
                onClicked: dialog.submitCurrentPassword()
            }
        }
    }
}
