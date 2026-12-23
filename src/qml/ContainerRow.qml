import QtQuick
import QtQuick.Controls.Basic

// One container; the first of a project also carries the project's name and
// what can be done with all of them.
Item {
    id: row
    required property var item
    required property int index
    property string title: item.groupTitle
    property bool wanted: true
    property bool numbers: false
    readonly property bool first: index === 0 || backend.containers.count === 0 || (backend.containers.get(index - 1) || {}).group !== item.group
    readonly property bool busy: backend.busy.includes("run:" + item.path)
    readonly property bool wide: width > 860
    signal logs(string id)

    visible: wanted
    height: wanted ? 38 + (first ? 68 : 0) : 0

    Item {
        visible: row.first
        width: parent.width; height: 68
        Heading { text: row.title; font.pixelSize: 16; anchors { left: parent.left; right: groupButtons.left; rightMargin: 12; bottom: parent.bottom; bottomMargin: 12 } }
        Row {
            id: groupButtons
            visible: row.item.compose
            spacing: 8
            anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 8 }
            readonly property bool up: { backend.containers.count; for (let i = row.index; i < backend.containers.count; ++i) { const c = backend.containers.get(i); if (c.group !== row.item.group) break; if (c.running) return true } return false }
            AppButton { visible: !groupButtons.up; glyph: "play"; text: qsTr("Start"); busy: row.busy; enabled: !busy; Accessible.name: text + " " + row.item.groupTitle; onClicked: backend.startProject(row.item.path) }
            AppButton { visible: groupButtons.up; text: qsTr("Restart"); busy: row.busy; enabled: !busy; Accessible.name: text + " " + row.item.groupTitle; onClicked: backend.composeAction(row.item.path, "restart") }
            AppButton { text: qsTr("Rebuild"); enabled: !row.busy; hint: qsTr("Builds the images again and starts them. Volumes are kept."); onClicked: backend.composeAction(row.item.path, "rebuild") }
            AppButton { visible: groupButtons.up && row.numbers; text: qsTr("Stop"); enabled: !row.busy; Accessible.name: text + " " + row.item.groupTitle; onClicked: backend.composeAction(row.item.path, "stop") }
        }
    }
    Item {
        width: parent.width; height: 38
        anchors.bottom: parent.bottom
        Accessible.role: Accessible.ListItem
        Accessible.name: row.item.service + ", " + row.item.status
        Line { width: parent.width }
        HoverHandler { id: over }
        Rectangle { anchors { fill: parent; leftMargin: -8; rightMargin: -8; topMargin: 1 } radius: 6 * theme.round; color: over.hovered ? Qt.alpha(theme.panel, .7) : "transparent" }
        Dot { id: dot; level: row.item.state === "restarting" || row.item.level === 1 ? 1 : row.item.level === 2 ? 2 : row.item.running ? 3 : 0; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
        Words { text: row.item.service; color: theme.foreground; font.pixelSize: 13; x: window.mirrored ? parent.width - 30 - width : 30; width: Math.min(implicitWidth, row.wide ? 184 : 200); anchors.verticalCenter: parent.verticalCenter }
        Words { visible: row.wide; text: row.item.image; color: theme.dim; font.pixelSize: 13; x: window.mirrored ? parent.width - 226 - width : 226; width: Math.min(implicitWidth, parent.width - 226 - 510); anchors.verticalCenter: parent.verticalCenter }
        Words { visible: row.wide && row.numbers; text: [row.item.cpu, row.item.memory].filter(t => t).join("   "); color: theme.body; font.pixelSize: 13; anchors { right: parent.right; rightMargin: 415; verticalCenter: parent.verticalCenter } }
        Words { visible: row.wide; text: row.item.port; font.family: monoFont; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -400; verticalCenter: parent.verticalCenter } }
        Words { text: row.item.status; font.pixelSize: 13; color: row.item.level === 2 ? theme.bad : row.item.running ? theme.body : theme.dim; anchors { left: parent.right; leftMargin: -296; right: tools.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
        Row {
            id: tools
            visible: row.item.id !== ""
            anchors { right: parent.right; rightMargin: -6; verticalCenter: parent.verticalCenter }
            IconButton { glyph: "logs"; hint: qsTr("Logs of %1").arg(row.item.service); onClicked: { if (row.item.path) backend.showLogs(row.item.path, row.item.service); else backend.showContainerLogs(row.item.id); row.logs(row.item.id) } }
            IconButton { id: more; glyph: "more"; hint: qsTr("More for %1").arg(row.item.service); onClicked: menu.popup(more, more.width - menu.width, more.height + 2) }
        }
        AppMenu {
            id: menu
            implicitWidth: 200
            entries: (row.item.running ? [{ text: qsTr("Restart"), glyph: "restart", act: "restart" }, { text: qsTr("Stop"), glyph: "stop", act: "stop" }] : [{ text: qsTr("Start"), glyph: "play", act: "start" }])
                     .concat(row.item.port ? [{ text: qsTr("Open in browser"), glyph: "external", act: "open" }] : [], [{ text: qsTr("Copy name"), glyph: "copy", act: "copy" }])
            onChosen: e => e.act === "copy" ? backend.copy(row.item.service) : e.act === "open" ? backend.openUrl("http://localhost" + row.item.port) : backend.containerAction(row.item.id, e.act)
        }
    }
}
