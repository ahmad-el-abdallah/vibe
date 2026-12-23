import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page
    readonly property real margin: width > 700 ? 28 : 18
    // Every project that has something to say.
    readonly property var choices: {
        const list = []
        backend.running.count
        for (let i = 0; i < backend.running.count; ++i) list.push({ text: backend.running.get(i).name, value: backend.running.get(i).path })
        for (let i = 0; i < backend.projects.count; ++i) { const p = backend.projects.get(i); if (p.canOpen && !list.some(c => c.value === p.path)) list.push({ text: p.name, value: p.path }) }
        const hero = backend.hero
        if (hero.canOpen && !list.some(c => c.value === hero.path)) list.push({ text: hero.name, value: hero.path })
        if (backend.logPath && !list.some(c => c.value === backend.logPath)) list.push({ text: backend.logPath.startsWith("container:") ? qsTr("One container") : backend.logPath.split("/").pop(), value: backend.logPath })
        return list
    }
    onVisibleChanged: if (visible) follow(); else if (window.page !== "running") backend.stopLogs()
    Component.onCompleted: if (visible) follow()
    function follow() { if (!backend.logPath && choices.length) backend.showLogs(choices[0].value) }

    PageHeader {
        id: head
        x: page.margin; y: 24; width: parent.width - page.margin * 2
        title: qsTr("Logs")
        text: page.choices.length ? (backend.logs.running || backend.demo ? qsTr("Live, the newest line is at the bottom") : qsTr("Not running now")) : ""
        Dropdown { visible: page.choices.length > 0; implicitHeight: 34; value: backend.logPath; options: page.choices; onPicked: v => backend.showLogs(v) }
    }
    LogView {
        visible: page.choices.length > 0
        titled: false
        anchors { top: head.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom; margins: page.margin; bottomMargin: 24 }
    }
    Empty {
        visible: page.choices.length === 0
        anchors.centerIn: parent
        glyph: "logs"; title: qsTr("No logs yet")
        text: qsTr("Start a project, and its log shows up here as it is written.")
    }
}
