import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    width: Math.min(parent ? parent.width - 48 : 500, 500)
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius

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
        sourceField.forceActiveFocus()
        sourceField.selectAll()
    }

    background: Rectangle {
        radius: theme.radius
        color: "#16161c"
        border.color: "#2e2e3b"
        border.width: 1
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            Layout.fillWidth: true
            text: qsTr("Online Update Source for %1").arg(dialog.appName)
            color: "#f4f4f8"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }

        Label {
            Layout.fillWidth: true
            text: qsTr("Enter a source to check for newer releases:\n• Download page, latest-linux.yml feed, or direct file URL (https://…)\n• GitHub repository (owner/repo or https://github.com/owner/repo)\n• Arch AUR package (aur:package-name)\n• Leave blank to reset and auto-detect online sources")
            color: "#a4a4b8"
            font.pixelSize: 12
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: theme.radius
            color: "#0e0e10"
            border.color: sourceField.activeFocus ? theme.accent : "#2c2c37"
            border.width: 1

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
                    text: qsTr("https://…, owner/repo, or aur:package")
                    color: "#6e6e80"
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }

                TextInput {
                    id: sourceField
                    anchors.fill: parent
                    verticalAlignment: TextInput.AlignVCenter
                    color: "#f4f4f8"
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
                implicitWidth: saveLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: theme.accent
                opacity: saveMouse.containsMouse ? 0.9 : 1.0

                Label {
                    id: saveLbl
                    anchors.centerIn: parent
                    text: qsTr("Save & Check")
                    color: theme.accentForeground
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: saveMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sourceField.accepted()
                }
            }
        }
    }
}
