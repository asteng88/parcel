import QtQuick
import QtQuick.Controls

// Native Omarchy Dropdown (spec/components.md).
// Replaces platform/Material ComboBox with foreground-glass trigger and [popups] menu surface.
Item {
    id: root

    property var model: []
    property string currentValue: ""
    property bool updateOnSelect: true
    readonly property bool popupOpen: popup.opened

    signal activated(string value)

    implicitWidth: theme.space(220)
    implicitHeight: theme.space(30)

    Rectangle {
        id: trigger
        anchors.fill: parent
        radius: theme.radius
        opacity: root.enabled ? 1.0 : 0.45
        color: (trigger.activeFocus || popup.opened) ? theme.focusFill
             : triggerMouse.containsMouse ? theme.hoverFill
             : theme.normalFill
        border.width: Math.max(1, theme.normalBorderWidth)
        border.color: (trigger.activeFocus || popup.opened) ? theme.accentColor
                    : triggerMouse.containsMouse ? theme.hoverBorder
                    : theme.normalBorder

        activeFocusOnTab: root.enabled

        Behavior on color { ColorAnimation { duration: theme.duration(120) } }
        Behavior on border.color { ColorAnimation { duration: theme.duration(120) } }

        Keys.onPressed: function(event) {
            if (!root.enabled) return
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space || event.key === Qt.Key_Down || event.text === "j") {
                popup.opened ? popup.close() : popup.open()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape && popup.opened) {
                popup.close()
                event.accepted = true
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: chevron.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: theme.space(10)
            anchors.rightMargin: theme.space(6)
            textFormat: Text.PlainText
            text: root.currentValue
            color: root.enabled ? theme.foreground : theme.textFaint
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBody
            elide: Text.ElideRight
        }

        Text {
            id: chevron
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: theme.space(10)
            textFormat: Text.PlainText
            text: popup.opened ? "▴" : "▾"
            color: theme.textDim
            font.family: theme.fontFamily
            font.pixelSize: theme.fontBody
        }

        MouseArea {
            id: triggerMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: root.enabled
            cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: {
                trigger.forceActiveFocus()
                popup.opened ? popup.close() : popup.open()
            }
        }

        Popup {
            id: popup
            x: 0
            y: trigger.height + theme.space(2)
            width: trigger.width
            closePolicy: Popup.CloseOnPressOutsideParent | Popup.CloseOnEscape
            padding: theme.space(4)
            focus: true

            implicitHeight: Math.min(root.model.length * theme.space(28) + Math.max(0, root.model.length - 1) * theme.space(2),
                                     theme.space(28) * 8 + 7 * theme.space(2)) + topPadding + bottomPadding

            background: Rectangle {
                radius: theme.radius
                color: theme.popupBackground
                border.width: Math.max(1, theme.normalBorderWidth)
                border.color: theme.popupBorder
            }

            onOpened: {
                optionList.currentIndex = Math.max(0, root.model.indexOf(root.currentValue))
                optionList.forceActiveFocus()
            }

            contentItem: ListView {
                id: optionList
                clip: true
                spacing: theme.space(2)
                boundsBehavior: Flickable.StopAtBounds
                model: root.model
                implicitHeight: contentHeight
                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                Keys.priority: Keys.BeforeItem
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Escape) {
                        popup.close()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Down || event.text === "j") {
                        optionList.currentIndex = Math.min(root.model.length - 1, optionList.currentIndex + 1)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Up || event.text === "k") {
                        optionList.currentIndex = Math.max(0, optionList.currentIndex - 1)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        optionList.commitSelection()
                        event.accepted = true
                    }
                }

                function commitSelection() {
                    if (currentIndex < 0 || currentIndex >= root.model.length)
                        return
                    const val = String(root.model[currentIndex])
                    if (root.updateOnSelect)
                        root.currentValue = val
                    root.activated(val)
                    popup.close()
                }

                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    readonly property bool isCurrent: index === optionList.currentIndex
                    readonly property bool isSelected: String(modelData) === root.currentValue

                    width: optionList.width
                    height: theme.space(28)
                    radius: theme.smallRadius
                    color: isCurrent ? theme.hoverFill : "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.right: checkMark.left
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: theme.space(8)
                        anchors.rightMargin: theme.space(6)
                        textFormat: Text.PlainText
                        text: String(modelData)
                        color: isSelected ? theme.selectedText : theme.foreground
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        font.bold: isSelected
                        elide: Text.ElideRight
                    }

                    Text {
                        id: checkMark
                        visible: isSelected
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.rightMargin: theme.space(8)
                        textFormat: Text.PlainText
                        text: "✓"
                        color: theme.accentColor
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBodySmall
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onPositionChanged: optionList.currentIndex = index
                        onClicked: {
                            optionList.currentIndex = index
                            optionList.commitSelection()
                        }
                    }
                }
            }
        }
    }
}
