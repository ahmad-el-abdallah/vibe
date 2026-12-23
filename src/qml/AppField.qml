import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: control
    property string glyph
    implicitHeight: 34
    leftPadding: glyph && !window.mirrored ? 34 : 12
    rightPadding: glyph && window.mirrored ? 34 : 12
    color: theme.foreground
    placeholderTextColor: theme.dim
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground
    font.pixelSize: 14
    verticalAlignment: TextInput.AlignVCenter
    Accessible.name: placeholderText
    background: Rectangle {
        radius: 7 * theme.round
        color: "transparent"
        border.color: control.activeFocus ? theme.accent : theme.outline
        Glyph {
            name: control.glyph; color: theme.dim
            anchors { left: parent.left; leftMargin: 11; verticalCenter: parent.verticalCenter }
        }
    }
}
