import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    width: Math.min(parent ? parent.width - 48 : 580, 580)
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius

    onOpened: backend.scanDuplicateMenuEntries()

    background: Rectangle {
        radius: theme.radius
        color: "#16161c"
        border.color: "#2e2e3b"
        border.width: 1
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Label {
                    text: qsTr("Duplicate & Broken Launcher Entries")
                    color: "#f4f4f8"
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Extra or stale .desktop entries in ~/.local/share/applications that cause duplicate icons in your app launcher.")
                    color: "#9898ac"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        Label {
            visible: backend.duplicateMenuCount === 0
            Layout.fillWidth: true
            Layout.topMargin: 8
            Layout.bottomMargin: 8
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Your app launcher is clean — no duplicate or broken entries found.")
            color: "#8ce09b"
            font.pixelSize: 13
            font.weight: Font.Medium
        }

        ListView {
            id: dupList
            visible: backend.duplicateMenuCount > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(300, Math.max(90, contentHeight))
            clip: true
            spacing: 8
            model: backend.duplicateMenuEntries
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                required property var modelData
                width: dupList.width
                implicitHeight: rowCol.implicitHeight + 16
                radius: Math.min(6, theme.radius)
                color: "#1c1c24"
                border.color: modelData.broken ? "#552c34" : "#2f2f3d"
                border.width: 1

                RowLayout {
                    id: rowCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label {
                                text: modelData.name || modelData.fileName
                                color: "#f0f0f8"
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Rectangle {
                                implicitWidth: tagLbl.implicitWidth + 10
                                implicitHeight: 18
                                radius: Math.min(4, theme.radius)
                                color: modelData.broken ? "#361c22" : "#2a2518"
                                Label {
                                    id: tagLbl
                                    anchors.centerIn: parent
                                    text: modelData.broken ? qsTr("Broken") : qsTr("Duplicate")
                                    color: modelData.broken ? "#f29ba7" : "#e6c878"
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.fileName + "  ·  " + (modelData.reason || "")
                            color: "#a8aab8"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: Boolean(modelData.exec)
                            text: "Exec=" + (modelData.exec || "")
                            color: "#76788c"
                            font.family: "monospace"
                            font.pixelSize: 10
                            elide: Text.ElideMiddle
                        }
                    }

                    Rectangle {
                        implicitWidth: rmBtnLbl.implicitWidth + 16
                        implicitHeight: 30
                        radius: theme.radius
                        color: rmBtnMouse.containsMouse ? "#5c222b" : "#30191e"
                        border.color: rmBtnMouse.containsMouse ? "#a63d4d" : "#4a242b"
                        border.width: 1

                        Label {
                            id: rmBtnLbl
                            anchors.centerIn: parent
                            text: qsTr("Remove")
                            color: "#ffacb7"
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: rmBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.removeSingleMenuEntry(modelData.path)
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            Rectangle {
                implicitWidth: rescanLbl.implicitWidth + 16
                implicitHeight: 34
                radius: theme.radius
                color: rescanMouse.containsMouse ? "#262632" : "#1d1d26"
                border.color: "#323242"
                border.width: 1

                Label {
                    id: rescanLbl
                    anchors.centerIn: parent
                    text: qsTr("Rescan")
                    color: "#c8c8d8"
                    font.pixelSize: 12
                }

                MouseArea {
                    id: rescanMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.scanDuplicateMenuEntries()
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                visible: backend.duplicateMenuCount > 0
                implicitWidth: rmAllLbl.implicitWidth + 20
                implicitHeight: 34
                radius: theme.radius
                color: rmAllMouse.containsMouse ? "#9e2e3e" : "#7d2431"

                Label {
                    id: rmAllLbl
                    anchors.centerIn: parent
                    text: qsTr("Remove All (%1)").arg(backend.duplicateMenuCount)
                    color: "#fff0f2"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: rmAllMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.removeAllDuplicateMenuEntries()
                }
            }

            Rectangle {
                implicitWidth: closeLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: closeMouse.containsMouse ? "#262632" : "#1e1e27"
                border.color: "#30303e"
                border.width: 1

                Label {
                    id: closeLbl
                    anchors.centerIn: parent
                    text: qsTr("Close")
                    color: "#d4d4e2"
                    font.pixelSize: 12
                }

                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dialog.close()
                }
            }
        }
    }
}
