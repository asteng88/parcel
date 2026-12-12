import QtQuick

Item {
    id: root
    property string name: ""
    property int size: 16
    property color color: theme.text
    property color accentColor: theme.accent

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Image {
        anchors.fill: parent
        source: root.name.length > 0 ? theme.iconUrl(root.name, root.color.toString(), root.accentColor.toString()) : ""
        sourceSize.width: Math.max(16, Math.round(root.size * 2))
        sourceSize.height: Math.max(16, Math.round(root.size * 2))
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        asynchronous: false
        visible: root.name.length > 0
    }
}
