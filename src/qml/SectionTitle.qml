import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A section's name, with a fact or one small action at the other end.
Item {
    id: root
    property alias text: title.text
    property string note
    property string action
    property bool mono: true
    property color noteColor: theme.dim
    signal triggered()
    Layout.fillWidth: true
    implicitHeight: 24
    Heading { id: title; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
    Words { visible: root.note !== "" && root.action === ""; text: root.note; color: root.noteColor; font.family: root.mono ? monoFont : "Inter"; font.pixelSize: 13; anchors { right: parent.right; left: title.right; leftMargin: 12; verticalCenter: parent.verticalCenter } horizontalAlignment: Text.AlignRight }
    AppButton { visible: root.action !== ""; flat: true; implicitHeight: 24; leftPadding: 6; rightPadding: 6; ink: hovered ? theme.foreground : theme.dim; font.weight: Font.Normal; text: root.action; Accessible.name: root.action + ", " + title.text; anchors { right: parent.right; rightMargin: -6; verticalCenter: parent.verticalCenter } onClicked: root.triggered() }
}
