import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dlg
    modal: true
    dim: true
    padding: 0
    anchors.centerIn: parent
    width: Math.min(540, parent ? parent.width - 48 : 540)
    closePolicy: Popup.CloseOnEscape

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

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: qsTr("Downgrade %1").arg(dlg.packageName)
        subtitle: qsTr("Currently installed: %1").arg(dlg.currentVersion || qsTr("unknown"))
        iconName: "rotate_ccw"
        role: "warning"
        onCloseRequested: dlg.close()

        Label {
            Layout.fillWidth: true
            text: qsTr("Select an older available version from enabled Fedora repositories to downgrade via DNF.")
            color: theme.textMuted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        SectionCard {
            visible: backend.downgradeCandidates.length === 0
            Layout.fillWidth: true

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ModernIcon {
                    name: "warning"
                    size: 16
                    color: theme.warning
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("No older versions of '%1' were found in enabled repositories. You can also roll back a recent transaction from Utilities → DNF History.").arg(dlg.packageName)
                    color: theme.warning
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
        }

        ListView {
            visible: backend.downgradeCandidates.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(240, Math.max(84, backend.downgradeCandidates.length * 48))
            clip: true
            spacing: 6
            model: backend.downgradeCandidates
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                required property var modelData
                readonly property bool isSelected: dlg.selectedNevra === modelData.nevra
                width: ListView.view.width
                height: 42
                radius: theme.radiusMd
                color: isSelected ? theme.cardSelected : (candMouse.containsMouse ? theme.surfaceHover : theme.card)
                border.color: isSelected ? theme.accent : theme.border
                border.width: isSelected ? 1.5 : 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        text: modelData.version + " (" + modelData.arch + ")"
                        color: theme.text
                        font.family: "monospace"
                        font.pixelSize: 12
                        font.weight: isSelected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }

                    ModernBadge {
                        text: modelData.repository
                        role: "primary"
                        compact: true
                    }
                }

                MouseArea {
                    id: candMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dlg.selectedNevra = modelData.nevra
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
                onClicked: dlg.close()
            }

            ModernButton {
                text: qsTr("Downgrade")
                variant: "filled"
                role: "warning"
                iconName: "rotate_ccw"
                enabled: !backend.busy && dlg.selectedNevra.length > 0
                onClicked: {
                    backend.downgradePackages([dlg.selectedNevra])
                    dlg.close()
                }
            }
        }
    }
}
