import QtQuick
import QtQuick.Controls.Basic

// A few choices side by side.
Rectangle {
    id: tabs
    property var options: [] // [{text, value, count}]
    property var value
    property string label
    signal picked(var value)

    implicitWidth: row.implicitWidth + 6
    implicitHeight: 34
    radius: 7 * theme.round
    color: theme.panel
    Accessible.role: Accessible.PageTabList
    Accessible.name: label

    Row {
        id: row
        anchors.centerIn: parent
        Repeater {
            model: tabs.options
            delegate: AbstractButton {
                id: tab
                required property var modelData
                readonly property bool on: modelData.value === tabs.value
                implicitHeight: 28
                implicitWidth: line.implicitWidth + 24
                focusPolicy: Qt.StrongFocus
                hoverEnabled: true
                text: modelData.text
                Accessible.name: text + (modelData.count !== undefined ? " " + modelData.count : "")
                Accessible.role: Accessible.PageTab
                onClicked: tabs.picked(modelData.value)
                Keys.onReturnPressed: click()
                background: Rectangle {
                    radius: 6 * theme.round
                    color: tab.on ? theme.button : "transparent"
                    FocusRing { corner: 6; shown: tab.visualFocus }
                }
                contentItem: Item {
                    Row {
                        id: line
                        anchors.centerIn: parent
                        spacing: 6
                        Words { text: tab.text; font.weight: Font.Medium; color: tab.on || tab.hovered ? theme.foreground : theme.body }
                        Words { visible: tab.modelData.count !== undefined; text: tab.modelData.count ?? ""; color: theme.dim }
                    }
                }
            }
        }
    }
}
