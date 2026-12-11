import QtQuick
import QtQuick.Layouts

// Native Omarchy single-line text input (spec/components.md).
Rectangle {
    id: root

    property alias text: input.text
    property string placeholderText: ""
    property bool password: false
    property bool clearable: false
    property alias inputFocus: input.activeFocus
    property int fontSize: theme.fontBody

    signal accepted()
    signal cleared()

    function forceInputFocus() { input.forceActiveFocus() }
    function selectAll() { input.selectAll() }

    readonly property bool hot: fieldHover.containsMouse || input.activeFocus

    implicitHeight: theme.space(32)
    radius: theme.radius
    color: input.activeFocus ? theme.focusFill : (fieldHover.containsMouse ? theme.hoverFill : theme.normalFill)
    border.width: Math.max(1, theme.normalBorderWidth)
    border.color: input.activeFocus ? theme.accentColor : (fieldHover.containsMouse ? theme.hoverBorder : theme.normalBorder)
    clip: true

    Behavior on color { ColorAnimation { duration: theme.duration(120) } }
    Behavior on border.color { ColorAnimation { duration: theme.duration(120) } }

    MouseArea {
        id: fieldHover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.IBeamCursor
        onClicked: input.forceActiveFocus()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: theme.space(10)
        anchors.rightMargin: theme.space(8)
        spacing: theme.space(6)

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Text {
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
                visible: input.text.length === 0 && root.placeholderText.length > 0
                textFormat: Text.PlainText
                text: root.placeholderText
                color: theme.textFaint
                font.family: theme.fontFamily
                font.pixelSize: root.fontSize
                elide: Text.ElideRight
            }

            TextInput {
                id: input
                anchors.fill: parent
                verticalAlignment: TextInput.AlignVCenter
                echoMode: root.password ? TextInput.Password : TextInput.Normal
                color: theme.foreground
                selectionColor: theme.selectionFill
                selectedTextColor: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: root.fontSize
                selectByMouse: true
                activeFocusOnTab: true
                onAccepted: root.accepted()
            }
        }

        Rectangle {
            visible: root.clearable && input.text.length > 0
            implicitWidth: theme.space(20)
            implicitHeight: theme.space(20)
            radius: theme.smallRadius
            color: clearMouse.containsMouse ? theme.hoverFill : "transparent"

            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: "×"
                color: clearMouse.containsMouse ? theme.foreground : theme.textDim
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
            }

            MouseArea {
                id: clearMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    input.text = ""
                    root.cleared()
                    input.forceActiveFocus()
                }
            }
        }
    }
}
