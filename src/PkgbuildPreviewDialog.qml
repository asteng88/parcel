import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: theme.space(18)
    width: Math.min(parent ? parent.width - 48 : 680, 680)
    height: Math.min(parent ? parent.height - 48 : 560, 560)
    closePolicy: Popup.CloseOnEscape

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
        spacing: theme.space(10)

        RowLayout {
            Layout.fillWidth: true
            spacing: theme.space(8)
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: dialog.titleLabel
                color: theme.foreground
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.bold: true
                elide: Text.ElideRight
            }
            OmBadge {
                visible: dialog.lintReport !== null
                tone: (dialog.lintReport && dialog.lintReport.errors && dialog.lintReport.errors.length > 0)
                      ? "urgent"
                      : ((dialog.lintReport && dialog.lintReport.warnings && dialog.lintReport.warnings.length > 0) ? "warning" : "success")
                text: {
                    if (!dialog.lintReport) return ""
                    const e = dialog.lintReport.errors ? dialog.lintReport.errors.length : 0
                    const w = dialog.lintReport.warnings ? dialog.lintReport.warnings.length : 0
                    if (e > 0) return qsTr("%1 errors, %2 warnings").arg(e).arg(w)
                    if (w > 0) return qsTr("0 errors, %1 warnings").arg(w)
                    return qsTr("Lint passed")
                }
            }
        }

        // Editable / scrollable PKGBUILD text area
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: theme.radius
            color: theme.darkBackground
            border.color: theme.track
            border.width: 1

            ScrollView {
                anchors.fill: parent
                anchors.margins: theme.space(8)
                clip: true
                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                TextArea {
                    id: pbEditor
                    readOnly: !dialog.editable
                    color: theme.foreground
                    selectionColor: theme.selectionFill
                    selectedTextColor: theme.foreground
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontBody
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
            Layout.preferredHeight: Math.min(110, lintScroll.contentHeight + theme.space(16))
            radius: theme.radius
            color: theme.normalFill
            border.color: theme.track
            border.width: 1

            ScrollView {
                id: lintScroll
                anchors.fill: parent
                anchors.margins: theme.space(8)
                clip: true
                ScrollBar.vertical: OmScrollBar { policy: ScrollBar.AsNeeded }

                Text {
                    width: lintScroll.availableWidth
                    textFormat: Text.PlainText
                    text: dialog.lintReport ? (dialog.lintReport.rawOutput || "") : ""
                    color: theme.textDim
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: theme.space(8)

            OmButton {
                visible: dialog.editable && dialog.targetId.length > 0
                compact: true
                text: qsTr("Run Lint (namcap)")
                onClicked: dialog.lintReport = backend.lintAppPackage(dialog.targetId)
            }

            Item { Layout.fillWidth: true }

            OmButton {
                visible: dialog.editable && dialog.targetId.length > 0
                primary: true
                compact: true
                text: qsTr("Save & Re-Lint")
                onClicked: {
                    if (backend.saveAppPkgbuild(dialog.targetId, pbEditor.text))
                        dialog.lintReport = backend.lintAppPackage(dialog.targetId)
                }
            }

            OmButton {
                compact: true
                text: qsTr("Close")
                onClicked: dialog.close()
            }
        }
    }
}
