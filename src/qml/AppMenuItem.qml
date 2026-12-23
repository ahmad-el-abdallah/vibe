import QtQuick
import QtQuick.Controls.Basic

MenuItem {
    id: item
    property var entry: ({})
    text: entry.text || ""
    enabled: entry.enabled !== false
    implicitHeight: 32
    implicitWidth: 230
    Accessible.name: text
    contentItem: Item {
        opacity: item.enabled ? 1 : .45
        Glyph {
            id: icon
            name: item.entry.checked ? "check" : item.entry.glyph || ""
            size: 15; color: item.entry.checked ? theme.accent : item.entry.danger ? theme.bad : theme.dim
            anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
        }
        Words {
            text: item.text; color: item.entry.danger ? theme.bad : theme.foreground
            anchors { left: icon.right; leftMargin: 9; right: parent.right; verticalCenter: parent.verticalCenter }
        }
    }
    background: Rectangle { radius: 5 * theme.round; color: item.highlighted ? theme.button : "transparent" }
}
