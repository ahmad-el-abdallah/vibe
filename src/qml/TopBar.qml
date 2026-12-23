import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: bar
    signal searchClicked()
    height: 56
    color: theme.side

    Image {
        id: mark
        source: "qrc:/vibe.svg"
        width: 28; height: 28
        sourceSize: Qt.size(56, 56)
        anchors { left: parent.left; leftMargin: window.narrow ? 16 : 20; verticalCenter: parent.verticalCenter }
    }
    Heading {
        text: "Vibe"; font.pixelSize: 16
        visible: !window.narrow
        anchors { left: mark.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
    }
    AbstractButton {
        id: field
        readonly property int start: window.narrow ? 78 : 252
        anchors { left: parent.left; leftMargin: start; verticalCenter: parent.verticalCenter }
        width: Math.min(460, bar.width - start - newButton.width - 40)
        height: 34
        text: qsTr("Search projects, repos and commands")
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        onClicked: bar.searchClicked()
        Keys.onReturnPressed: click()
        background: Rectangle { color: theme.field; radius: 7 * theme.round; FocusRing { corner: 7; shown: field.visualFocus } }
        contentItem: Item {
            Glyph { id: lens; name: "search"; color: theme.dim; anchors { left: parent.left; leftMargin: 13; verticalCenter: parent.verticalCenter } }
            Words { text: field.text; color: theme.dim; anchors { left: lens.right; leftMargin: 11; right: keys.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
            Rectangle {
                id: keys
                width: keyText.implicitWidth + 14; height: 22; radius: 4 * theme.round
                color: "transparent"; border.color: theme.outline
                anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                Words { id: keyText; anchors.centerIn: parent; text: "Ctrl K"; font.family: monoFont; font.pixelSize: 12 }
            }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    AppButton {
        id: newButton
        implicitHeight: 34
        glyph: "plus"
        text: window.width < 760 ? "" : qsTr("New project")
        hint: text ? "" : qsTr("New project")
        anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
        onClicked: window.ask("NewProjectSheet")
    }
    Line { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
