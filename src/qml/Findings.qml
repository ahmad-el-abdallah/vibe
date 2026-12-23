import QtQuick

// What a check found, each with what it means for the user.
Column {
    id: root
    property var findings: []
    readonly property int count: findings.length
    Repeater {
        model: root.findings
        delegate: Item {
            id: finding
            required property var modelData
            width: root.width; height: words.implicitHeight + 22
            Line { width: parent.width }
            Glyph { id: mark; name: finding.modelData.level === 0 ? "check" : "warning"; color: finding.modelData.level === 0 ? theme.good : finding.modelData.level === 1 ? theme.warning : theme.bad; anchors { left: parent.left; top: parent.top; topMargin: 12 } }
            Column {
                id: words
                anchors { left: mark.right; leftMargin: 14; right: parent.right; top: parent.top; topMargin: 11 }
                spacing: 3
                Words { width: parent.width; text: finding.modelData.title; color: finding.modelData.level === 2 ? theme.bad : theme.foreground; wrapMode: Text.Wrap }
                Words { width: parent.width; visible: text !== ""; text: finding.modelData.detail; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; maximumLineCount: 4 }
            }
        }
    }
    Line { width: root.width; visible: root.count > 0 }
}
