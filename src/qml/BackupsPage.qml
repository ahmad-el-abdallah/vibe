import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: root
    readonly property bool reviewing: backend.review.path !== undefined
    readonly property bool side: width > 1000
    onVisibleChanged: if (!visible && reviewing) backend.closeReview()

    ScrollPage {
        id: page
        visible: !root.reviewing || root.side
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: root.side && root.reviewing ? parent.width - 407 : parent.width
        PageHeader {
            width: parent.width
            title: qsTr("Backups")
            text: qsTr("Work that exists only on this computer")
            AppButton { implicitHeight: 34; glyph: "refresh"; text: qsTr("Check again"); visible: !(root.side && root.reviewing) || page.width > 640; busy: backend.scanning; enabled: !busy; onClicked: backend.checkBackups() }
        }
        component Section: Column {
            id: section
            property alias title: heading.text
            property var rows
            visible: rows.count > 0
            width: parent.width
            topPadding: 26
            Heading { id: heading; width: parent.width; bottomPadding: 10 }
            Repeater {
                model: section.rows
                delegate: Item {
                    id: row
                    required property var item
                    readonly property bool on: backend.review.path === item.path
                    readonly property string busyId: item.action + ":" + item.path
                    width: section.width; height: 56
                    Accessible.role: Accessible.ListItem
                    Accessible.name: item.name + ", " + item.text + (item.extra ? ", " + item.extra : "")
                    Line { width: parent.width }
                    Rectangle { anchors { fill: parent; leftMargin: -12; rightMargin: -12; topMargin: 1 } radius: 7 * theme.round; color: row.on ? theme.panel : "transparent" }
                    Picture { id: pic; picture: row.item.picture; fallback: "folder"; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                    Column {
                        spacing: 2
                        anchors { left: pic.right; leftMargin: 16; verticalCenter: parent.verticalCenter }
                        width: section.width * .32
                        Words { text: row.item.name; color: theme.foreground; font.weight: Font.Medium; width: parent.width }
                        Words { text: row.item.place; color: theme.dim; font.pixelSize: 13; width: parent.width; elide: Text.ElideMiddle }
                    }
                    Column {
                        spacing: 2
                        anchors { left: parent.left; leftMargin: section.width * .417; right: buttons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        Words { text: row.item.text; color: row.item.warn ? theme.warning : theme.body; width: parent.width }
                        Words { visible: text !== ""; text: row.item.extra; color: theme.dim; font.pixelSize: 13; width: parent.width }
                    }
                    Row {
                        id: buttons
                        spacing: 4
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        AppButton {
                            visible: row.item.action === "push" && row.item.extra !== "" && page.width > 760
                            flat: true; text: qsTr("Review"); Accessible.name: text + " " + row.item.name
                            onClicked: backend.startReview(row.item.path)
                        }
                        AppButton {
                            text: row.item.button
                            Accessible.name: text + ", " + row.item.name
                            primary: row.item.action === "push"
                            flat: row.item.action === "hide"
                            glyph: row.item.action === "push" ? "up" : row.item.action === "create" || row.item.action === "init" ? "plus" : ""
                            busy: backend.busy.includes(row.busyId); enabled: !busy
                            onClicked: row.item.action === "review" ? backend.startReview(row.item.path) : window.act(row.item.action, row.item.path)
                        }
                        IconButton { visible: ["create", "init", "terminal"].includes(row.item.action); glyph: "close"; hint: qsTr("Hide %1 from this page").arg(row.item.name); onClicked: backend.hideFromBackups(row.item.path) }
                    }
                }
            }
        }
        Section { title: qsTr("At risk"); rows: backend.atRisk }
        Item {
            width: parent.width; height: 120
            visible: backend.atRisk.count === 0
            Row {
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                spacing: 12
                Glyph { name: backend.ready ? "check" : "refresh"; size: 20; color: backend.ready ? theme.good : theme.dim; anchors.verticalCenter: parent.verticalCenter }
                Words { text: backend.ready ? qsTr("Everything in your repositories is on GitHub") : qsTr("Looking through your projects"); color: theme.foreground; font.pixelSize: 15 }
            }
        }
        Section { title: qsTr("Not connected to GitHub"); rows: backend.unconnected }
        Column {
            visible: backend.safe.count > 0
            width: parent.width
            topPadding: 26
            Item {
                width: parent.width; height: 30
                Heading { anchors.left: parent.left; text: qsTr("Safe") }
                Words { anchors.right: parent.right; text: qsTr("%Ln projects", "", backend.safe.count); color: theme.dim }
            }
            Grid {
                width: parent.width
                columns: page.width > 640 ? 2 : 1
                columnSpacing: 32
                Repeater {
                    model: backend.safe
                    delegate: Item {
                        id: safe
                        required property var item
                        width: (parent.width - 32 * (parent.columns - 1)) / parent.columns; height: 32
                        Picture { id: small; size: 22; picture: safe.item.picture; fallback: "folder"; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                        Words { text: safe.item.name; anchors { left: small.right; leftMargin: 8; right: ago.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
                        Words { id: ago; text: safe.item.text; color: theme.dim; anchors { right: parent.right; verticalCenter: parent.verticalCenter } }
                    }
                }
            }
        }
        AppButton { anchors.left: parent.left; visible: (backend.counts.hiddenBackups || 0) > 0; flat: true; ink: theme.dim; leftPadding: 0; text: qsTr("Show %Ln hidden", "", backend.counts.hiddenBackups || 0); onClicked: backend.hideFromBackups("", false) }
    }
    Rectangle { visible: root.side && root.reviewing; width: 1; anchors { top: parent.top; topMargin: 95; bottom: parent.bottom; bottomMargin: 28; right: review.left } color: theme.line }
    Loader {
        id: review
        active: root.reviewing
        source: active ? "ReviewPanel.qml" : ""
        width: root.side ? 407 : parent.width
        anchors { right: parent.right; top: parent.top; topMargin: root.side ? 95 : 16; bottom: parent.bottom }
    }
}
