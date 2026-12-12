import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: 0
    width: Math.min(parent ? parent.width - 48 : 600, 600)
    closePolicy: Popup.CloseOnEscape

    onOpened: backend.scanDuplicateMenuEntries()

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: qsTr("Duplicate & Broken Launcher Entries")
        subtitle: qsTr("Extra or stale .desktop entries in ~/.local/share/applications that cause duplicate icons in your app launcher.")
        iconName: "layers"
        role: backend.duplicateMenuCount > 0 ? "warning" : "success"
        onCloseRequested: dialog.close()

        SectionCard {
            visible: backend.duplicateMenuCount === 0
            Layout.fillWidth: true

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ModernIcon {
                    name: "circle_check"
                    size: 18
                    color: theme.success
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Your app launcher is clean — no duplicate or broken entries found.")
                    color: theme.success
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    wrapMode: Text.WordWrap
                }
            }
        }

        ListView {
            id: dupList
            visible: backend.duplicateMenuCount > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(320, Math.max(96, contentHeight))
            clip: true
            spacing: 8
            model: backend.duplicateMenuEntries
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                required property var modelData
                width: dupList.width
                implicitHeight: rowCol.implicitHeight + 20
                radius: theme.radiusMd
                color: theme.card
                border.color: modelData.broken ? theme.dangerBorder : theme.border
                border.width: 1

                RowLayout {
                    id: rowCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label {
                                text: modelData.name || modelData.fileName
                                color: theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            ModernBadge {
                                text: modelData.broken ? qsTr("Broken") : qsTr("Duplicate")
                                role: modelData.broken ? "danger" : "warning"
                                compact: true
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.fileName + "  ·  " + (modelData.reason || "")
                            color: theme.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: Boolean(modelData.exec)
                            text: "Exec=" + (modelData.exec || "")
                            color: theme.textFaint
                            font.family: "monospace"
                            font.pixelSize: 10
                            elide: Text.ElideMiddle
                        }
                    }

                    ModernButton {
                        text: qsTr("Remove")
                        variant: "outline"
                        role: "danger"
                        iconName: "trash"
                        compact: true
                        onClicked: backend.removeSingleMenuEntry(modelData.path)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            ModernButton {
                text: qsTr("Rescan")
                variant: "outline"
                iconName: "refresh"
                onClicked: backend.scanDuplicateMenuEntries()
            }

            Item { Layout.fillWidth: true }

            ModernButton {
                visible: backend.duplicateMenuCount > 0
                text: qsTr("Remove All (%1)").arg(backend.duplicateMenuCount)
                variant: "filled"
                role: "danger"
                iconName: "trash"
                onClicked: backend.removeAllDuplicateMenuEntries()
            }

            ModernButton {
                text: qsTr("Close")
                variant: "outline"
                onClicked: dialog.close()
            }
        }
    }
}
