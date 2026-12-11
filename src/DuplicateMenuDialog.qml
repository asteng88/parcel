import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 580, 580)
    closePolicy: Popup.CloseOnEscape

    onOpened: backend.scanDuplicateMenuEntries()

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

        ColumnLayout {
            Layout.fillWidth: true
            spacing: theme.space(3)
            Text {
                textFormat: Text.PlainText
                text: qsTr("Duplicate & Broken Launcher Entries")
                color: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: qsTr("Extra or stale .desktop entries in ~/.local/share/applications that cause duplicate icons in your app launcher.")
                color: theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontBodySmall
                wrapMode: Text.Wrap
            }
        }

        Text {
            visible: backend.duplicateMenuCount === 0
            Layout.fillWidth: true
            Layout.topMargin: theme.space(8)
            Layout.bottomMargin: theme.space(8)
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: qsTr("Your app launcher is clean — no duplicate or broken entries found.")
            color: theme.success
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBody
            font.bold: true
        }

        ListView {
            id: dupList
            visible: backend.duplicateMenuCount > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(300, Math.max(90, contentHeight))
            clip: true
            spacing: theme.space(6)
            model: backend.duplicateMenuEntries
            ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

            delegate: OmCard {
                required property var modelData
                width: dupList.width
                implicitHeight: rowCol.implicitHeight + theme.space(16)
                tone: modelData.broken ? "urgent" : "warning"

                RowLayout {
                    id: rowCol
                    anchors.fill: parent
                    anchors.margins: theme.space(8)
                    spacing: theme.space(10)

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: theme.space(3)

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.space(6)
                            Text {
                                textFormat: Text.PlainText
                                text: modelData.name || modelData.fileName
                                color: theme.foreground
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            OmBadge {
                                text: modelData.broken ? qsTr("Broken") : qsTr("Duplicate")
                                tone: modelData.broken ? "urgent" : "warning"
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: modelData.fileName + "  ·  " + (modelData.reason || "")
                            color: theme.textDim
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.Wrap
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: Boolean(modelData.exec)
                            textFormat: Text.PlainText
                            text: "Exec=" + (modelData.exec || "")
                            color: theme.textFaint
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            elide: Text.ElideMiddle
                        }
                    }

                    OmButton {
                        compact: true
                        urgent: true
                        text: qsTr("Remove")
                        onClicked: backend.removeSingleMenuEntry(modelData.path)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: theme.space(4)
            spacing: theme.space(8)

            OmButton {
                compact: true
                text: qsTr("Rescan")
                onClicked: backend.scanDuplicateMenuEntries()
            }

            Item { Layout.fillWidth: true }

            OmButton {
                visible: backend.duplicateMenuCount > 0
                compact: true
                urgent: true
                text: qsTr("Remove All (%1)").arg(backend.duplicateMenuCount)
                onClicked: backend.removeAllDuplicateMenuEntries()
            }

            OmButton {
                compact: true
                text: qsTr("Close")
                onClicked: dialog.close()
            }
        }
    }
}
