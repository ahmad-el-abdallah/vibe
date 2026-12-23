import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    title: qsTr("Keyboard shortcuts"); sheetWidth: 640
    readonly property var keys: [["Ctrl K", qsTr("Search everything")], ["Ctrl N", qsTr("New project")], ["Ctrl R", qsTr("Refresh")], ["/", qsTr("Filter this page")], ["Ctrl 1", qsTr("Projects")], ["Ctrl 2", "GitHub"],
        ["Ctrl 3", qsTr("Running")], ["Ctrl 4", qsTr("AI threads")], ["Ctrl 5", qsTr("Containers")], ["Ctrl 6", qsTr("Logs")], ["Ctrl 7", qsTr("Backups")], ["Ctrl ,", qsTr("Settings")],
        ["Enter", qsTr("Open what is selected")], ["Space", qsTr("Start working on a project")], ["Menu", qsTr("More for what is selected")], ["Esc", qsTr("Close or go back")], ["?", qsTr("Show this list")], ["Ctrl Q", qsTr("Close Vibe")]]
    GridLayout {
        Layout.fillWidth: true
        columns: sheet.width > 540 ? 2 : 1
        columnSpacing: 28; rowSpacing: 8
        Repeater {
            model: sheet.keys
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Words { Layout.fillWidth: true; text: modelData[1] }
                Rectangle { implicitWidth: key.implicitWidth + 14; implicitHeight: 24; radius: 4 * theme.round; color: "transparent"; border.color: theme.outline; Words { id: key; anchors.centerIn: parent; text: modelData[0]; font.family: monoFont; font.pixelSize: 12; color: theme.foreground } }
            }
        }
    }
    SheetButtons { cancel: qsTr("Close"); onCancelled: sheet.close() }
}
