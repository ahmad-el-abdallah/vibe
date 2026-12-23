import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string why
    title: qsTr("Close Vibe now?"); sheetWidth: 460
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: sheet.why }
    SheetButtons { cancel: qsTr("Keep Vibe open"); confirm: qsTr("Close anyway"); onCancelled: sheet.close(); onConfirmed: { sheets.leaving = true; sheet.close(); window.close() } }
}
