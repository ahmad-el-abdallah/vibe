import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ScrollPage {
    id: page
    readonly property var counts: backend.counts
    readonly property bool roomy: width - margin * 2 > 900
    readonly property var columns: roomy ? ({ port: 654, cpu: 548, memory: 452, time: 346 }) : ({ port: 0, cpu: 0, memory: 436, time: 346 })
    onVisibleChanged: { backend.setLive(visible); if (visible) follow(); else if (window.page !== "logs") backend.stopLogs() }
    Component.onCompleted: if (visible) { backend.setLive(true); follow() }
    function follow() {
        if (backend.running.count === 0) return
        for (let i = 0; i < backend.running.count; ++i) if (backend.running.get(i).path === backend.logPath) return
        let best = 0 // the one with containers says the most
        for (let i = 0; i < backend.running.count; ++i) if (backend.running.get(i).state === "failed" || backend.running.get(i).kind === "compose") { best = i; break }
        backend.showLogs(backend.running.get(best).path)
    }
    Connections { target: backend.running; enabled: page.visible; function onCountChanged() { page.follow() } }

    spacing: 0
    PageHeader {
        width: parent.width
        title: qsTr("Running")
        text: !page.counts.running ? qsTr("Nothing is running") : page.counts.runningMemory ? qsTr("%Ln projects are using %1 of memory", "", page.counts.running).arg(page.counts.runningMemory) : qsTr("%Ln projects are running", "", page.counts.running)
        AppButton { implicitHeight: 34; text: qsTr("Stop all"); visible: (page.counts.running || 0) > 0; onClicked: window.ask("StopAllSheet") }
    }
    Item {
        visible: backend.running.count > 0
        width: parent.width; height: 50
        component Head: Words { property int at; visible: at > 0; color: theme.dim; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -at; bottom: parent.bottom; bottomMargin: 9 } }
        Words { text: qsTr("Project"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.left; leftMargin: 50; bottom: parent.bottom; bottomMargin: 9 } }
        Head { at: page.columns.port; text: qsTr("Port") }
        Head { at: page.columns.cpu; text: qsTr("CPU") }
        Head { at: page.columns.memory; text: qsTr("Memory") }
        Head { at: page.columns.time; text: qsTr("Running for") }
    }
    Repeater {
        model: backend.running
        delegate: Item {
            id: row
            required property var item
            required property int index
            width: parent ? parent.width : 0; height: 56
            readonly property bool busy: backend.busy.includes("run:" + item.path)
            readonly property bool failed: item.state === "failed"
            Accessible.role: Accessible.ListItem
            Accessible.name: item.name + ", " + item.what
            Line { width: parent.width }
            Rectangle { anchors { fill: parent; leftMargin: -12; rightMargin: -12; topMargin: 1 } radius: 7 * theme.round; color: over.hovered ? Qt.alpha(theme.panel, .7) : "transparent" }
            HoverHandler { id: over }
            TapHandler { onTapped: backend.showLogs(row.item.path) }
            Picture { id: pic; picture: row.item.picture; fallback: "folder"; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
            Column {
                spacing: 2
                anchors { left: pic.right; leftMargin: 16; right: parent.right; rightMargin: (page.columns.port || page.columns.memory) + 10; verticalCenter: parent.verticalCenter }
                Words { text: row.item.name; color: theme.foreground; font.weight: Font.Medium; width: parent.width }
                Words { text: row.item.what; color: theme.dim; font.pixelSize: 13; width: parent.width }
            }
            component Cell: Words { property int at; visible: at > 0; font.pixelSize: 13; color: theme.foreground; anchors { left: parent.right; leftMargin: -at; verticalCenter: parent.verticalCenter } }
            Cell { at: page.columns.port; text: row.item.port; font.family: monoFont; color: theme.body }
            Cell { at: page.columns.cpu; text: row.item.cpu }
            Cell { at: page.columns.memory; text: row.item.memory }
            Cell { at: page.columns.time; text: row.item.uptime; color: row.failed ? theme.bad : theme.dim; width: at - buttons.width - 10 }
            Row {
                id: buttons
                spacing: 6
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                AppButton { visible: row.item.canOpen && !row.failed; glyph: "external"; text: qsTr("Open"); Accessible.name: qsTr("Open the app of %1").arg(row.item.name); onClicked: backend.openApp(row.item.path) }
                AppButton { text: row.failed ? qsTr("Start") : qsTr("Restart"); busy: row.busy; enabled: !busy; Accessible.name: text + " " + row.item.name; onClicked: row.failed ? backend.startProject(row.item.path) : backend.restartProject(row.item.path) }
                AppButton { visible: !row.failed; text: qsTr("Stop"); enabled: !row.busy; Accessible.name: text + " " + row.item.name; onClicked: backend.stopProject(row.item.path) }
                AppButton { visible: row.failed; text: qsTr("Logs"); Accessible.name: text + " " + row.item.name; onClicked: backend.showLogs(row.item.path) }
            }
        }
    }
    Repeater {
        model: backend.containers
        delegate: ContainerRow {
            width: parent ? parent.width : 0
            title: qsTr("%1 containers").arg(item.groupTitle)
            wanted: { for (let i = 0; i < backend.running.count; ++i) { const r = backend.running.get(i); if (r.path === item.path && r.kind === "compose") return true } return false }
        }
    }
    Item { width: 1; height: 28; visible: logs.visible }
    LogView { id: logs; width: parent.width; height: Math.max(320, Math.min(460, page.height * .42)); visible: backend.logPath !== "" }

    Item {
        width: parent.width; height: 340
        visible: backend.running.count === 0
        Empty {
            anchors.centerIn: parent
            glyph: "play"
            title: qsTr("Nothing is running")
            text: qsTr("Projects you start show up here with their port, memory and log.")
            AppButton { implicitHeight: 34; text: qsTr("Show projects"); onClicked: window.go("projects") }
        }
    }
}
