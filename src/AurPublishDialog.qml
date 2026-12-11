import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 540, 540)
    closePolicy: Popup.CloseOnEscape

    property string targetId: ""
    property string appName: ""
    property string aurPkgName: ""
    property string appVersion: ""

    signal openAccountSetupRequested()
    signal exportedDir(string dirPath)

    function openForApp(app) {
        if (!app || !app.id)
            return
        targetId = app.id
        appName = app.displayName || app.name || ""
        const base = (app.packageId || app.name || "").toLowerCase()
        aurPkgName = base.endsWith("-bin") ? base : (base + "-bin")
        appVersion = app.installedVersion || ""
        urlField.text = app.downloadUrl || ""
        commitField.text = qsTr("Publish %1 %2 via Parcel").arg(aurPkgName).arg(appVersion)
        open()
        if (urlField.text.length === 0)
            urlField.forceInputFocus()
        else
            commitField.forceInputFocus()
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
            text: qsTr("Publish %1 to the AUR").arg(dialog.aurPkgName)
            color: theme.foreground
            font.family: theme.fontFamily
            font.pixelSize: theme.fontTitle
            font.bold: true
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: qsTr("Publishes a verified PKGBUILD and .SRCINFO to ssh://aur@aur.archlinux.org/%1.git so any Arch or Omarchy user can install it via Parcel or yay.").arg(dialog.aurPkgName)
            color: theme.textDim
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBodySmall
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }

        // Account status banner
        OmCard {
            Layout.fillWidth: true
            implicitHeight: accBannerRow.implicitHeight + theme.space(16)
            tone: backend.aurAccount.verified ? "success" : (backend.aurAccountReady ? "warning" : "urgent")

            RowLayout {
                id: accBannerRow
                anchors.fill: parent
                anchors.margins: theme.space(8)
                spacing: theme.space(8)

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    color: backend.aurAccount.verified ? theme.success : (backend.aurAccountReady ? theme.warning : theme.urgent)
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    wrapMode: Text.Wrap
                    text: {
                        if (backend.aurAccount.verified)
                            return qsTr("AUR SSH account verified (%1)").arg(backend.aurAccount.maintainerHeader || backend.aurAccount.username || "ready")
                        if (backend.aurAccountReady)
                            return qsTr("AUR SSH key is ready, but not verified yet. Ensure your public key is pasted in aur.archlinux.org.")
                        return qsTr("AUR publishing account is not set up yet. Use Auto-Setup in Options to create your SSH key and AUR profile.")
                    }
                }

                OmButton {
                    visible: !backend.aurAccount.verified
                    compact: true
                    text: qsTr("AUR Setup…")
                    onClicked: {
                        dialog.close()
                        dialog.openAccountSetupRequested()
                    }
                }
            }
        }

        // Upstream public download URL (required by AUR source=())
        ColumnLayout {
            Layout.fillWidth: true
            spacing: theme.space(4)

            Text {
                textFormat: Text.PlainText
                text: qsTr("Public Upstream Download URL (required by AUR)")
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
                font.bold: true
            }

            OmTextField {
                id: urlField
                Layout.fillWidth: true
                placeholderText: qsTr("https://github.com/owner/repo/releases/download/…")
            }
        }

        // Commit message
        ColumnLayout {
            Layout.fillWidth: true
            spacing: theme.space(4)

            Text {
                textFormat: Text.PlainText
                text: qsTr("AUR Git Commit Message")
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
                font.bold: true
            }

            OmTextField {
                id: commitField
                Layout.fillWidth: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: theme.space(4)
            spacing: theme.space(8)

            OmButton {
                compact: true
                text: qsTr("Export Files Only")
                onClicked: {
                    const res = backend.exportToAurPackage(dialog.targetId, urlField.text)
                    if (res && res.ok && res.exportDir) {
                        dialog.exportedDir(res.exportDir)
                        dialog.close()
                    }
                }
            }

            Item { Layout.fillWidth: true }

            OmButton {
                compact: true
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }

            OmButton {
                property bool canPush: backend.aurAccountReady && !backend.busy &&
                                       (urlField.text.trim().startsWith("https://") || urlField.text.trim().startsWith("http://"))
                primary: true
                compact: true
                enabled: canPush
                text: qsTr("Publish to AUR")
                onClicked: {
                    const id = dialog.targetId
                    const u = urlField.text.trim()
                    const m = commitField.text.trim()
                    dialog.close()
                    backend.publishAppToAur(id, u, m)
                }
            }
        }
    }
}
