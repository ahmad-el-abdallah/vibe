import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property var missing: backend.missing()
    title: missing.count ? qsTr("Clone %Ln repositories?", "", missing.count) : qsTr("Everything is already here"); sheetWidth: 500
    Words { visible: sheet.missing.count > 0; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("About %1 in total, into %2. %3 are free.").arg(sheet.missing.size).arg(sheet.missing.folder).arg(sheet.missing.free) }
    Words { visible: sheet.missing.taken > 0; Layout.fillWidth: true; wrapMode: Text.Wrap; color: theme.dim; text: qsTr("%Ln names are taken, so those get a folder with a number.", "", sheet.missing.taken) }
    Words { visible: sheet.missing.tooLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; color: theme.bad; text: qsTr("That is more than the disk has room for.") }
    SheetButtons { note: sheet.missing.count > 3 ? qsTr("Three at a time") : ""; confirm: sheet.missing.count > 0 ? qsTr("Clone all") : ""; cancel: sheet.missing.count > 0 ? qsTr("Cancel") : qsTr("Close"); glyph: "download"; ready: !sheet.missing.tooLarge; onCancelled: sheet.close(); onConfirmed: { sheet.close(); backend.cloneAllMissing() } }
}
