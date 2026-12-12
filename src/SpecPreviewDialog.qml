import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Dialog {
    id: dialog
    modal: true
    dim: true
    padding: 0
    width: Math.min(parent ? parent.width - 48 : 720, 720)
    height: Math.min(parent ? parent.height - 48 : 580, 580)
    closePolicy: Popup.CloseOnEscape

    property string targetId: ""
    property string titleLabel: ""
    property bool editable: false
    property var lintReport: null

    function openForInstalledApp(app) {
        if (!app || !app.id)
            return
        targetId = app.id
        titleLabel = qsTr("RPM .spec · %1").arg(app.displayName || app.name || "")
        editable = true
        specEditor.text = backend.readAppSpec(app.id)
        lintReport = backend.lintAppPackage(app.id)
        open()
    }

    function openPreview(item, installMode, menuCategory) {
        if (!item)
            return
        targetId = ""
        titleLabel = qsTr("RPM .spec Preview · %1").arg(item.displayName || item.name || "")
        editable = false
        specEditor.text = backend.previewSpecForItem(item, installMode, menuCategory)
        lintReport = null
        open()
    }

    background: Rectangle { color: "transparent"; radius: theme.radiusLg }

    Overlay.modal: Rectangle {
        color: theme.scrim
    }

    contentItem: PromptCard {
        title: dialog.titleLabel
        subtitle: dialog.editable ? qsTr("Edit the Fedora RPM .spec and validate with rpmlint.") : qsTr("Generated Fedora RPM .spec preview.")
        iconName: "file_code"
        role: "primary"
        onCloseRequested: dialog.close()

        RowLayout {
            Layout.fillWidth: true
            visible: dialog.lintReport !== null
            spacing: 8

            ModernBadge {
                role: (dialog.lintReport && dialog.lintReport.errors && dialog.lintReport.errors.length > 0)
                      ? "danger"
                      : ((dialog.lintReport && dialog.lintReport.warnings && dialog.lintReport.warnings.length > 0) ? "warning" : "success")
                iconName: (dialog.lintReport && dialog.lintReport.errors && dialog.lintReport.errors.length > 0)
                          ? "warning"
                          : "circle_check"
                text: {
                    if (!dialog.lintReport) return ""
                    const e = dialog.lintReport.errors ? dialog.lintReport.errors.length : 0
                    const w = dialog.lintReport.warnings ? dialog.lintReport.warnings.length : 0
                    if (e > 0) return qsTr("%1 errors, %2 warnings").arg(e).arg(w)
                    if (w > 0) return qsTr("0 errors, %1 warnings").arg(w)
                    return qsTr("Lint passed")
                }
            }
            Item { Layout.fillWidth: true }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: theme.radiusMd
            color: theme.inputBg
            border.color: theme.inputBorder
            border.width: 1

            ScrollView {
                anchors.fill: parent
                anchors.margins: 10
                clip: true

                TextArea {
                    id: specEditor
                    readOnly: !dialog.editable
                    color: theme.text
                    font.family: "monospace"
                    font.pixelSize: 12
                    wrapMode: TextArea.NoWrap
                    selectByMouse: true
                    background: null
                }
            }
        }

        Rectangle {
            visible: dialog.lintReport !== null && Boolean(dialog.lintReport.rawOutput)
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(116, lintScroll.contentHeight + 18)
            radius: theme.radiusMd
            color: theme.surfaceAlt
            border.color: theme.border
            border.width: 1

            ScrollView {
                id: lintScroll
                anchors.fill: parent
                anchors.margins: 8
                clip: true

                Label {
                    width: lintScroll.availableWidth
                    text: dialog.lintReport ? (dialog.lintReport.rawOutput || "") : ""
                    color: theme.textMuted
                    font.family: "monospace"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ModernButton {
                visible: dialog.editable && dialog.targetId.length > 0
                text: qsTr("Run Lint (rpmlint)")
                variant: "outline"
                iconName: "shield"
                onClicked: dialog.lintReport = backend.lintAppPackage(dialog.targetId)
            }

            Item { Layout.fillWidth: true }

            ModernButton {
                visible: dialog.editable && dialog.targetId.length > 0
                text: qsTr("Save & Re-Lint")
                variant: "filled"
                role: "primary"
                iconName: "check"
                onClicked: {
                    if (backend.saveAppSpec(dialog.targetId, specEditor.text))
                        dialog.lintReport = backend.lintAppPackage(dialog.targetId)
                }
            }

            ModernButton {
                text: qsTr("Close")
                variant: "outline"
                onClicked: dialog.close()
            }
        }
    }
}
