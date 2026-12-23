import QtQuick
import QtQuick.Layouts

// The folder goes to the trash; on GitHub it goes for good, so that asks for
// the repository's name.
Sheet {
    id: sheet
    property string path
    property string fullName
    readonly property var removal: backend.removal
    readonly property bool removing: removal.state === "removing"
    readonly property bool here: (removal.path || "") !== ""
    title: qsTr("Delete %1?").arg(removal.name || "")
    sheetWidth: 560
    closePolicy: removing ? Sheet.NoAutoClose : Sheet.CloseOnEscape
    Component.onCompleted: {
        backend.prepareRemoval(path, fullName)
        folder.on = here
        gitHub.on = !here && removal.canGitHub === true
        if (gitHub.on) typed.forceActiveFocus()
    }
    onClosed: backend.cancelRemoval()
    Connections { target: backend; function onRemovalChanged() { if (backend.removal.name === undefined) sheet.close() } }

    component Choice: Item {
        id: choice
        property alias on: toggle.on
        property string text
        property string detail
        Layout.fillWidth: true
        implicitHeight: lines.implicitHeight
        Toggle { id: toggle; text: choice.text; enabled: choice.enabled; anchors { left: parent.left; top: parent.top; topMargin: 1 } onClicked: on = !on }
        TapHandler { enabled: choice.enabled; onTapped: toggle.on = !toggle.on }
        Column {
            id: lines
            spacing: 3
            anchors { left: toggle.right; leftMargin: 12; right: parent.right }
            Words { width: parent.width; text: choice.text; color: theme.foreground; wrapMode: Text.Wrap }
            Words { width: parent.width; text: choice.detail; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; maximumLineCount: 4 }
        }
    }

    Choice {
        id: folder
        visible: sheet.here
        enabled: !sheet.removing
        text: qsTr("Move the folder to the trash")
        detail: sheet.removal.place || ""
    }
    Choice {
        id: gitHub
        visible: sheet.removal.canGitHub === true
        enabled: !sheet.removing
        text: qsTr("Delete it on GitHub")
        detail: sheet.removal.fullName + "\n" + (folder.on ? qsTr("With its issues, pull requests and releases, for everyone.")
              : sheet.here || (sheet.removal.others || []).length ? qsTr("With its issues, pull requests and releases, for everyone. The copy on this computer stays, but is no longer connected to GitHub.")
              : qsTr("With its issues, pull requests and releases, for everyone. There is no copy on this computer."))
        onOnChanged: if (on) typed.forceActiveFocus()
    }
    Words { visible: (sheet.removal.others || []).length > 0; Layout.fillWidth: true; wrapMode: Text.Wrap; maximumLineCount: 4; color: theme.dim; font.pixelSize: 13; text: qsTr("Other copies stay: %1").arg((sheet.removal.others || []).join(", ")) }

    Words { visible: sheet.removal.state === "checking"; text: qsTr("Checking what would be lost"); color: theme.dim }
    Findings { visible: folder.on && count > 0; Layout.fillWidth: true; findings: sheet.removal.findings || [] }
    AppButton { visible: folder.on && sheet.removal.canStop === true; text: qsTr("Stop it first"); glyph: "stop"; onClicked: backend.stopForRemoval() }

    ColumnLayout {
        visible: gitHub.on && gitHub.visible
        Layout.fillWidth: true
        spacing: 8
        Words { Layout.fillWidth: true; wrapMode: Text.Wrap; color: theme.foreground; text: qsTr("Type %1 to delete it on GitHub").arg(sheet.removal.repoName || "") }
        AppField { id: typed; Layout.fillWidth: true; enabled: !sheet.removing; font.family: monoFont; font.pixelSize: 13; Accessible.name: qsTr("Name of the repository"); onAccepted: if (buttons.ready) sheet.remove() }
    }
    Words { visible: (sheet.removal.error || "") !== ""; text: sheet.removal.error || ""; color: theme.bad; wrapMode: Text.Wrap; Layout.fillWidth: true }
    AppButton { visible: sheet.removal.refused === true; glyph: "terminal"; text: qsTr("Allow it on GitHub"); hint: "gh auth refresh --scopes delete_repo"; onClicked: backend.allowRemoval() }

    function remove() { backend.startRemoval(folder.on && here, gitHub.on && gitHub.visible, typed.text); if (backend.demo) close() }
    SheetButtons {
        id: buttons
        readonly property bool online: gitHub.on && gitHub.visible
        danger: true
        glyph: "trash"
        note: sheet.removing ? qsTr("Deleting") : folder.on && sheet.removal.blocked ? qsTr("Vibe does not delete a folder that is in use")
            : online ? qsTr("GitHub can't always bring a repository back") : folder.on ? qsTr("You can take it back from the trash") : ""
        cancel: qsTr("Keep it")
        confirm: online ? qsTr("Delete") : qsTr("Move to trash")
        busy: sheet.removing
        ready: sheet.removal.state === "ready" && (online || (folder.on && sheet.here)) && !(folder.on && sheet.removal.blocked) && (!online || typed.text.trim() === sheet.removal.repoName)
        onCancelled: if (!sheet.removing) sheet.close()
        onConfirmed: sheet.remove()
    }
}
