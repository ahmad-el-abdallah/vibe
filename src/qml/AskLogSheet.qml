import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
Sheet {
    id: sheet
    property string path
    property string tool: backend.aiTool
    title: qsTr("Ask AI about this error"); sheetWidth: 760
    Component.onCompleted: area.text = backend.errorQuestion()
    Connections { target: backend; function onAsked() { sheet.close() } }
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("This is what will be sent. Passwords and keys that Vibe recognised are hidden, but read it before you send it.") }
    Rectangle {
        Layout.fillWidth: true; implicitHeight: 320; radius: 7 * theme.round; color: theme.code; border.color: area.activeFocus ? theme.accent : theme.line
        ScrollView { anchors { fill: parent; margins: 4 } AppArea { id: area; framed: false; font.family: monoFont; font.pixelSize: 12; Accessible.name: qsTr("Message") } }
    }
    RowLayout {
        Words { text: qsTr("Send to"); color: theme.dim; font.pixelSize: 13 }
        Dropdown { value: sheet.tool; options: backend.aiTools.map(t => ({ text: t.name, value: t.id })); onPicked: v => sheet.tool = v }
    }
    SheetButtons { confirm: qsTr("Send"); glyph: "up"; busy: backend.busy.includes("ask"); ready: area.text.trim() !== ""; onCancelled: sheet.close(); onConfirmed: { backend.ask(sheet.path, sheet.tool, area.text, "", false); if (backend.demo) sheet.close() } }
}
