import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 500, 500)
    closePolicy: Popup.CloseOnEscape

    property string targetId: ""
    property string appName: ""

    signal submitted(string appId, string sourceText)

    function openForApp(app) {
        if (!app || !app.id)
            return
        targetId = app.id
        appName = app.displayName || app.name || ""
        sourceField.text = app.updateFeedUrl
                           || app.githubRepo
                           || (app.aurPkgbase ? ("aur:" + app.aurPkgbase) : "")
                           || app.url
                           || ""
        open()
        sourceField.forceInputFocus()
        sourceField.selectAll()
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
            text: qsTr("Online Update Source for %1").arg(dialog.appName)
            color: theme.foreground
            font.family: theme.fontFamily
            font.pixelSize: theme.fontTitle
            font.bold: true
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: qsTr("Enter a source to check for newer releases:\n• Download page, latest-linux.yml feed, or direct file URL (https://…)\n• GitHub repository (owner/repo or https://github.com/owner/repo)\n• Arch AUR package (aur:package-name)\n• Leave blank to reset and auto-detect online sources")
            color: theme.textDim
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBodySmall
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }

        OmTextField {
            id: sourceField
            Layout.fillWidth: true
            Layout.preferredHeight: theme.space(36)
            placeholderText: qsTr("https://…, owner/repo, or aur:package")
            onAccepted: {
                const id = dialog.targetId
                const val = text
                dialog.close()
                dialog.submitted(id, val)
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
                text: qsTr("Save & Check")
                onClicked: sourceField.accepted()
            }
        }
    }
}
