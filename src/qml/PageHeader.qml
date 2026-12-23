import QtQuick
import QtQuick.Layouts

RowLayout {
    property alias title: title.text
    property alias text: note.text
    default property alias actions: actionRow.data
    spacing: 12
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        Heading { id: title; font.pixelSize: 24; Layout.fillWidth: true }
        Words { id: note; Layout.fillWidth: true; visible: text !== "" }
    }
    Row { id: actionRow; spacing: 8; Layout.alignment: Qt.AlignVCenter }
}
