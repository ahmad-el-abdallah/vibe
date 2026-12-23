import QtQuick
import QtQuick.Controls.Basic

TextArea {
    id: control
    property bool framed: true
    color: theme.foreground
    placeholderTextColor: theme.dim
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground
    font.pixelSize: 14
    wrapMode: TextEdit.Wrap
    textFormat: TextEdit.PlainText
    leftPadding: 11; rightPadding: 11; topPadding: 9; bottomPadding: 9
    Accessible.name: placeholderText
    // Tab moves on, as everywhere else.
    Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
    Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
    background: Rectangle {
        radius: 7 * theme.round
        color: "transparent"
        border.width: control.framed ? 1 : 0
        border.color: control.activeFocus ? theme.accent : theme.outline
    }
}
