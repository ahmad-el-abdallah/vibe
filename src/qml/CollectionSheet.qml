import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property var collection: null
    title: collection ? qsTr("Rename %1").arg(collection.name) : qsTr("New collection"); sheetWidth: 420
    Component.onCompleted: { if (collection) name.text = collection.name; name.forceActiveFocus(); name.selectAll() }
    function save() { if (!name.text.trim()) return; collection ? backend.renameCollection(collection.id, name.text) : backend.addCollection(name.text); close() }
    AppField { id: name; Layout.fillWidth: true; placeholderText: qsTr("Name"); onAccepted: sheet.save() }
    SheetButtons { confirm: sheet.collection ? qsTr("Rename") : qsTr("Create"); ready: name.text.trim() !== ""; onCancelled: sheet.close(); onConfirmed: sheet.save() }
}
