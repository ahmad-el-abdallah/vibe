import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string path
    readonly property bool valid: /^[A-Za-z0-9._-]+$/.test(name.text)
    title: qsTr("Create a private repository?"); sheetWidth: 500
    Component.onCompleted: { name.text = path.split("/").pop().replace(/[^A-Za-z0-9._-]+/g, "-"); name.forceActiveFocus() }
    function create() { if (valid) { close(); backend.createRepo(path, name.text) } }
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Only you can see it. Vibe checks for passwords and keys first, then pushes the commits on this branch.") }
    Words { text: qsTr("Name on GitHub"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: name; Layout.fillWidth: true; onAccepted: sheet.create(); Accessible.name: qsTr("Name on GitHub") }
    SheetButtons { confirm: qsTr("Create private repo"); ready: sheet.valid; onCancelled: sheet.close(); onConfirmed: sheet.create() }
}
