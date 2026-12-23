import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The windows that "Start working" opens, where they will be. A click takes
// one out or puts it back.
ColumnLayout {
    id: root
    property var project: ({})
    readonly property var desk: project.desk || ({ items: [] })
    readonly property var chosen: (desk.items || []).filter(i => i.on)
    readonly property var spare: (desk.items || []).filter(i => !i.on)
    spacing: 10

    SectionTitle { text: qsTr("Desk"); mono: false; note: root.desk.hyprland && root.desk.workspace ? qsTr("Workspace %1").arg(root.desk.workspace) : "" }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 168
        radius: 8 * theme.round
        color: theme.code
        border.color: theme.line
        Item {
            id: screen
            anchors { fill: parent; margins: 7 }
            Repeater {
                model: root.chosen
                delegate: AbstractButton {
                    id: tile
                    required property var modelData
                    required property int index
                    readonly property int others: root.chosen.length - 1
                    readonly property real half: others > 0 ? Math.round(screen.width * .605) : screen.width
                    x: index === 0 ? 0 : half + 6
                    y: index === 0 ? 0 : (index - 1) * (screen.height + 6) / others
                    width: index === 0 ? half : screen.width - half - 6
                    height: index === 0 ? screen.height : (screen.height + 6) / others - 6
                    focusPolicy: Qt.StrongFocus
                    hoverEnabled: true
                    Accessible.role: Accessible.CheckBox; Accessible.checked: true
                    Accessible.name: modelData.name
                    onClicked: backend.setDeskItem(root.project.path, modelData.id, false)
                    Keys.onReturnPressed: click()
                    background: Rectangle {
                        radius: 3 * theme.round; color: theme.panel
                        border.color: tile.index === 0 ? theme.accent : theme.outline
                        FocusRing { corner: 3; shown: tile.visualFocus }
                    }
                    contentItem: Item {
                        Column {
                            anchors.centerIn: parent
                            spacing: 6
                            Picture { visible: tile.modelData.id === "app" && has; size: 26; picture: root.project.picture; anchors.horizontalCenter: parent.horizontalCenter }
                            Words { visible: tile.modelData.id === "ai" && backend.aiTool === "t3"; text: "T3"; color: theme.accent; font.pixelSize: 16; font.weight: Font.Bold; anchors.horizontalCenter: parent.horizontalCenter }
                            Glyph { visible: tile.modelData.id !== "ai" ? !(tile.modelData.id === "app" && root.project.picture && root.project.picture.oid) : backend.aiTool !== "t3"; name: ({ app: "app", ai: "sparkle", terminal: "terminal", editor: "code" })[tile.modelData.id]; size: 18; color: theme.foreground; anchors.horizontalCenter: parent.horizontalCenter }
                            Words { visible: tile.height > 44; text: tile.modelData.name; font.pixelSize: 13; color: theme.foreground; width: Math.min(implicitWidth, tile.width - 12); anchors.horizontalCenter: parent.horizontalCenter }
                        }
                    }
                    Tip { shown: tile.hovered; text: qsTr("Leave %1 out").arg(tile.modelData.name) }
                }
            }
            Words { visible: root.chosen.length === 0; anchors.centerIn: parent; text: qsTr("Choose what to open"); color: theme.dim }
        }
    }
    Flow {
        visible: root.spare.length > 0
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.spare
            delegate: AppButton { required property var modelData; flat: true; implicitHeight: 26; glyph: "plus"; ink: theme.dim; font.weight: Font.Normal; text: modelData.name; Accessible.name: qsTr("Add %1 to the desk").arg(modelData.name); onClicked: backend.setDeskItem(root.project.path, modelData.id, true) }
        }
    }
    AppButton { Layout.fillWidth: true; implicitHeight: 42; primary: true; glyph: "desk"; text: qsTr("Start working"); enabled: root.chosen.length > 0; onClicked: backend.startWorking(root.project.path) }
}
