import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Sends a task to the AI tool, in this project.
Rectangle {
    id: box
    property var project: ({})
    property string branch
    property bool worktree: false
    property string tool: backend.aiTool
    readonly property bool sending: backend.busy.includes("ask")
    readonly property bool t3: tool === "t3"
    implicitHeight: body.implicitHeight + 28
    radius: 8 * theme.round
    color: theme.panel
    border.color: area.activeFocus ? theme.accent : theme.outline
    function send() { if (area.text.trim() && !sending) backend.ask(project.path, tool, area.text, branch || project.branch || "", worktree && t3) }
    Connections { target: backend; function onAsked() { area.text = "" } }
    onProjectChanged: if (project.path !== last) { last = project.path || ""; branch = ""; worktree = false; area.text = "" }
    property string last

    ColumnLayout {
        id: body
        anchors { fill: parent; margins: 14 }
        spacing: 8
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(180, Math.max(30, area.implicitHeight))
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            AppArea {
                id: area
                framed: false
                leftPadding: 2; topPadding: 0
                font.pixelSize: 15
                placeholderText: qsTr("Ask AI to change something in %1").arg(box.project.name || "")
                Keys.onReturnPressed: event => { if (event.modifiers & Qt.ShiftModifier) event.accepted = false; else box.send() }
            }
        }
        Item {
            Layout.fillWidth: true
            implicitHeight: 28
            Row {
                anchors.left: parent.left
                spacing: 8
                Dropdown { value: box.tool; options: backend.aiTools.map(t => ({ text: t.name, value: t.id })); onPicked: v => { box.tool = v; backend.setAiTool(v) } }
                Dropdown { visible: (box.project.branches || []).length > 0; value: box.branch || box.project.branch; options: (box.project.branches || []).map(b => ({ text: b, value: b })); onPicked: v => { box.branch = v; if (v !== box.project.branch && box.t3) box.worktree = true } }
                AppButton {
                    visible: box.t3 && box.project.git === true
                    flat: !box.worktree; font.weight: Font.Normal
                    glyph: box.worktree ? "check" : ""
                    text: qsTr("New worktree")
                    hint: qsTr("Works on a copy, so your own files stay as they are")
                    Accessible.checkable: true; Accessible.checked: box.worktree
                    onClicked: box.worktree = !box.worktree
                }
            }
            AppButton { anchors.right: parent.right; primary: true; glyph: "up"; busy: box.sending; enabled: area.text.trim() !== "" && !busy; opacity: 1; text: box.t3 ? qsTr("Start thread") : qsTr("Open in terminal"); onClicked: box.send() }
        }
    }
}
