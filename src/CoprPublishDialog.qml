import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: 0
    width: Math.min(parent ? parent.width - 48 : 580, 580)
    closePolicy: Popup.CloseOnEscape

    property var app: null
    property var selectedChroots: []

    signal openSettingsRequested()

    function openForApp(targetApp) {
        if (!targetApp || !targetApp.id)
            return
        app = targetApp
        const acc = backend.coprAccount
        const existingProj = (targetApp.coprPublishedProject || "").indexOf("/") > 0
                             ? targetApp.coprPublishedProject.split("/")[1]
                             : ""
        projectField.text = existingProj || (acc && acc.defaultProject ? acc.defaultProject : "parcel-apps")
        descField.text = targetApp.description || ""
        selectedChroots = (acc && acc.chroots && acc.chroots.length > 0)
                          ? acc.chroots.slice()
                          : backend.availableCoprChroots.slice(0, 2)
        open()
    }

    function toggleChroot(name) {
        let next = selectedChroots.slice()
        const idx = next.indexOf(name)
        if (idx >= 0) {
            if (next.length > 1)
                next.splice(idx, 1)
        } else {
            next.push(name)
        }
        selectedChroots = next
    }

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: qsTr("Register & Publish to Fedora COPR")
        subtitle: dialog.app ? (dialog.app.displayName || dialog.app.name || "") : ""
        iconName: "package"
        role: "primary"
        onCloseRequested: dialog.close()

        // Account status banner
        SectionCard {
            Layout.fillWidth: true
            border.color: backend.coprAccount.hasCredentials
                          ? (backend.coprAccount.verified ? theme.successBorder : theme.infoBorder)
                          : theme.warningBorder

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ModernIcon {
                    name: backend.coprAccount.hasCredentials ? "shield" : "warning"
                    size: 16
                    color: backend.coprAccount.verified
                           ? theme.success
                           : (backend.coprAccount.hasCredentials ? theme.info : theme.warning)
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label {
                        text: backend.coprAccount.hasCredentials
                              ? qsTr("COPR Account: %1").arg(backend.coprAccount.username)
                              : qsTr("Fedora COPR Account Not Registered Yet")
                        color: theme.text
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: backend.coprAccount.hasCredentials
                              ? (backend.coprAccount.verified
                                 ? qsTr("Credentials verified. Parcel will register the repository if needed and upload an SRPM build.")
                                 : qsTr("Credentials saved in ~/.config/copr. Ready to publish."))
                              : qsTr("Open Settings → Developer Mode to register your Fedora account and save your COPR API token.")
                        color: theme.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }

                ModernButton {
                    text: backend.coprAccount.hasCredentials ? qsTr("Settings") : qsTr("Register / Setup")
                    variant: backend.coprAccount.hasCredentials ? "outline" : "filled"
                    role: "primary"
                    compact: true
                    onClicked: {
                        dialog.close()
                        dialog.openSettingsRequested()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Label {
                text: qsTr("COPR Repository Name (auto-created if it doesn't exist yet)")
                color: theme.textMuted
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                radius: theme.radiusMd
                color: theme.inputBg
                border.color: projectField.activeFocus ? theme.accent : theme.inputBorder
                border.width: projectField.activeFocus ? 2 : 1
                Item {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    clip: true
                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: projectField.text.length === 0
                        text: "parcel-apps"
                        color: theme.textFaint
                        font.family: "monospace"
                        font.pixelSize: 12
                    }
                    TextInput {
                        id: projectField
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.text
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.family: "monospace"
                        font.pixelSize: 12
                        selectByMouse: true
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Label {
                text: qsTr("Repository Description")
                color: theme.textMuted
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                radius: theme.radiusMd
                color: theme.inputBg
                border.color: descField.activeFocus ? theme.accent : theme.inputBorder
                border.width: descField.activeFocus ? 2 : 1
                Item {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    clip: true
                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: descField.text.length === 0
                        text: qsTr("Short description shown on Fedora COPR")
                        color: theme.textFaint
                        font.pixelSize: 12
                    }
                    TextInput {
                        id: descField
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.text
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 12
                        selectByMouse: true
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label {
                text: qsTr("Target Fedora Chroots")
                color: theme.textMuted
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: backend.availableCoprChroots
                    delegate: ModernChip {
                        required property string modelData
                        compact: true
                        text: modelData
                        selected: dialog.selectedChroots.indexOf(modelData) >= 0
                        onClicked: dialog.toggleChroot(modelData)
                    }
                }
            }
        }

        // Command preview other Fedora users will run
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: shareCol.implicitHeight + 16
            radius: theme.radiusMd
            color: theme.bg
            border.color: theme.border
            border.width: 1

            ColumnLayout {
                id: shareCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 3
                Label {
                    text: qsTr("Install command for other Fedora users:")
                    color: theme.textMuted
                    font.pixelSize: 10
                }
                Label {
                    Layout.fillWidth: true
                    text: "sudo dnf copr enable " + (backend.coprAccount.username || "<user>") + "/" + (projectField.text.trim() || "parcel-apps") +
                          " && sudo dnf install " + (dialog.app ? (dialog.app.packageId || dialog.app.name || "<pkg>") : "<pkg>")
                    color: theme.accent
                    font.family: "monospace"
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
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
                text: qsTr("Register & Publish to COPR")
                variant: "filled"
                role: "primary"
                iconName: "sparkles"
                enabled: !backend.busy && backend.coprAccount.hasCredentials && projectField.text.trim().length > 0 && Boolean(dialog.app)
                onClicked: {
                    const id = dialog.app.id
                    const proj = projectField.text
                    const ch = dialog.selectedChroots
                    const desc = descField.text
                    dialog.close()
                    backend.publishAppToCopr(id, proj, ch, desc)
                }
            }
        }
    }
}
