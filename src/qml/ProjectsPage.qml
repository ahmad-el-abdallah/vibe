import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page
    readonly property real margin: width > 700 ? 28 : 18
    readonly property real space: width - margin * 2
    readonly property var hero: backend.hero
    readonly property bool all: backend.collection === ""
    readonly property string collectionName: { for (const c of backend.collections) if (c.id === backend.collection) return c.name; return "" }

    GridView {
        id: grid
        objectName: "projectGrid"
        readonly property int columns: Math.max(1, Math.floor((page.space + 16) / 266))
        anchors { fill: parent; leftMargin: page.margin - 6; rightMargin: 1 }
        cellWidth: Math.floor((page.space + 16) / columns)
        cellHeight: 199
        leftMargin: window.mirrored ? 0 : 6
        rightMargin: window.mirrored ? 6 : 0
        topMargin: 24
        bottomMargin: 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: backend.projects
        activeFocusOnTab: count > 0
        highlightMoveDuration: 0
        keyNavigationEnabled: true
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Projects")
        ScrollBar.vertical: Scroller {}
        Keys.onReturnPressed: if (currentItem) window.go("project", currentItem.path)
        Keys.onSpacePressed: if (currentItem) backend.startWorking(currentItem.path)
        Keys.onMenuPressed: if (currentItem) currentItem.openMenu()
        delegate: ProjectCard { width: grid.cellWidth; height: grid.cellHeight; grid: GridView.view }

        // The view must not follow the current card by itself: it would hide the
        // top of the page as soon as the header finds its height.
        highlightFollowsCurrentItem: false
        property bool scrolled: false
        onMovementStarted: scrolled = true
        onCurrentIndexChanged: if (activeFocus) {
            scrolled = currentIndex >= columns
            if (scrolled) positionViewAtIndex(currentIndex, GridView.Contain); else contentY = originY - topMargin
        }
        function backToTop() { if (!scrolled) contentY = originY - topMargin }

        header: Item {
            onHeightChanged: Qt.callLater(grid.backToTop)
            width: page.space
            height: column.implicitHeight + 14
            Column {
                id: column
                width: parent.width
                spacing: 30
                GridLayout {
                    visible: page.all && page.hero.path !== undefined
                    width: parent.width
                    readonly property bool wide: page.space > 900 && backend.attention.count > 0
                    columns: wide ? 2 : 1
                    columnSpacing: 24; rowSpacing: 24
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 28
                        Rectangle {
                            Layout.preferredWidth: page.space > 640 ? 172 : 104
                            Layout.preferredHeight: width
                            radius: 10 * theme.round
                            color: page.hero.picture && page.hero.picture.oid ? theme.plate(page.hero.picture.tint) : theme.panel
                            Picture { anchors.centerIn: parent; size: parent.width * .6; mode: "fit"; picture: page.hero.picture; corner: 0; visible: has }
                            Glyph { anchors.centerIn: parent; visible: !(page.hero.picture && page.hero.picture.oid); name: "folder"; size: 34; color: theme.faint }
                            TapHandler { onTapped: window.go("project", page.hero.path) }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Heading { text: page.hero.name || ""; font.pixelSize: page.space > 640 ? 31 : 22; Layout.fillWidth: true }
                            Words { text: page.hero.desk || ""; font.pixelSize: 15; Layout.fillWidth: true; Layout.topMargin: 8; wrapMode: Text.Wrap; maximumLineCount: 2 }
                            Flow {
                                Layout.fillWidth: true; Layout.topMargin: 16
                                spacing: 8
                                AppButton { implicitHeight: 42; primary: true; glyph: "desk"; text: qsTr("Start working"); onClicked: backend.startWorking(page.hero.path) }
                                AppButton { implicitHeight: 42; text: qsTr("Open app"); visible: page.hero.canOpen === true; onClicked: backend.openApp(page.hero.path) }
                                AppButton { implicitHeight: 42; text: ai.name; badge: ai.badge; glyph: ai.glyph; visible: ai.id !== ""; onClicked: backend.openAi(page.hero.path) }
                                AiTool { id: ai }
                            }
                            Row {
                                Layout.topMargin: 16
                                spacing: 9
                                visible: (page.hero.stateText || "") !== ""
                                Dot { level: page.hero.state === "running" ? 3 : page.hero.state === "failed" ? 2 : page.hero.state === "starting" ? 1 : 0; anchors.verticalCenter: parent.verticalCenter }
                                Words { text: page.hero.stateText || ""; color: page.hero.state === "failed" ? theme.bad : theme.body }
                            }
                        }
                    }
                    Item {
                        visible: backend.attention.count > 0
                        Layout.preferredWidth: parent.wide ? 330 : -1
                        Layout.fillWidth: !parent.wide
                        implicitHeight: needs.implicitHeight
                        Rectangle { visible: parent.parent.wide; anchors.left: parent.left; width: 1; height: parent.height; color: theme.line }
                        Column {
                            id: needs
                            anchors { left: parent.left; leftMargin: parent.parent.wide ? 25 : 0; right: parent.right }
                            spacing: 6
                            Heading { width: parent.width; text: qsTr("Needs attention"); bottomPadding: 6 }
                            Repeater {
                                model: backend.attention
                                delegate: Item {
                                    id: need
                                    required property var item
                                    width: needs.width; height: 28
                                    Words { text: (window.mirrored ? "\u200f" : "") + need.item.text; color: need.item.bad ? theme.bad : theme.body; anchors { left: parent.left; right: needButton.left; rightMargin: 10; verticalCenter: parent.verticalCenter } }
                                    AppButton {
                                        id: needButton
                                        text: need.item.button
                                        Accessible.name: need.item.button + ", " + need.item.text
                                        busy: backend.busy.includes(need.item.action + ":" + need.item.path)
                                        enabled: !busy
                                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                        onClicked: window.act(need.item.action, need.item.path)
                                    }
                                }
                            }
                        }
                    }
                }
                Item {
                    width: parent.width; height: 34
                    Heading { text: page.all ? qsTr("Projects") : page.collectionName; font.pixelSize: page.all ? 16 : 24; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                    Dropdown {
                        flat: true; implicitHeight: 34
                        visible: grid.count > 1
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        value: backend.projectSort
                        options: [{ text: qsTr("Last worked on"), value: "worked" }, { text: qsTr("Name"), value: "name" }, { text: qsTr("Status"), value: "status" }]
                        onPicked: v => backend.setProjectSort(v)
                    }
                }
            }
        }
    }
    Empty {
        anchors.centerIn: parent
        visible: grid.count === 0 && (!page.all || page.hero.path === undefined)
        glyph: "projects"
        title: page.all ? (backend.scanning ? qsTr("Looking for projects on this computer") : qsTr("No projects yet")) : qsTr("Nothing in this collection yet")
        text: page.all ? (backend.scanning ? "" : qsTr("Clone a repository from GitHub, or start something new.")) : qsTr("Drag projects here from the Projects page, or choose a collection in a project's menu.")
        AppButton { visible: page.all; implicitHeight: 34; primary: true; text: qsTr("Show repositories"); onClicked: window.go("github") }
        AppButton { visible: page.all; implicitHeight: 34; text: qsTr("New project"); onClicked: window.ask("NewProjectSheet") }
    }
}
