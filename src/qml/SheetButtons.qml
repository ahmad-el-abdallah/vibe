import QtQuick
import QtQuick.Layouts

// The answers under a question: the one that changes nothing, then the other.
RowLayout {
    property string note
    property string cancel: qsTr("Cancel")
    property string confirm
    property bool ready: true
    property bool busy: false
    property string glyph
    property bool danger: false
    signal cancelled()
    signal confirmed()
    Layout.fillWidth: true
    Layout.topMargin: 4
    spacing: 8
    Words { Layout.fillWidth: true; text: parent.note; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap }
    AppButton { implicitHeight: 34; text: parent.cancel; onClicked: parent.cancelled() }
    AppButton { implicitHeight: 34; primary: !parent.danger; danger: parent.danger; visible: text !== ""; glyph: parent.glyph; text: parent.confirm; enabled: parent.ready && !parent.busy; busy: parent.busy; onClicked: parent.confirmed() }
}
