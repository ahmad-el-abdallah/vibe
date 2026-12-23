import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string path
    readonly property var move: backend.move
    readonly property bool moving: move.state === "moving"
    title: qsTr("Move %1 into Vibe?").arg(move.name || "")
    closePolicy: moving ? Sheet.NoAutoClose : Sheet.CloseOnEscape
    Component.onCompleted: backend.prepareMove(path)
    onClosed: if (!moving) backend.cancelMove()
    Connections { target: backend; function onMoveChanged() { if (backend.move.path === undefined) sheet.close() } }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 68; radius: 7 * theme.round; color: theme.background
        Column {
            anchors { left: parent.left; right: parent.right; margins: 14; verticalCenter: parent.verticalCenter }
            spacing: 6
            Repeater {
                model: [{ name: qsTr("From"), path: sheet.move.from }, { name: qsTr("To"), path: sheet.move.toPlace }]
                delegate: Row { required property var modelData; Words { width: 60; text: modelData.name; color: theme.dim } Words { text: modelData.path || ""; color: theme.foreground; font.family: monoFont; font.pixelSize: 13; width: sheet.width - 150; elide: Text.ElideMiddle } }
            }
        }
    }
    Words { visible: sheet.move.state === "checking"; text: qsTr("Checking what uses this folder"); color: theme.dim }
    Column {
        Layout.fillWidth: true
        Repeater {
            model: sheet.move.findings || []
            delegate: Item {
                id: finding
                required property var modelData
                width: parent.width; height: words.implicitHeight + 22
                Line { width: parent.width }
                Glyph { id: mark; name: finding.modelData.level === 0 ? "check" : "warning"; color: finding.modelData.level === 0 ? theme.good : finding.modelData.level === 1 ? theme.warning : theme.bad; anchors { left: parent.left; top: parent.top; topMargin: 12 } }
                Column {
                    id: words
                    anchors { left: mark.right; leftMargin: 14; right: parent.right; top: parent.top; topMargin: 11 }
                    spacing: 3
                    Words { width: parent.width; text: finding.modelData.title; color: finding.modelData.level === 2 ? theme.bad : theme.foreground; wrapMode: Text.Wrap }
                    Words { width: parent.width; visible: text !== ""; text: finding.modelData.detail; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; maximumLineCount: 4 }
                }
            }
        }
        Line { width: parent.width; visible: (sheet.move.findings || []).length > 0 }
    }
    AppButton { visible: sheet.move.canStop === true; text: qsTr("Stop it first"); glyph: "stop"; onClicked: backend.stopForMove() }
    Row {
        spacing: 9
        Toggle { id: link; on: true; enabled: !sheet.moving; text: linkText.text; anchors.verticalCenter: parent.verticalCenter; onClicked: on = !on }
        Words { id: linkText; text: qsTr("Leave a link at the old path, so other tools keep working"); color: theme.foreground; width: sheet.width - 100; wrapMode: Text.Wrap }
    }
    Words { visible: (sheet.move.error || "") !== ""; text: sheet.move.error || ""; color: theme.bad; wrapMode: Text.Wrap; Layout.fillWidth: true }
    SheetButtons {
        note: sheet.moving ? (sheet.move.step || qsTr("Moving")) : sheet.move.blocked ? qsTr("Vibe does not move a folder that is in use") : qsTr("You can undo the move afterwards")
        cancel: sheet.moving ? qsTr("Cancel") : qsTr("Leave it there"); confirm: qsTr("Move to Vibe")
        busy: sheet.moving; ready: sheet.move.state === "ready" && !sheet.move.blocked
        onCancelled: sheet.moving ? backend.cancelMove() : sheet.close()
        onConfirmed: { backend.startMove(link.on); if (backend.demo) sheet.close() }
    }
}
