import QtQuick

// A command or path, exactly as it is.
Rectangle {
    property alias text: label.text
    property alias wrap: label.wrapMode
    implicitHeight: label.implicitHeight + 26
    radius: 7 * theme.round
    color: theme.code
    border.color: theme.line
    LayoutMirroring.enabled: false // commands read from the left in every language
    LayoutMirroring.childrenInherit: true
    Words {
        id: label
        font.family: monoFont; font.pixelSize: 13
        anchors { fill: parent; leftMargin: 15; rightMargin: 15; topMargin: 8; bottomMargin: 8 }
        wrapMode: Text.WrapAnywhere
        elide: Text.ElideNone
    }
}
