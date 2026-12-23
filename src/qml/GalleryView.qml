import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T // Overlay, which Basic lacks in Qt 6.4

Popup {
    id: view
    property var pictures: []
    property int index: 0
    parent: T.Overlay.overlay
    width: parent.width; height: parent.height
    padding: 0
    modal: true; focus: true; visible: true
    background: Rectangle { color: theme.light ? "#d9202430" : "#eb050609" }
    function step(by) { index = Math.max(0, Math.min(pictures.length - 1, index + by)) }
    contentItem: Item {
        focus: true
        Keys.onLeftPressed: view.step(-1)
        Keys.onRightPressed: view.step(1)
        TapHandler { onTapped: view.close() }
        Picture {
            anchors { fill: parent; leftMargin: 70; rightMargin: 70; topMargin: 50; bottomMargin: 50 }
            width: parent.width - 140; height: parent.height - 100
            mode: "fit"; corner: 6
            picture: ({ oid: view.pictures[view.index] })
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Picture %1 of %2").arg(view.index + 1).arg(view.pictures.length)
        }
        IconButton { visible: view.index > 0; glyph: "left"; ink: "#ffffff"; implicitHeight: 42; implicitWidth: 42; hint: qsTr("Previous picture"); anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter } onClicked: view.step(-1) }
        IconButton { visible: view.index < view.pictures.length - 1; glyph: "right"; ink: "#ffffff"; implicitHeight: 42; implicitWidth: 42; hint: qsTr("Next picture"); anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } onClicked: view.step(1) }
        IconButton { glyph: "close"; ink: "#ffffff"; implicitHeight: 34; implicitWidth: 34; hint: qsTr("Close"); anchors { right: parent.right; top: parent.top; margins: 14 } onClicked: view.close() }
    }
}
