import QtQuick
import QtQuick.Controls.Basic

Item {
    id: card
    required property var item
    required property int index
    property var grid
    readonly property string path: item.path
    readonly property bool current: grid.activeFocus && GridView.isCurrentItem
    readonly property bool lit: over.hovered || current || start.activeFocus || open.activeFocus || ask.activeFocus
    function openMenu() { menu.popup(plate, 12, plate.height + 4) }

    Accessible.role: Accessible.ListItem
    Accessible.name: item.name + ", " + item.what + (item.note ? ", " + item.note : "")

    Rectangle {
        id: plate
        anchors.left: parent.left
        width: parent.width - 16; height: 132
        radius: 10 * theme.round
        color: card.item.picture && card.item.picture.oid ? theme.plate(card.item.picture.tint) : theme.panel
        Rectangle { anchors { fill: parent; margins: -2 } radius: 12 * theme.round; color: "transparent"; border.width: 2; border.color: theme.accent; visible: card.lit }
        HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: window.go("project", card.path) }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: { card.grid.currentIndex = card.index; menu.popup() } }
        DragHandler { id: drag; target: ghost; onActiveChanged: if (!active) ghost.Drag.drop() }

        Picture {
            id: pic
            visible: has
            readonly property bool wide: card.item.picture.wide === true
            picture: card.item.picture
            mode: "fit"; corner: 0
            width: wide ? Math.min(parent.width - 60, 190) : (card.lit ? 56 : 68)
            height: card.lit ? 56 : 68
            anchors.horizontalCenter: parent.horizontalCenter
            y: card.lit ? 17 : (parent.height - height) / 2
            Behavior on y { enabled: !window.reducedMotion; NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
        }
        Glyph {
            visible: !pic.has; name: "folder"; size: 26; color: theme.faint
            anchors.horizontalCenter: parent.horizontalCenter
            y: card.lit ? 30 : (parent.height - height) / 2
        }
        Row {
            id: actions
            visible: card.lit
            spacing: 6
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 8 }
            AppButton {
                id: start
                implicitHeight: 30; primary: true; text: qsTr("Start working")
                Accessible.name: qsTr("Start working on %1").arg(card.item.name)
                width: actions.width - (open.visible ? open.width + 6 : 0) - (ask.visible ? ask.width + 6 : 0)
                focusPolicy: card.GridView.isCurrentItem ? Qt.StrongFocus : Qt.NoFocus
                onClicked: backend.startWorking(card.path)
            }
            AppButton { id: open; implicitHeight: 30; visible: card.item.canOpen === true; text: qsTr("Open"); Accessible.name: qsTr("Open the app of %1").arg(card.item.name); focusPolicy: start.focusPolicy; onClicked: backend.openApp(card.path) }
            AppButton {
                id: ask
                AiTool { id: ai }
                implicitHeight: 30; visible: ai.id !== ""; badge: ai.badge; glyph: ai.glyph; hint: qsTr("Open %1 here").arg(ai.name)
                implicitWidth: 36; focusPolicy: start.focusPolicy
                onClicked: backend.openAi(card.path)
            }
        }
    }
    Rectangle { // what follows the pointer to a collection
        id: ghost
        readonly property string path: card.path
        visible: drag.active
        parent: window.contentItem
        z: 100
        width: name.implicitWidth + 24; height: 30; radius: 6 * theme.round
        color: theme.button
        Words { anchors.centerIn: parent; text: card.item.name; color: theme.foreground }
        Drag.active: drag.active
        Drag.keys: ["project"]
        Drag.source: ghost
        x: drag.centroid.scenePosition.x + 8; y: drag.centroid.scenePosition.y + 8
        Drag.hotSpot.x: -8; Drag.hotSpot.y: -8
    }
    Words { id: name; anchors.left: plate.left; y: 142; width: plate.width; text: card.item.name; color: theme.foreground; font.weight: Font.Medium }
    Row {
        anchors.left: plate.left
        y: 161; width: plate.width
        Words { id: what; text: card.item.what; font.pixelSize: 13; color: card.item.crashed ? theme.bad : theme.dim; width: Math.min(implicitWidth, plate.width * .7) }
        Words { id: dot; text: card.item.what && card.item.note ? " · " : ""; font.pixelSize: 13; color: theme.dim }
        Words { text: card.item.note; font.pixelSize: 13; width: Math.min(implicitWidth, plate.width - what.width - dot.width); color: card.item.level === 2 ? theme.bad : card.item.level === 1 ? theme.warning : theme.dim }
    }
    ProjectMenu { id: menu; path: card.path; collection: card.item.collection; repo: card.item.repo || ""; inVibe: card.item.inVibe !== false }
}
