import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

AbstractButton {
    id: row
    property string note
    property color noteColor: theme.dim
    property string hint
    Layout.fillWidth: true
    implicitHeight: 28
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.role: Accessible.Link
    Accessible.name: text + ", " + note
    Keys.onReturnPressed: click()
    background: Item { FocusRing { corner: 5; anchors.leftMargin: -6; anchors.rightMargin: -6; shown: row.visualFocus } }
    contentItem: Item {
        Words { text: row.text; color: row.hovered && row.enabled ? theme.foreground : theme.body; anchors { left: parent.left; right: noteLabel.left; rightMargin: 12; verticalCenter: parent.verticalCenter } }
        Words { id: noteLabel; text: row.note; color: row.noteColor; anchors { right: parent.right; verticalCenter: parent.verticalCenter } }
    }
    HoverHandler { cursorShape: row.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
}
