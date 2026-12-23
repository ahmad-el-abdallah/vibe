import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string path
    title: qsTr("Use HTTPS for this project?"); sheetWidth: 520
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Its remote uses SSH, and GitHub accepts no SSH key from this computer. Vibe can change the address to HTTPS, so git signs in through the GitHub CLI. Only this project's remote changes.") }
    SheetButtons { cancel: qsTr("Leave it"); confirm: qsTr("Use HTTPS"); onCancelled: sheet.close(); onConfirmed: { sheet.close(); backend.useHttps(sheet.path) } }
}
