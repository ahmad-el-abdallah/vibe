import QtQuick
import QtQuick.Layouts

// Shown before a project's command runs the first time: a cloned repository
// is not trusted code.
Sheet {
    id: sheet
    property var question: ({})
    property string kind: question.kind || "command"
    readonly property bool typed: kind === "command"
    readonly property bool saving: question.then === "save"
    title: saving ? qsTr("How does %1 run?").arg(question.name) : qsTr("Run %1?").arg(question.name)
    sheetWidth: 560
    Component.onCompleted: { command.text = question.command || ""; port.text = question.port ? question.port : ""; if (typed) command.forceActiveFocus() }
    function run() { backend.confirmRun(question.path, kind, command.text, parseInt(port.text) || 0, question.then || ""); close() }

    Words { Layout.fillWidth: true; wrapMode: Text.Wrap; text: (question.command ? sheet.question.approved ? qsTr("This is the command Vibe runs for this project.") : qsTr("Vibe found this in the project. It has not run anything yet. Run it only if you trust the code.") : qsTr("Vibe found no way to run this project. Write the command you use, for example npm run dev.")) }
    Flow {
        visible: (sheet.question.options || []).length > (sheet.question.command ? 1 : 0)
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: sheet.question.options || []
            delegate: AppButton { required property var modelData; text: modelData.command; font.family: monoFont; font.pixelSize: 12; glyph: command.text === modelData.command && sheet.kind === modelData.kind ? "check" : ""; onClicked: { sheet.kind = modelData.kind; command.text = modelData.command; port.text = modelData.port ? modelData.port : "" } }
        }
    }
    Words { text: qsTr("Command"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: command; Layout.fillWidth: true; font.family: monoFont; font.pixelSize: 13; readOnly: !sheet.typed; onAccepted: if (confirm.ready) sheet.run(); Accessible.name: qsTr("Command") }
    AppButton { visible: !sheet.typed; flat: true; ink: theme.dim; leftPadding: 0; text: qsTr("Write my own command instead"); onClicked: { sheet.kind = "command"; command.text = ""; command.forceActiveFocus() } }
    Words { text: qsTr("In %1").arg(sheet.question.place || ""); color: theme.dim; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideMiddle }
    RowLayout {
        spacing: 10
        Words { text: qsTr("Port"); color: theme.dim; font.pixelSize: 13 }
        AppField { id: port; Layout.preferredWidth: 100; inputMethodHints: Qt.ImhDigitsOnly; validator: IntValidator { bottom: 0; top: 65535 } placeholderText: qsTr("none"); Accessible.name: qsTr("Port") }
        Words { text: qsTr("Open app shows this port in your browser"); color: theme.dim; font.pixelSize: 13; Layout.fillWidth: true }
    }
    AppButton { visible: sheet.saving && (!!question.command || question.opens === true); flat: true; ink: theme.dim; leftPadding: 0; text: qsTr("This project does not run"); onClicked: { backend.confirmRun(question.path, "none", "", 0, "save"); sheet.close() } }
    SheetButtons { id: confirm; note: sheet.saving ? "" : qsTr("You are asked only this once"); confirm: sheet.saving ? qsTr("Save") : qsTr("Run"); glyph: sheet.saving ? "" : "play"; ready: command.text.trim() !== "" || sheet.saving; onCancelled: sheet.close(); onConfirmed: sheet.run() }
}
