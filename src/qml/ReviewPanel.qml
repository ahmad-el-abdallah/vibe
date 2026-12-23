import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id: panel
    readonly property var review: backend.review
    readonly property bool busy: backend.busy.includes("commit") || backend.busy.includes("push:" + review.path)
    readonly property bool ready: (review.selected || 0) > 0 && message.text.trim() !== "" && !busy
    contentHeight: body.implicitHeight + 40
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: Scroller {}
    property string shownPath
    onReviewChanged: if (review.path && review.path !== shownPath) { shownPath = review.path; message.text = "" }

    ColumnLayout {
        id: body
        x: 28
        width: parent.width - 56
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            Heading { text: panel.review.name || ""; Layout.fillWidth: true }
            Words { text: panel.review.branch || qsTr("no branch"); font.family: monoFont; font.pixelSize: 13; color: theme.dim }
            IconButton { glyph: "close"; hint: qsTr("Close the review"); onClicked: backend.closeReview() }
        }
        RowLayout {
            Layout.fillWidth: true
            Words { Layout.fillWidth: true; color: theme.dim; text: panel.review.loading ? qsTr("Reading the changes") : (panel.review.files || []).length === 0 ? qsTr("Nothing to commit") : qsTr("%1 of %2 files selected").arg(panel.review.selected).arg((panel.review.files || []).length) }
            AppButton { flat: true; implicitHeight: 24; ink: theme.dim; font.weight: Font.Normal; visible: (panel.review.files || []).length > 1; text: panel.review.selected === (panel.review.files || []).length ? qsTr("Select none") : qsTr("Select all"); onClicked: backend.selectAllFiles(panel.review.selected !== panel.review.files.length) }
        }
        ListView {
            id: files
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 32 * 8)
            visible: count > 0
            clip: true
            model: panel.review.files || []
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Scroller {}
            delegate: Item {
                id: file
                required property var modelData
                width: ListView.view.width; height: 32
                Tick { id: tick; x: window.mirrored ? parent.width - width - 2 : 2; on: file.modelData.on; enabled: file.modelData.kind !== "conflict"; text: file.modelData.path; anchors.verticalCenter: parent.verticalCenter; onClicked: backend.selectFile(file.modelData.path, !on) }
                AbstractButton {
                    id: show
                    anchors { left: tick.right; leftMargin: 5; right: parent.right; top: parent.top; bottom: parent.bottom }
                    focusPolicy: Qt.StrongFocus
                    Accessible.name: qsTr("Show the changes in %1").arg(file.modelData.path)
                    onClicked: backend.showDiff(file.modelData.path)
                    Keys.onReturnPressed: click()
                    background: Item { FocusRing { anchors.margins: 1; corner: 4; shown: show.visualFocus } }
                    contentItem: Item {
                        Words { text: file.modelData.path; elide: Text.ElideMiddle; color: panel.review.file === file.modelData.path ? theme.foreground : theme.body; anchors { left: parent.left; leftMargin: 4; right: kind.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
                        Words { id: kind; text: ({ changed: qsTr("changed"), "new": qsTr("new"), deleted: qsTr("deleted"), renamed: qsTr("renamed"), conflict: qsTr("conflict") })[file.modelData.kind]; color: file.modelData.kind === "new" ? theme.good : file.modelData.kind === "conflict" ? theme.bad : theme.body; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
        Rectangle {
            visible: !!panel.review.file
            Layout.fillWidth: true
            implicitHeight: 176
            radius: 7 * theme.round; color: theme.code; border.color: theme.line
            // Code reads from the left in every language.
            LayoutMirroring.enabled: false
            LayoutMirroring.childrenInherit: true
            Words { id: fileName; x: 15; y: 12; width: parent.width - 30; text: panel.review.file || ""; font.family: monoFont; font.pixelSize: 12; color: theme.faint; elide: Text.ElideMiddle }
            ListView {
                anchors { fill: parent; leftMargin: 15; rightMargin: 6; topMargin: 40; bottomMargin: 10 }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.AutoFlickIfNeeded
                contentWidth: longest.advanceWidth + 20
                model: (panel.review.diff || "").split("\n")
                TextMetrics { id: longest; font.family: monoFont; font.pixelSize: 13; text: { let best = ""; for (const l of (panel.review.diff || "").split("\n")) if (l.length > best.length) best = l; return best.slice(0, 400) } }
                ScrollBar.vertical: Scroller {}
                delegate: Words { required property string modelData; text: modelData.slice(0, 400); elide: Text.ElideNone; font.family: monoFont; font.pixelSize: 13; height: 20; color: modelData.startsWith("+") ? theme.good : modelData.startsWith("-") ? theme.bad : theme.body }
            }
        }
        AppArea { id: message; Layout.fillWidth: true; Layout.minimumHeight: 63; visible: (panel.review.files || []).length > 0; placeholderText: panel.review.suggestion || qsTr("What did you change?") }
        RowLayout {
            visible: (panel.review.check || "") !== ""
            Layout.fillWidth: true
            spacing: 9
            Glyph { name: panel.review.check === "clean" ? "check" : panel.review.check === "running" ? "refresh" : "warning"; size: 15; color: panel.review.check === "clean" ? theme.good : panel.review.check === "running" ? theme.dim : theme.warning; Layout.alignment: Qt.AlignTop }
            Words {
                Layout.fillWidth: true; wrapMode: Text.Wrap
                text: panel.review.check === "clean" ? qsTr("No passwords or keys found in these files") : panel.review.check === "running" ? qsTr("Looking for passwords and keys")
                      : panel.review.check === "failed" ? qsTr("The check for passwords could not run") : qsTr("Look at these files before you push them")
            }
        }
        Repeater {
            model: panel.review.problems || []
            delegate: Column {
                required property var modelData
                Layout.fillWidth: true; Layout.leftMargin: 24
                Words { width: parent.width; text: modelData.file; color: theme.foreground; font.pixelSize: 13; elide: Text.ElideMiddle }
                Words { width: parent.width; text: modelData.text; color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap }
            }
        }
        RowLayout {
            visible: (panel.review.files || []).length > 0
            Layout.fillWidth: true
            spacing: 8
            AppButton { visible: panel.review.canPush === true; Layout.fillWidth: true; implicitHeight: 34; primary: true; glyph: "up"; text: qsTr("Commit and push"); busy: panel.busy; enabled: panel.ready; onClicked: backend.commit(message.text, true) }
            AppButton { Layout.fillWidth: panel.review.canPush !== true; implicitHeight: 34; text: qsTr("Commit only"); enabled: panel.ready; onClicked: backend.commit(message.text, false) }
        }
    }
}
