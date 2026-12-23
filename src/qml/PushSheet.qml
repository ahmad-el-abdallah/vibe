import QtQuick
import QtQuick.Layouts

// Something was found that should probably not leave this computer.
Sheet {
    id: sheet
    property var question: ({})
    readonly property bool blocked: (question.problems || []).some(p => p.blocking)
    title: !question.ran ? qsTr("The check could not run") : qsTr("Look at this before it leaves your computer"); sheetWidth: 580
    Words { visible: !sheet.question.ran; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Vibe could not look through %1 for passwords and keys. Look yourself, then decide.").arg(sheet.question.name || "") }
    Column {
        Layout.fillWidth: true
        Repeater {
            model: (sheet.question.problems || []).slice(0, 12)
            delegate: Item {
                id: problem
                required property var modelData
                width: parent.width; height: 48
                Line { width: parent.width }
                Glyph { id: mark; name: "warning"; color: problem.modelData.blocking ? theme.bad : theme.warning; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                Column {
                    anchors { left: mark.right; leftMargin: 14; right: parent.right; verticalCenter: parent.verticalCenter }
                    Words { width: parent.width; text: problem.modelData.file; color: theme.foreground; elide: Text.ElideMiddle }
                    Words { width: parent.width; text: problem.modelData.text; color: theme.dim; font.pixelSize: 13 }
                }
            }
        }
    }
    Words { visible: (sheet.question.problems || []).length > 12; text: qsTr("And %Ln more", "", (sheet.question.problems || []).length - 12); color: theme.dim }
    Words { visible: (sheet.question.problems || []).length > 0; Layout.fillWidth: true; wrapMode: Text.Wrap; color: theme.dim; font.pixelSize: 13; text: qsTr("A password that was pushed once has to be changed, because it stays in the history.") }
    SheetButtons {
        cancel: qsTr("Stop"); confirm: sheet.blocked ? "" : sheet.question.action === "commit" ? qsTr("Commit anyway") : qsTr("Push anyway")
        onCancelled: sheet.close()
        onConfirmed: {
            const q = sheet.question
            sheet.close()
            if (q.action === "push") backend.push(q.path, true)
            else if (q.action === "create") backend.createRepo(q.path, q.name, true)
            else backend.commit(q.message, q.action === "commitPush", true)
        }
    }
}
