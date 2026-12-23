import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: control
    property bool on: false
    implicitWidth: 16
    implicitHeight: 16
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checked: on
    Keys.onReturnPressed: click()
    background: Rectangle {
        radius: 4 * theme.round
        color: control.on ? theme.accent : "transparent"
        border.color: control.on ? theme.accent : theme.outline
        Glyph { anchors.centerIn: parent; visible: control.on; name: "check"; size: 12; color: theme.accentForeground }
        FocusRing { corner: 4; shown: control.visualFocus }
    }
}
