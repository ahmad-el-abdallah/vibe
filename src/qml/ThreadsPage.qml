import QtQuick
import QtQuick.Controls.Basic

Item {
    id: page
    readonly property real margin: width > 700 ? 28 : 18
    onVisibleChanged: if (visible) backend.loadThreads()
    Component.onCompleted: if (visible) backend.loadThreads()
    PageHeader {
        id: head
        x: page.margin; y: 24; width: parent.width - page.margin * 2
        title: qsTr("AI threads")
        text: qsTr("From T3 Code, for the projects on this computer")
        AppButton { implicitHeight: 34; glyph: "refresh"; text: qsTr("Refresh"); onClicked: backend.loadThreads() }
    }
    RowList {
        id: list
        anchors { top: head.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom }
        model: backend.threads
        bottomMargin: 24
        Accessible.name: qsTr("AI threads")
        onActivated: row => backend.openUrl(backend.threads.get(row).link)
        delegate: Item {
            id: row
            required property var item
            required property int index
            width: ListView.view.width; height: 52
            Accessible.role: Accessible.ListItem
            Accessible.name: item.title + ", " + item.project + ", " + (item.stateText || item.when)
            Rectangle { anchors { fill: parent; leftMargin: page.margin - 12; rightMargin: page.margin - 12; topMargin: 1 } radius: 7 * theme.round; color: over.hovered ? theme.panel : "transparent"; FocusRing { corner: 7; anchors.margins: 0; shown: list.keyboard && row.ListView.isCurrentItem } }
            HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: backend.openUrl(row.item.link) }
            Line { x: page.margin; width: parent.width - 2 * page.margin }
            Item {
                anchors { fill: parent; leftMargin: page.margin; rightMargin: page.margin }
                Picture { id: pic; picture: row.item.picture; fallback: "folder"; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                Column {
                    spacing: 2
                    anchors { left: pic.right; leftMargin: 16; right: when.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    Words { text: row.item.title; color: theme.foreground; font.weight: Font.Medium; width: parent.width }
                    Words { text: row.item.project; color: theme.dim; font.pixelSize: 13; width: parent.width }
                }
                Row {
                    id: when
                    spacing: 8
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    Dot { visible: row.item.state !== ""; level: row.item.state === "waiting" ? 1 : 3; anchors.verticalCenter: parent.verticalCenter }
                    Words { text: row.item.stateText || row.item.when; color: row.item.state === "waiting" ? theme.warning : theme.dim; font.pixelSize: 13 }
                }
            }
        }
    }
    Empty {
        anchors.centerIn: parent
        visible: backend.threads.count === 0
        glyph: "threads"; title: qsTr("No threads yet")
        text: qsTr("Open a project and ask T3 Code to change something. The thread shows up here.")
    }
}
