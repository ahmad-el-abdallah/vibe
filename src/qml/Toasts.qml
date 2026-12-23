import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T // Overlay, which Basic lacks in Qt 6.4

// Short messages at the bottom, some with one thing to do about them.
Item {
    id: root
    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 22 }
    parent: T.Overlay.overlay
    z: 1000
    width: 1; height: 1

    function show(text, kind, action, argument) {
        for (let i = 0; i < list.count; ++i) if (list.get(i).text === text) list.remove(i--)
        while (list.count > 2) list.remove(0)
        list.append({ text: text, kind: kind, action: action || "", argument: argument || "" })
    }
    readonly property var words: ({ open: qsTr("Open"), logs: qsTr("Logs"), undoMove: qsTr("Undo"), undoRemoval: qsTr("Undo"), link: qsTr("Open"), push: qsTr("Push"),
                                    docker: qsTr("Start"), settings: qsTr("Settings") })

    ListModel { id: list }
    Column {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        spacing: 8
        Repeater {
            model: list
            delegate: Rectangle {
                id: toast
                required property int index
                required property string text
                required property string kind
                required property string action
                required property string argument
                width: Math.min(row.implicitWidth + 28, window.width - 32)
                height: Math.max(42, message.implicitHeight + 22)
                anchors.horizontalCenter: parent.horizontalCenter
                radius: 8 * theme.round
                color: theme.panel
                border.color: theme.outline
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
                Row {
                    id: row
                    anchors.centerIn: parent
                    spacing: 10
                    LayoutMirroring.enabled: window.mirrored
                    Glyph {
                        name: toast.kind === "good" ? "check" : toast.kind === "bad" ? "warning" : "sparkle"
                        visible: toast.kind !== "info"
                        color: toast.kind === "good" ? theme.good : theme.bad
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Words {
                        id: message
                        text: toast.text; color: theme.foreground
                        width: Math.min(implicitWidth, window.width - 32 - 28 - 200)
                        wrapMode: Text.Wrap; maximumLineCount: 4
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    AppButton {
                        visible: toast.action !== "" && root.words[toast.action] !== undefined
                        text: root.words[toast.action] || ""
                        anchors.verticalCenter: parent.verticalCenter
                        // Queued first: removing the message destroys this button, and nothing after that runs.
                        onClicked: { Qt.callLater(window.act, toast.action, toast.argument); list.remove(toast.index) }
                    }
                    IconButton {
                        glyph: "close"; hint: qsTr("Close")
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: list.remove(toast.index)
                    }
                }
                HoverHandler { id: over }
                Timer { interval: toast.kind === "bad" ? 14000 : toast.action ? 9000 : 4500; running: !over.hovered; onTriggered: list.remove(toast.index) }
            }
        }
    }
}
