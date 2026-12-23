import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    readonly property string names: { const list = []; for (let i = 0; i < backend.running.count; ++i) if (backend.running.get(i).state !== "failed") list.push(backend.running.get(i).name); return list.join(", ") }
    title: qsTr("Stop everything?"); sheetWidth: 460
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("This stops %1. System services ask for your password.").arg(sheet.names) }
    SheetButtons { cancel: qsTr("Keep them running"); confirm: qsTr("Stop all"); onCancelled: sheet.close(); onConfirmed: { sheet.close(); backend.stopAll() } }
}
