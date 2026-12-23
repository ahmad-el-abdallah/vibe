import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    title: qsTr("Sign out of GitHub?"); sheetWidth: 480
    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("This signs the GitHub CLI out for every app on this computer that uses it, not only Vibe. Your projects stay as they are.") }
    SheetButtons { cancel: qsTr("Stay signed in"); confirm: qsTr("Sign out"); onCancelled: sheet.close(); onConfirmed: { sheet.close(); backend.signOut() } }
}
