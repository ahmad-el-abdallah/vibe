import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ScrollPage {
    id: page
    readonly property var settings: backend.settings
    component Row_: Item {
        id: row
        property string title
        property string text
        default property alias control: slot.data
        readonly property bool stacked: width < 620
        width: parent.width
        implicitHeight: Math.max(68, words.implicitHeight + 26 + (stacked ? slot.childrenRect.height + 10 : 0))
        Line { width: parent.width }
        Column {
            id: words
            anchors { left: parent.left; right: parent.right; rightMargin: row.stacked ? 0 : slot.width + 24; top: parent.top; topMargin: 14 }
            spacing: 3
            Words { text: row.title; color: theme.foreground; font.weight: Font.Medium; width: parent.width }
            Words { text: row.text; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; width: parent.width; visible: text !== "" }
        }
        Item { id: slot; width: row.stacked ? parent.width : 320; height: childrenRect.height; anchors { right: parent.right; top: row.stacked ? words.bottom : parent.top; topMargin: row.stacked ? 10 : Math.max(12, (row.height - height) / 2) } }
    }
    PageHeader { width: parent.width; title: qsTr("Settings"); text: qsTr("Kept in ~/.config/vibe, never inside a project") }
    Item { width: 1; height: 18 }
    Row_ {
        title: qsTr("Vibe folder"); text: qsTr("New clones and projects go here. Existing ones stay where they are.")
        AppField { id: folder; width: parent.width; text: page.settings.folder; onAccepted: backend.setSetting("folder", text); onEditingFinished: if (text !== page.settings.folder) backend.setSetting("folder", text); Accessible.name: qsTr("Vibe folder") }
    }
    Row_ {
        title: qsTr("AI tool"); visible: backend.aiTools.length > 0
        text: qsTr("Used by the AI buttons and Start working")
        Dropdown { width: parent.width; implicitHeight: 34; value: backend.aiTool; options: backend.aiTools.map(t => ({ text: t.name, value: t.id })); onPicked: v => backend.setAiTool(v) }
    }
    Row_ {
        title: qsTr("Code editor"); text: page.settings.editorFound ? qsTr("Leave it empty to use %1").arg(page.settings.editorFound) : qsTr("None was found. Write the command that starts yours.")
        AppField { width: parent.width; text: page.settings.editor || ""; placeholderText: page.settings.editorFound || "code"; onEditingFinished: backend.setSetting("editor", text.trim()); Accessible.name: qsTr("Code editor") }
    }
    Row_ {
        title: qsTr("Folders to search"); text: qsTr("Your home folder is always searched. Add others, such as a second disk.")
        Column {
            width: parent.width
            spacing: 6
            Repeater {
                model: page.settings.scanFolders
                delegate: Item {
                    id: extra
                    required property string modelData
                    width: parent.width; height: 28
                    Words { text: extra.modelData; font.family: monoFont; font.pixelSize: 13; elide: Text.ElideMiddle; anchors { left: parent.left; right: remove.left; verticalCenter: parent.verticalCenter } }
                    IconButton { id: remove; glyph: "close"; hint: qsTr("Stop searching %1").arg(extra.modelData); anchors.right: parent.right; onClicked: backend.setSetting("removeScanFolder", extra.modelData) }
                }
            }
            AppField { width: parent.width; placeholderText: qsTr("/path/to/folder, then Enter"); onAccepted: { backend.setSetting("addScanFolder", text); text = "" } }
        }
    }
    Row_ {
        title: qsTr("Corners"); visible: page.settings.hyprland
        text: qsTr("Rounded as designed, or the same as your Hyprland windows")
        Tabs { label: qsTr("Corners"); value: page.settings.corners; options: [{ text: qsTr("Rounded"), value: "rounded" }, { text: qsTr("Match my windows"), value: "windows" }]; onPicked: v => backend.setSetting("corners", v) }
    }
    Row_ {
        title: qsTr("Last move"); visible: page.settings.undo !== ""
        text: qsTr("Puts %1 back where it was").arg(page.settings.undo)
        AppButton { implicitHeight: 34; text: qsTr("Undo the move"); busy: backend.busy.includes("move"); enabled: !busy; onClicked: backend.undoMove() }
    }
    Row_ {
        title: qsTr("Vibe %1").arg(backend.version); text: "github.com/ahmad-el-abdallah/vibe"
        AppButton { implicitHeight: 34; glyph: "github"; text: qsTr("Open on GitHub"); onClicked: backend.openUrl("https://github.com/ahmad-el-abdallah/vibe") }
    }
}
