import QtQuick
import QtQuick.Controls.Basic

Item {
    id: row
    required property var item
    required property int index
    property real margin
    property int statusWidth
    property int languageWidth
    property int pushedWidth
    property var view
    readonly property bool here: item.status === "vibe" || item.status === "elsewhere"
    readonly property bool cloning: item.status === "cloning" || item.status === "queued"
    readonly property int buttons: ListView.isCurrentItem ? Qt.StrongFocus : Qt.ClickFocus
    function openMenu() { menu.popup(more, more.width - menu.width, more.height + 2) }

    height: 52
    Accessible.role: Accessible.ListItem
    Accessible.name: item.name + ", " + where.text + (item.description ? ", " + item.description : "")

    Rectangle {
        anchors { fill: parent; leftMargin: row.margin - 12; rightMargin: row.margin - 12; topMargin: 1 }
        radius: 7 * theme.round
        color: row.cloning ? theme.panel : over.hovered ? Qt.alpha(theme.panel, .7) : "transparent"
        FocusRing { corner: 7; anchors.margins: 0; shown: row.view.keyboard === true && row.ListView.isCurrentItem }
    }
    HoverHandler { id: over }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: { row.view.currentIndex = row.index; menu.popup() } }
    TapHandler { onDoubleTapped: if (row.here) window.go("project", row.item.path) }
    Line { anchors { left: parent.left; right: parent.right; leftMargin: row.margin; rightMargin: row.margin; top: parent.top } }

    Item {
        anchors { fill: parent; leftMargin: row.margin; rightMargin: row.margin }
        Picture { id: pic; picture: row.item.picture; fallback: "branch"; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
        Item {
            id: text
            anchors { left: pic.right; leftMargin: 16; right: parent.right; rightMargin: row.statusWidth + row.pushedWidth + row.languageWidth + 14; top: parent.top; bottom: parent.bottom }
            Row {
                id: name
                y: row.item.description ? 7 : 16
                width: parent.width
                spacing: 9
                Words { text: row.item.name; color: theme.foreground; font.weight: Font.Medium; width: Math.min(implicitWidth, name.width - (lock.visible ? 24 : 0) - (old.visible ? old.width + 9 : 0)) }
                Glyph { id: lock; visible: row.item.isPrivate; name: "lock"; size: 13; color: theme.dim; anchors.verticalCenter: parent.verticalCenter; Accessible.role: Accessible.Graphic; Accessible.name: qsTr("Private") }
                Words { id: old; visible: row.item.archived || row.item.fork; text: row.item.archived ? qsTr("archived") : qsTr("fork"); color: theme.faint; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
            }
            Words { y: 26; width: parent.width; text: row.item.description; color: theme.dim; font.pixelSize: 13; visible: text !== "" }
        }
        Words { visible: row.languageWidth > 0; text: row.item.language; width: row.languageWidth - 10; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -(row.statusWidth + row.pushedWidth + row.languageWidth); verticalCenter: parent.verticalCenter } }
        Words { visible: row.pushedWidth > 0; text: row.item.pushed; color: theme.dim; width: row.pushedWidth - 8; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -(row.statusWidth + row.pushedWidth); verticalCenter: parent.verticalCenter } }

        Item {
            anchors { left: parent.right; leftMargin: -row.statusWidth; right: actions.left; rightMargin: 12; top: parent.top; bottom: parent.bottom }
            Item {
                anchors.fill: parent
                visible: !row.cloning
                Dot { id: dot; anchors.left: parent.left; y: row.here || row.item.status === "failed" ? 13 : 22; level: row.item.status === "vibe" ? 3 : row.item.status === "elsewhere" ? 1 : row.item.status === "failed" ? 2 : 0 }
                Words {
                    id: where
                    text: row.item.status === "vibe" ? qsTr("In Vibe") : row.item.status === "elsewhere" ? qsTr("Already cloned") : row.item.status === "failed" ? qsTr("Could not clone")
                        : row.item.status === "queued" ? qsTr("Waiting to clone") : row.item.status === "cloning" ? qsTr("Cloning") : qsTr("Not cloned")
                    color: row.here ? theme.foreground : row.item.status === "failed" ? theme.bad : theme.dim
                    font.pixelSize: 13
                    anchors { left: dot.right; leftMargin: 8; right: parent.right; verticalCenter: dot.verticalCenter }
                }
                Words {
                    id: place
                    visible: text !== ""
                    text: row.item.status === "failed" ? row.item.error : row.item.more.length ? qsTr("%1 and %Ln more", "", row.item.more.length).arg(row.item.place) : row.here ? row.item.place : ""
                    color: theme.dim; font.pixelSize: 13
                    y: 26; width: parent.width
                    elide: Text.ElideMiddle
                    HoverHandler { id: overPlace }
                    Tip { text: row.item.status === "failed" ? row.item.error : [row.item.place].concat(row.item.more).join("\n"); shown: overPlace.hovered && (place.truncated || row.item.more.length > 0) }
                }
            }
            Item {
                visible: row.cloning
                anchors { fill: parent; rightMargin: 60 }
                Words { y: 11; font.pixelSize: 13; color: theme.foreground; text: row.item.status === "queued" ? qsTr("Waiting to clone") : qsTr("Cloning into %1").arg(row.item.place); width: parent.width - 44 }
                Words { y: 11; anchors.right: parent.right; font.pixelSize: 13; color: theme.dim; visible: row.item.status === "cloning"; text: row.item.percent + "%" }
                Rectangle {
                    y: 35; width: parent.width; height: 4; radius: 2 * theme.round; color: theme.button
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: qsTr("Cloning %1").arg(row.item.name)
                    Rectangle { height: 4; radius: 2 * theme.round; color: theme.accent; width: parent.width * row.item.percent / 100; x: window.mirrored ? parent.width - width : 0 }
                }
            }
        }

        Row {
            id: actions
            spacing: 8
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            AppButton { visible: row.item.status === "elsewhere" && row.statusWidth > 400; flat: true; glyph: "move"; text: qsTr("Move to Vibe"); focusPolicy: row.buttons; onClicked: window.ask("MoveSheet", { path: row.item.path }) }
            AppButton { visible: row.here; text: qsTr("Open"); focusPolicy: row.buttons; onClicked: window.go("project", row.item.path) }
            AppButton { visible: row.item.status === "missing"; primary: true; glyph: "download"; text: qsTr("Clone"); focusPolicy: row.buttons; onClicked: window.clone(row.item.fullName) }
            AppButton { visible: row.item.status === "failed"; text: qsTr("Try again"); focusPolicy: row.buttons; onClicked: { backend.cancelClone(row.item.fullName); window.clone(row.item.fullName) } }
            AppButton { visible: row.cloning; text: qsTr("Cancel"); focusPolicy: row.buttons; onClicked: backend.cancelClone(row.item.fullName) }
            IconButton { id: more; visible: !row.cloning; glyph: "more"; hint: qsTr("More for %1").arg(row.item.name); focusPolicy: row.buttons; onClicked: row.openMenu() }
        }
    }
    AppMenu {
        id: menu
        implicitWidth: 250
        entries: {
            const list = [{ text: qsTr("Open on GitHub"), glyph: "github", act: "github" }, { text: qsTr("Copy clone address"), glyph: "copy", act: "copy" }]
            if (row.item.status === "missing" || row.item.status === "failed") list.push({ text: qsTr("Clone to another folder"), glyph: "folder", act: "clone" })
            if (row.here) list.push({ text: qsTr("Open terminal here"), glyph: "terminal", act: "terminal" }, { text: qsTr("Show files"), glyph: "folder", act: "files" })
            if (row.item.status === "elsewhere") list.push({ text: qsTr("Move to Vibe"), glyph: "move", act: "move" })
            if (row.item.status === "failed") list.push({ text: qsTr("Dismiss the problem"), glyph: "close", act: "dismiss" })
            if (row.here || row.item.mine) list.push({ text: qsTr("Delete"), glyph: "trash", act: "delete", danger: true })
            return list
        }
        onChosen: e => {
            if (e.act === "github") backend.openUrl(row.item.url)
            else if (e.act === "copy") backend.copy(row.item.cloneUrl, qsTr("Clone address copied"))
            else if (e.act === "clone") window.ask("CloneSheet", { fullName: row.item.fullName, taken: false })
            else if (e.act === "terminal") backend.openTerminal(row.item.path)
            else if (e.act === "files") backend.openFiles(row.item.path)
            else if (e.act === "move") window.ask("MoveSheet", { path: row.item.path })
            else if (e.act === "delete") window.ask("DeleteSheet", { path: row.item.path, fullName: row.item.fullName })
            else if (e.act === "dismiss") backend.cancelClone(row.item.fullName)
        }
    }
}
