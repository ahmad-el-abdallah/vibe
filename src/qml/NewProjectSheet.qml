import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    readonly property bool busy: backend.busy.includes("new")
    readonly property bool valid: /^[A-Za-z0-9_][A-Za-z0-9._-]*$/.test(name.text) && name.text.length <= 100
    title: qsTr("New project"); sheetWidth: 520
    Component.onCompleted: name.forceActiveFocus()
    Connections { target: backend; function onCreated() { sheet.close() } }
    function create() { if (valid && !busy) { backend.newProject(name.text, type.value, description.text.trim(), github.on); if (backend.demo) close() } }
    Words { text: qsTr("Name"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: name; Layout.fillWidth: true; placeholderText: qsTr("my-project"); onAccepted: sheet.create(); Accessible.name: qsTr("Name") }
    Words { visible: name.text !== "" && !sheet.valid; text: qsTr("Use letters, numbers, dashes and dots, without spaces"); color: theme.bad; font.pixelSize: 13 }
    Words { text: qsTr("What it is, in one line"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: description; Layout.fillWidth: true; placeholderText: qsTr("Optional, goes into the README"); onAccepted: sheet.create() }
    RowLayout {
        Words { text: qsTr("Type"); color: theme.dim; font.pixelSize: 13; Layout.preferredWidth: 60 }
        Dropdown {
            id: type
            implicitHeight: 34; value: "empty"
            onPicked: v => value = v
            options: [{ text: qsTr("Empty"), value: "empty" }, { text: "Python", value: "python" }, { text: qsTr("Web app"), value: "node" }, { text: "C++", value: "cpp" }, { text: "Rust", value: "rust" }, { text: "Go", value: "go" },
                      { text: qsTr("ESP32 firmware"), value: "esp32" }, { text: qsTr("KiCad board"), value: "kicad" }]
        }
    }
    RowLayout {
        visible: backend.account.status === "connected"
        spacing: 9
        Toggle { id: github; text: githubText.text; onClicked: on = !on }
        Words { id: githubText; text: qsTr("Also create a private repository on GitHub"); color: theme.foreground; Layout.fillWidth: true }
    }
    SheetButtons { note: qsTr("Made in %1 with git, a README and a .gitignore").arg(backend.settings.folder); confirm: qsTr("Create"); ready: sheet.valid; busy: sheet.busy; onCancelled: sheet.close(); onConfirmed: sheet.create() }
}
