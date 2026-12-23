import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T // Overlay, which Basic lacks in Qt 6.4

// Ctrl+K: finds projects, repositories, commands and settings.
Popup {
    id: panel
    parent: T.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    readonly property real top: Math.min(120, parent.height * .08)
    y: top
    width: Math.min(680, parent.width - 32)
    height: Math.min(66 + wanted + 14, parent.height - top - 24)
    property int wanted: 40
    function look(text) {
        backend.search(text)
        // Counted rather than read from the list, which only knows once it is shown.
        const n = backend.results.count
        let sum = n ? 0 : 40, group = ""
        for (let i = 0; i < n; ++i) {
            const g = backend.results.get(i).group
            sum += g === group ? 44 : 74
            group = g
        }
        wanted = sum
        list.currentIndex = 0
    }
    padding: 0
    modal: true
    focus: true
    T.Overlay.modal: Rectangle { color: theme.light ? "#66202430" : "#b3050609" }
    background: Rectangle { color: theme.panel; border.color: theme.outline; radius: 10 * theme.round }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: window.reducedMotion ? 0 : 90 } }
    onAboutToShow: { field.text = ""; look("") }
    onOpened: field.forceActiveFocus()

    function run(row) { close(); backend.runResult(row) }

    contentItem: Item {
        LayoutMirroring.enabled: window.mirrored
        LayoutMirroring.childrenInherit: true
        Glyph { id: lens; name: "search"; size: 16; color: theme.foreground; x: window.mirrored ? parent.width - 38 : 22; y: 24 }
        TextField {
            id: field
            anchors { left: parent.left; leftMargin: 42; right: parent.right; rightMargin: 16 }
            y: 10; height: 44
            background: null
            color: theme.foreground
            font.pixelSize: 17
            placeholderText: qsTr("Search projects, repos and commands")
            placeholderTextColor: theme.dim
            selectionColor: theme.accent; selectedTextColor: theme.accentForeground
            Accessible.name: placeholderText
            onTextChanged: if (panel.visible) { panel.look(text); list.positionViewAtBeginning() }
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onReturnPressed: if (list.count) panel.run(list.currentIndex)
            Keys.onEnterPressed: if (list.count) panel.run(list.currentIndex)
        }
        Line { y: 56; x: 8; width: parent.width - 16 }
        ListView {
            id: list
            anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: 62; bottom: parent.bottom; bottomMargin: 8; leftMargin: 8; rightMargin: 8 }
            clip: true
            model: backend.results
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Scroller {}
            highlightMoveDuration: 0
            delegate: Item {
                id: entry
                required property var item
                required property int index
                readonly property bool first: index === 0 || (backend.results.get(index - 1).group !== item.group)
                readonly property bool on: ListView.isCurrentItem
                width: ListView.view.width
                height: 44 + (first ? 30 : 0)
                Accessible.role: Accessible.ListItem
                Accessible.name: item.title + (item.detail ? ", " + item.detail : "")
                Accessible.selected: on
                Words { visible: entry.first; text: entry.item.group; color: theme.dim; font.pixelSize: 13; x: window.mirrored ? parent.width - width - 12 : 12; y: 9 }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 44; radius: 7 * theme.round
                    color: entry.on ? theme.button : "transparent"
                    Item {
                        id: icon
                        width: 26; height: 26
                        anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                        Picture { visible: has; picture: entry.item.picture; size: 26; anchors.centerIn: parent }
                        Words { visible: entry.item.icon === "t3"; anchors.centerIn: parent; text: "T3"; color: theme.accent; font.pixelSize: 12; font.weight: Font.Bold }
                        Glyph { visible: entry.item.icon !== "t3" && !(entry.item.picture && entry.item.picture.oid); anchors.centerIn: parent; name: entry.item.icon === "t3" ? "" : entry.item.icon; color: theme.dim }
                    }
                    Words {
                        id: title
                        text: entry.item.title; color: theme.foreground
                        width: Math.min(implicitWidth, parent.width - 230)
                        anchors { left: icon.right; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    }
                    Words {
                        text: entry.item.detail; color: theme.dim; font.pixelSize: 13
                        anchors { left: title.right; leftMargin: 12; right: parent.right; rightMargin: entry.on ? hint.implicitWidth + 24 : 12; verticalCenter: parent.verticalCenter }
                    }
                    Words {
                        id: hint
                        visible: entry.on
                        text: (entry.item.hint ? entry.item.hint + "   " : "") + qsTr("Enter"); color: theme.dim; font.pixelSize: 13
                        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; onPositionChanged: list.currentIndex = entry.index; onClicked: panel.run(entry.index); cursorShape: Qt.PointingHandCursor }
                }
            }
            Words { visible: list.count === 0; text: qsTr("Nothing found"); color: theme.dim; x: 14; y: 12 }
        }
    }
}
