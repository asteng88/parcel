import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dlg
    modal: true
    anchors.centerIn: parent
    width: Math.min(540, parent ? parent.width - 48 : 540)
    title: qsTr("Downgrade %1").arg(packageName)

    property string packageName: ""
    property string currentVersion: ""
    property string selectedNevra: ""

    function openForPackage(pkgName, installedVer) {
        packageName = pkgName
        currentVersion = installedVer || ""
        selectedNevra = ""
        backend.fetchDowngradeVersions(pkgName, installedVer || "")
        open()
    }

    ColumnLayout {
        width: parent.width
        spacing: 10

        Label {
            Layout.fillWidth: true
            text: qsTr("Currently installed: %1\nSelect an older available version from enabled Fedora repositories to downgrade via DNF.")
                  .arg(dlg.currentVersion || qsTr("unknown"))
            color: theme.textMuted
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Label {
            visible: backend.downgradeCandidates.length === 0
            Layout.fillWidth: true
            text: qsTr("No older versions of '%1' were found in enabled repositories. You can also roll back a recent transaction from Utilities → DNF History.").arg(dlg.packageName)
            color: theme.warning
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        ListView {
            visible: backend.downgradeCandidates.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(240, Math.max(80, backend.downgradeCandidates.length * 46))
            clip: true
            spacing: 6
            model: backend.downgradeCandidates
            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 40
                radius: Math.min(6, theme.radius)
                color: dlg.selectedNevra === modelData.nevra ? theme.surfaceAlt : theme.card
                border.color: dlg.selectedNevra === modelData.nevra ? theme.accent : theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    Label {
                        Layout.fillWidth: true
                        text: modelData.version + " (" + modelData.arch + ")"
                        color: theme.text
                        font.family: "monospace"
                        font.pixelSize: 12
                    }
                    Label {
                        text: modelData.repository
                        color: theme.accent
                        font.pixelSize: 11
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dlg.selectedNevra = modelData.nevra
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Cancel")
                onClicked: dlg.close()
            }
            Button {
                text: qsTr("Downgrade")
                highlighted: true
                enabled: !backend.busy && dlg.selectedNevra.length > 0
                onClicked: {
                    backend.downgradePackages([dlg.selectedNevra])
                    dlg.close()
                }
            }
        }
    }
}
