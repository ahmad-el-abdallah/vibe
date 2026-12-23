import QtQuick

// What a page says when it has nothing to show, and what to do about it.
Column {
    id: root
    property string glyph
    property alias title: heading.text
    property alias text: note.text
    default property alias actions: actionRow.data
    spacing: 10
    width: Math.min(420, parent ? parent.width - 40 : 420)
    Glyph { name: root.glyph; size: 32; color: theme.faint; anchors.horizontalCenter: parent.horizontalCenter }
    Heading { id: heading; font.pixelSize: 16; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(implicitWidth, root.width) }
    Words { id: note; width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: theme.dim; visible: text !== "" }
    Row { id: actionRow; spacing: 8; anchors.horizontalCenter: parent.horizontalCenter; topPadding: 6 }
}
