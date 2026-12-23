import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string fullName
    property bool taken: false
    property string problem
    readonly property string repo: fullName.split("/")[1] || ""
    title: taken ? qsTr("%1 already has a folder").arg(repo) : qsTr("Clone %1 to another folder").arg(repo)
    sheetWidth: 520
    Component.onCompleted: { folder.text = taken ? backend.settings.folder : ""; name.text = taken ? backend.freeFolderName(repo) : repo; (taken ? name : folder).forceActiveFocus() }
    function clone() {
        const answer = backend.clone(fullName, name.text.trim(), folder.text.trim())
        if (!answer) close()
        else problem = answer === "exists" ? qsTr("That folder already exists. Vibe never overwrites one.") : answer
    }
    Words { visible: sheet.taken; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("There is already something named %1 in %2, and it is not a clone of this repository. Vibe leaves it alone. Choose another name for the new folder.").arg(sheet.repo).arg(backend.settings.folder) }
    Words { visible: !sheet.taken; text: qsTr("In folder"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: folder; visible: !sheet.taken; Layout.fillWidth: true; placeholderText: backend.settings.folder; onAccepted: sheet.clone(); Accessible.name: qsTr("In folder") }
    Words { text: qsTr("Folder name"); color: theme.dim; font.pixelSize: 13 }
    AppField { id: name; Layout.fillWidth: true; onAccepted: sheet.clone(); onTextChanged: sheet.problem = ""; Accessible.name: qsTr("Folder name") }
    Words { visible: sheet.problem !== ""; text: sheet.problem; color: theme.bad; wrapMode: Text.Wrap; Layout.fillWidth: true }
    SheetButtons { confirm: qsTr("Clone"); glyph: "download"; ready: name.text.trim() !== ""; onCancelled: sheet.close(); onConfirmed: sheet.clone() }
}
