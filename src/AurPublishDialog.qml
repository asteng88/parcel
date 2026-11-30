import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    width: Math.min(parent ? parent.width - 48 : 540, 540)
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius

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
            urlField.forceActiveFocus()
        else
            commitField.forceActiveFocus()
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
            text: qsTr("Publish %1 to the AUR").arg(dialog.aurPkgName)
            color: "#f4f4f8"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }

        Label {
            Layout.fillWidth: true
            text: qsTr("Publishes a verified PKGBUILD and .SRCINFO to ssh://aur@aur.archlinux.org/%1.git so any Arch or Omarchy user can install it via Parcel or yay.").arg(dialog.aurPkgName)
            color: "#a4a4b8"
            font.pixelSize: 12
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }

        // Account status banner
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: accBannerRow.implicitHeight + 16
            radius: Math.min(6, theme.radius)
            color: backend.aurAccount.verified ? "#17261c" : (backend.aurAccountReady ? "#252116" : "#27181c")
            border.color: backend.aurAccount.verified ? "#2f5a3c" : (backend.aurAccountReady ? "#5a4b25" : "#5a2b34")
            border.width: 1

            RowLayout {
                id: accBannerRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    color: backend.aurAccount.verified ? "#9ae6ae" : (backend.aurAccountReady ? "#e6cc86" : "#f0a2ad")
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    text: {
                        if (backend.aurAccount.verified)
                            return qsTr("AUR SSH account verified (%1)").arg(backend.aurAccount.maintainerHeader || backend.aurAccount.username || "ready")
                        if (backend.aurAccountReady)
                            return qsTr("AUR SSH key is ready, but not verified yet. Ensure your public key is pasted in aur.archlinux.org.")
                        return qsTr("AUR publishing account is not set up yet. Use Auto-Setup in Options to create your SSH key and AUR profile.")
                    }
                }

                Rectangle {
                    visible: !backend.aurAccount.verified
                    implicitWidth: setupBtnLbl.implicitWidth + 16
                    implicitHeight: 26
                    radius: Math.min(4, theme.radius)
                    color: setupBtnMouse.containsMouse ? "#323244" : "#242432"
                    border.color: "#44445a"
                    border.width: 1

                    Label {
                        id: setupBtnLbl
                        anchors.centerIn: parent
                        text: qsTr("AUR Setup…")
                        color: "#ececf4"
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: setupBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            dialog.close()
                            dialog.openAccountSetupRequested()
                        }
                    }
                }
            }
        }

        // Upstream public download URL (required by AUR source=())
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("Public Upstream Download URL (required by AUR)")
                color: "#d4d4e4"
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                radius: theme.radius
                color: "#0e0e10"
                border.color: urlField.activeFocus ? theme.accent : "#2c2c37"
                border.width: 1

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.IBeamCursor
                    onClicked: urlField.forceActiveFocus()
                }

                Item {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    clip: true

                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: urlField.text.length === 0
                        text: qsTr("https://github.com/owner/repo/releases/download/…")
                        color: "#6e6e80"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }

                    TextInput {
                        id: urlField
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f8"
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 12
                        font.family: "monospace"
                        selectByMouse: true
                    }
                }
            }
        }

        // Commit message
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("AUR Git Commit Message")
                color: "#d4d4e4"
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                radius: theme.radius
                color: "#0e0e10"
                border.color: commitField.activeFocus ? theme.accent : "#2c2c37"
                border.width: 1

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.IBeamCursor
                    onClicked: commitField.forceActiveFocus()
                }

                Item {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    clip: true

                    TextInput {
                        id: commitField
                        anchors.fill: parent
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f8"
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 12
                        selectByMouse: true
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            Rectangle {
                implicitWidth: expOnlyLbl.implicitWidth + 18
                implicitHeight: 34
                radius: theme.radius
                color: expOnlyMouse.containsMouse ? "#262632" : "#1d1d26"
                border.color: "#323242"
                border.width: 1

                Label {
                    id: expOnlyLbl
                    anchors.centerIn: parent
                    text: qsTr("Export Files Only")
                    color: "#c8c8d8"
                    font.pixelSize: 12
                }

                MouseArea {
                    id: expOnlyMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const res = backend.exportToAurPackage(dialog.targetId, urlField.text)
                        if (res && res.ok && res.exportDir) {
                            dialog.exportedDir(res.exportDir)
                            dialog.close()
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                implicitWidth: cancelLbl.implicitWidth + 22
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
                    font.pixelSize: 12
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
                property bool canPush: backend.aurAccountReady && !backend.busy &&
                                       (urlField.text.trim().startsWith("https://") || urlField.text.trim().startsWith("http://"))
                implicitWidth: pushLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: canPush ? theme.accent : "#262630"
                opacity: pushMouse.containsMouse && canPush ? 0.9 : 1.0

                Label {
                    id: pushLbl
                    anchors.centerIn: parent
                    text: qsTr("Publish to AUR")
                    color: parent.canPush ? theme.accentForeground : "#78788a"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: pushMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: parent.canPush
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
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
}
