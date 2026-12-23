import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    title: qsTr("Stop %1?").arg(backend.dockerState.name); sheetWidth: 460
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Every running container stops, also those that are not part of a project here. Nothing is deleted.") }
    SheetButtons { cancel: qsTr("Keep it on"); confirm: qsTr("Stop"); onCancelled: sheet.close(); onConfirmed: { sheet.close(); backend.setDocker(false) } }
}
