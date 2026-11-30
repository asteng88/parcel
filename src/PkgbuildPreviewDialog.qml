import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    width: Math.min(parent ? parent.width - 48 : 680, 680)
    height: Math.min(parent ? parent.height - 48 : 560, 560)
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius

    property string targetId: ""
    property string titleLabel: ""
    property bool editable: false
    property var lintReport: null

    function openForInstalledApp(app) {
        if (!app || !app.id)
            return
        targetId = app.id
        titleLabel = qsTr("PKGBUILD · %1").arg(app.displayName || app.name || "")
        editable = true
        pbEditor.text = backend.readAppPkgbuild(app.id)
        lintReport = backend.lintAppPackage(app.id)
        open()
    }

    function openPreview(item, installMode, menuCategory) {
        if (!item)
            return
        targetId = ""
        titleLabel = qsTr("PKGBUILD Preview · %1").arg(item.displayName || item.name || "")
        editable = false
        pbEditor.text = backend.previewPkgbuildForItem(item, installMode, menuCategory)
        lintReport = null
        open()
    }

    background: Rectangle {
        radius: theme.radius
        color: "#16161c"
        border.color: "#2e2e3b"
        border.width: 1
    }

    contentItem: ColumnLayout {
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: dialog.titleLabel
                color: "#f4f4f8"
                font.pixelSize: 16
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Rectangle {
                visible: dialog.lintReport !== null
                implicitWidth: lintBadgeLbl.implicitWidth + 12
                implicitHeight: 20
                radius: Math.min(4, theme.radius)
                color: (dialog.lintReport && dialog.lintReport.errors && dialog.lintReport.errors.length > 0)
                       ? "#3a1e24"
                       : ((dialog.lintReport && dialog.lintReport.warnings && dialog.lintReport.warnings.length > 0) ? "#2d2616" : "#1c2e20")
                Label {
                    id: lintBadgeLbl
                    anchors.centerIn: parent
                    text: {
                        if (!dialog.lintReport) return ""
                        const e = dialog.lintReport.errors ? dialog.lintReport.errors.length : 0
                        const w = dialog.lintReport.warnings ? dialog.lintReport.warnings.length : 0
                        if (e > 0) return qsTr("%1 errors, %2 warnings").arg(e).arg(w)
                        if (w > 0) return qsTr("0 errors, %1 warnings").arg(w)
                        return qsTr("Lint passed")
                    }
                    color: (dialog.lintReport && dialog.lintReport.errors && dialog.lintReport.errors.length > 0)
                           ? "#f29ba7"
                           : ((dialog.lintReport && dialog.lintReport.warnings && dialog.lintReport.warnings.length > 0) ? "#e6c878" : "#8ce09b")
                    font.pixelSize: 10
                    font.weight: Font.Bold
                }
            }
        }

        // Editable / scrollable PKGBUILD text area
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Math.min(6, theme.radius)
            color: "#0e0e13"
            border.color: "#262634"
            border.width: 1

            ScrollView {
                anchors.fill: parent
                anchors.margins: 8
                clip: true

                TextArea {
                    id: pbEditor
                    readOnly: !dialog.editable
                    color: "#d4dcf0"
                    font.family: "monospace"
                    font.pixelSize: 12
                    wrapMode: TextArea.NoWrap
                    selectByMouse: true
                    background: null
                }
            }
        }

        // Lint findings summary (when available)
        Rectangle {
            visible: dialog.lintReport !== null && Boolean(dialog.lintReport.rawOutput)
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(110, lintScroll.contentHeight + 16)
            radius: Math.min(6, theme.radius)
            color: "#121218"
            border.color: "#262634"
            border.width: 1

            ScrollView {
                id: lintScroll
                anchors.fill: parent
                anchors.margins: 8
                clip: true

                Label {
                    width: lintScroll.availableWidth
                    text: dialog.lintReport ? (dialog.lintReport.rawOutput || "") : ""
                    color: "#a8b0c8"
                    font.family: "monospace"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                visible: dialog.editable && dialog.targetId.length > 0
                implicitWidth: reLintLbl.implicitWidth + 16
                implicitHeight: 34
                radius: theme.radius
                color: reLintMouse.containsMouse ? "#282834" : "#1d1d26"
                border.color: "#323242"
                border.width: 1

                Label {
                    id: reLintLbl
                    anchors.centerIn: parent
                    text: qsTr("Run Lint (namcap)")
                    color: "#d4d8ec"
                    font.pixelSize: 12
                }

                MouseArea {
                    id: reLintMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dialog.lintReport = backend.lintAppPackage(dialog.targetId)
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                visible: dialog.editable && dialog.targetId.length > 0
                implicitWidth: savePbLbl.implicitWidth + 20
                implicitHeight: 34
                radius: theme.radius
                color: theme.accent
                opacity: savePbMouse.containsMouse ? 0.9 : 1.0

                Label {
                    id: savePbLbl
                    anchors.centerIn: parent
                    text: qsTr("Save & Re-Lint")
                    color: theme.accentForeground
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: savePbMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (backend.saveAppPkgbuild(dialog.targetId, pbEditor.text))
                            dialog.lintReport = backend.lintAppPackage(dialog.targetId)
                    }
                }
            }

            Rectangle {
                implicitWidth: closePbLbl.implicitWidth + 24
                implicitHeight: 34
                radius: theme.radius
                color: closePbMouse.containsMouse ? "#262632" : "#1e1e27"
                border.color: "#30303e"
                border.width: 1

                Label {
                    id: closePbLbl
                    anchors.centerIn: parent
                    text: qsTr("Close")
                    color: "#d4d4e2"
                    font.pixelSize: 12
                }

                MouseArea {
                    id: closePbMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dialog.close()
                }
            }
        }
    }
}
