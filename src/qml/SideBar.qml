import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: side
    width: window.narrow ? 60 : 224
    color: theme.side
    readonly property var counts: backend.counts
    readonly property var docker: backend.dockerState
    readonly property var account: backend.account

    Rectangle { width: 1; color: theme.line; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } }

    Flickable {
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: footer.top }
        contentHeight: list.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Column {
            id: list
            x: 10; y: 14
            width: side.width - 21
            spacing: 2
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Pages")
            NavRow { width: parent.width; glyph: "projects"; text: qsTr("Projects"); count: side.counts.projects ? Number(side.counts.projects).toLocaleString(Qt.locale(), "f", 0) : ""; on: (window.page === "projects" && !backend.collection) || window.page === "project"; onClicked: window.go("projects") }
            NavRow { width: parent.width; glyph: "github"; text: "GitHub"; count: side.counts.repos ? Number(side.counts.repos).toLocaleString(Qt.locale(), "f", 0) : ""; on: window.page === "github"; onClicked: window.go("github") }
            NavRow { width: parent.width; glyph: "play"; text: qsTr("Running"); count: side.counts.running ? Number(side.counts.running).toLocaleString(Qt.locale(), "f", 0) : ""; on: window.page === "running"; onClicked: window.go("running") }
            NavRow { width: parent.width; glyph: "threads"; text: qsTr("AI threads"); visible: backend.aiTools.some(t => t.id === "t3"); on: window.page === "threads"; onClicked: window.go("threads") }
            NavRow { width: parent.width; glyph: "cube"; text: qsTr("Containers"); on: window.page === "containers"; onClicked: window.go("containers") }
            NavRow { width: parent.width; glyph: "logs"; text: qsTr("Logs"); on: window.page === "logs"; onClicked: window.go("logs") }
            NavRow { width: parent.width; glyph: "cloud"; text: qsTr("Backups"); count: side.counts.risk ? qsTr("%Ln at risk", "", side.counts.risk) : ""; countColor: theme.warning; on: window.page === "backups"; onClicked: window.go("backups") }

            Item {
                width: parent.width; height: window.narrow ? 14 : 46
                Words { visible: !window.narrow; text: qsTr("Collections"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.left; leftMargin: 10; bottom: parent.bottom; bottomMargin: 6 } }
                IconButton {
                    visible: !window.narrow
                    glyph: "plus"; hint: qsTr("New collection")
                    implicitHeight: 24; implicitWidth: 24
                    opacity: over.hovered || visualFocus ? 1 : 0
                    anchors { right: parent.right; rightMargin: 4; bottom: parent.bottom; bottomMargin: 3 }
                    onClicked: window.ask("CollectionSheet")
                }
                HoverHandler { id: over }
            }
            Repeater {
                model: backend.collections
                delegate: NavRow {
                    id: entry
                    required property var modelData
                    required property int index
                    width: list.width
                    glyph: modelData.icon; text: modelData.name
                    count: modelData.count ? Number(modelData.count).toLocaleString(Qt.locale(), "f", 0) : ""
                    on: window.page === "projects" && backend.collection === modelData.id
                    onClicked: window.go("projects", modelData.id)
                    onPressAndHold: menu.popup()
                    Keys.onMenuPressed: menu.popup(entry, 20, height)
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
                    DropArea {
                        anchors.fill: parent
                        keys: ["project"]
                        onDropped: drop => { backend.putInCollection(drop.source.path, entry.modelData.id); drop.accept() }
                        Rectangle { anchors.fill: parent; visible: parent.containsDrag; radius: 7 * theme.round; color: "transparent"; border.width: 2; border.color: theme.accent }
                    }
                    AppMenu {
                        id: menu
                        implicitWidth: 190
                        entries: [{ text: qsTr("Rename"), glyph: "edit", act: "rename" },
                                  { text: qsTr("Move up"), glyph: "up", act: "up", enabled: entry.index > 0 },
                                  { text: qsTr("Move down"), glyph: "down", act: "down", enabled: entry.index < backend.collections.length - 1 },
                                  { text: qsTr("New collection"), glyph: "plus", act: "new" },
                                  { text: qsTr("Remove collection"), glyph: "close", act: "remove" }]
                        onChosen: e => {
                            if (e.act === "rename") window.ask("CollectionSheet", { collection: entry.modelData })
                            else if (e.act === "new") window.ask("CollectionSheet")
                            else if (e.act === "remove") backend.removeCollection(entry.modelData.id)
                            else backend.moveCollection(entry.modelData.id, e.act === "up" ? -1 : 1)
                        }
                    }
                }
            }
        }
    }

    Column {
        id: footer
        anchors { left: parent.left; right: parent.right; rightMargin: 1; bottom: parent.bottom }
        Item {
            width: parent.width; height: 34
            visible: !window.narrow && side.docker.installed && side.docker.text !== ""
            Words { text: side.docker.text || ""; anchors { left: parent.left; leftMargin: 20; right: dockerButton.left; rightMargin: 6; verticalCenter: parent.verticalCenter } }
            AppButton {
                id: dockerButton
                visible: side.docker.canControl === true
                busy: side.docker.busy === true
                enabled: !busy
                text: side.docker.up ? qsTr("Stop") : qsTr("Start")
                Accessible.name: side.docker.up ? qsTr("Stop %1").arg(side.docker.name) : qsTr("Start %1").arg(side.docker.name)
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                onClicked: side.docker.up ? window.ask("DockerSheet") : backend.setDocker(true)
            }
        }
        Item {
            width: parent.width; height: 32
            visible: !window.narrow
            Words { id: disk; text: qsTr("Disk"); anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter } }
            Words { text: qsTr("%1 free").arg(backend.diskFree); color: theme.dim; anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter } }
        }
        Item { width: 1; height: 10 }
        Line { x: 10; width: parent.width - 20 }
        AbstractButton {
            id: who
            width: parent.width; height: 62
            focusPolicy: Qt.StrongFocus
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: (side.account.login || "GitHub") + ", " + state_.text
            onClicked: accountMenu.popup(who, 10, -accountMenu.height - 2)
            Keys.onReturnPressed: click()
            background: Item { Rectangle { anchors { fill: parent; margins: 7 } radius: 7 * theme.round; color: who.hovered ? theme.panel : "transparent"; FocusRing { corner: 7; shown: who.visualFocus } } }
            contentItem: Item {
                Rectangle {
                    id: face
                    width: 28; height: 28; radius: 14 * theme.round; color: theme.button
                    x: window.mirrored ? parent.width - width - (window.narrow ? 16 : 20) : (window.narrow ? 16 : 20)
                    anchors.verticalCenter: parent.verticalCenter
                    Words { visible: side.account.login !== ""; anchors.centerIn: parent; text: side.account.initials || ""; color: theme.accent; font.pixelSize: 12; font.weight: Font.DemiBold }
                    Glyph { visible: !side.account.login; anchors.centerIn: parent; name: "user"; color: theme.dim }
                }
                Column {
                    visible: !window.narrow
                    anchors { left: face.right; leftMargin: 10; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Words { width: parent.width; text: side.account.login || "GitHub"; color: theme.foreground; font.pixelSize: 13 }
                    Words {
                        id: state_
                        width: parent.width; font.pixelSize: 12; color: side.account.status === "signedOut" || side.account.status === "missing" ? theme.warning : theme.dim
                        text: side.account.status === "checking" ? qsTr("GitHub, connecting") : side.account.status === "connected" ? (side.account.offline ? qsTr("GitHub, offline") : qsTr("GitHub, connected"))
                              : side.account.status === "missing" ? qsTr("GitHub CLI is missing") : qsTr("Not signed in")
                    }
                }
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            AppMenu {
                id: accountMenu
                implicitWidth: 250
                entries: {
                    const list = []
                    const others = (side.account.accounts || []).filter(a => a !== side.account.login)
                    for (const name of others) list.push({ text: qsTr("Switch to %1").arg(name), glyph: "user", act: "switch", name: name })
                    if (side.account.status === "connected") {
                        list.push({ text: qsTr("Add another account"), glyph: "plus", act: "add" })
                        list.push({ text: qsTr("Sign out"), glyph: "right", act: "out" })
                    } else if (side.account.status === "signedOut" || side.account.status === "missing") {
                        list.push({ text: qsTr("Connect GitHub"), glyph: "github", act: "add" })
                    }
                    list.push({ text: qsTr("Settings"), glyph: "settings", act: "settings" })
                    list.push({ text: qsTr("Keyboard shortcuts"), glyph: "menu", act: "keys" })
                    return list
                }
                onChosen: e => {
                    if (e.act === "switch") backend.switchAccount(e.name)
                    else if (e.act === "add") window.ask("SignInSheet")
                    else if (e.act === "out") window.ask("SignOutSheet")
                    else if (e.act === "settings") window.go("settings")
                    else window.ask("ShortcutsSheet")
                }
            }
        }
    }
}
