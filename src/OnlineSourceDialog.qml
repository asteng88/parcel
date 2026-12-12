import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: 0
    width: Math.min(parent ? parent.width - 48 : 520, 520)
    closePolicy: Popup.CloseOnEscape

    property string targetId: ""
    property string appName: ""

    signal submitted(string appId, string sourceText)

    function openForApp(app) {
        if (!app || !app.id)
            return
        targetId = app.id
        appName = app.displayName || app.name || ""
        sourceField.text = app.updateFeedUrl || app.githubRepo || app.url || ""
        open()
        sourceField.forceActiveFocus()
        sourceField.selectAll()
    }

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: qsTr("Online Update Source")
        subtitle: dialog.appName
        iconName: "external_link"
        role: "info"
        onCloseRequested: dialog.close()

        Label {
            Layout.fillWidth: true
            text: qsTr("Enter an upstream source to check for newer releases:\n• Download page, latest-linux.yml feed, or direct file URL (https://…)\n• GitHub repository (owner/repo or https://github.com/owner/repo)\n• Leave blank to reset and auto-detect online sources")
            color: theme.textMuted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            lineHeight: 1.4
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: theme.radiusMd
            color: theme.inputBg
            border.color: sourceField.activeFocus ? theme.accent : theme.inputBorder
            border.width: sourceField.activeFocus ? 2 : 1

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: sourceField.forceActiveFocus()
            }

            Item {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                clip: true

                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    visible: sourceField.text.length === 0
                    text: qsTr("https://… or owner/repo")
                    color: theme.textFaint
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }

                TextInput {
                    id: sourceField
                    anchors.fill: parent
                    verticalAlignment: TextInput.AlignVCenter
                    color: theme.text
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 13
                    selectByMouse: true
                    onAccepted: {
                        const id = dialog.targetId
                        const val = text
                        dialog.close()
                        dialog.submitted(id, val)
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
                text: qsTr("Save & Check")
                variant: "filled"
                role: "primary"
                iconName: "check"
                onClicked: sourceField.accepted()
            }
        }
    }
}
