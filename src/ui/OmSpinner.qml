import QtQuick

// Native Omarchy flat spinner respecting theme.reduceMotion.
Item {
    id: root

    property bool running: true
    property int size: theme.space(14)
    property color color: theme.accentColor

    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: theme.track
    }

    Rectangle {
        width: Math.max(4, Math.round(parent.width * 0.36))
        height: width
        radius: width / 2
        color: root.color
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: -1
    }

    RotationAnimator on rotation {
        from: 0
        to: 360
        duration: 900
        loops: Animation.Infinite
        running: root.running && root.visible && !theme.reduceMotion
    }
}
