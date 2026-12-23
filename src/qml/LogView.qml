import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: view
    property bool titled: true
    readonly property var log: backend.logs
    // By the words' own width: they are longer in some languages and fonts.
    TextMetrics { id: askSize; font { pixelSize: 14; weight: Font.Medium } text: qsTr("Ask AI about this error") }
    TextMetrics { id: copySize; font { pixelSize: 14; weight: Font.Medium } text: qsTr("Copy") }
    readonly property bool short_: width < 420 + askSize.advanceWidth + copySize.advanceWidth + (services.fits ? services.implicitWidth : 130)

    RowLayout {
        id: tools
        width: parent.width
        spacing: 8
        Heading { visible: view.titled; text: qsTr("Logs"); font.pixelSize: 16; Layout.rightMargin: 8 }
        Tabs {
            id: services
            readonly property bool fits: view.log.services.length <= 5
            visible: view.log.services.length > 1 && fits && !view.short_
            label: qsTr("Service")
            value: view.log.service
            options: [{ text: qsTr("All"), value: "" }].concat(view.log.services.map(s => ({ text: s, value: s })))
            onPicked: v => view.log.service = v
        }
        Dropdown {
            visible: view.log.services.length > 1 && (view.short_ || view.log.services.length > 5)
            implicitHeight: 34
            value: view.log.service
            options: [{ text: qsTr("All services"), value: "" }].concat(view.log.services.map(s => ({ text: s, value: s })))
            onPicked: v => view.log.service = v
        }
        Item { Layout.fillWidth: true }
        AppField { glyph: "search"; implicitHeight: 30; placeholderText: qsTr("Find in logs"); Layout.preferredWidth: 200; Layout.fillWidth: view.short_; text: view.log.search; onTextEdited: view.log.search = text; Keys.onEscapePressed: { text = ""; view.log.search = "" } }
        AppButton { implicitHeight: 30; glyph: "copy"; text: view.short_ ? "" : qsTr("Copy"); hint: view.short_ ? qsTr("Copy") : ""; enabled: view.log.count > 0; onClicked: backend.copyLogs() }
        AppButton { implicitHeight: 30; glyph: "sparkle"; visible: backend.aiTool !== "" && backend.logPath.startsWith("/"); text: view.short_ ? "" : qsTr("Ask AI about this error"); hint: view.short_ ? qsTr("Ask AI about this error") : view.log.hasError ? "" : qsTr("There is no error in this log"); enabled: view.log.hasError; onClicked: window.ask("AskLogSheet", { path: backend.logPath }) }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: tools.bottom; topMargin: 12; bottom: parent.bottom }
        radius: 7 * theme.round
        color: theme.code
        border.color: lines.activeFocus ? theme.accent : theme.line
        ListView {
            id: lines
            // A log reads from the left in every language.
            LayoutMirroring.enabled: false
            LayoutMirroring.childrenInherit: true
            property bool stick: true
            anchors { fill: parent; margins: 1; leftMargin: 15; rightMargin: 4; topMargin: 6; bottomMargin: 6 }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            model: view.log
            reuseItems: true
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Log lines")
            ScrollBar.vertical: Scroller {}
            readonly property int serviceWidth: { let n = 0; for (const s of view.log.services) n = Math.max(n, s.length); return view.log.services.length > 1 ? Math.min(20, n) * 8 + 14 : 0 }
            onMovementEnded: stick = atYEnd
            onCountChanged: if (stick) Qt.callLater(positionViewAtEnd)
            onHeightChanged: if (stick) Qt.callLater(positionViewAtEnd)
            Keys.onUpPressed: { flick(0, 700); stick = false }
            Keys.onDownPressed: { flick(0, -700); stick = atYEnd }
            Keys.onPressed: e => { if (e.key === Qt.Key_End) { stick = true; positionViewAtEnd() } else if (e.key === Qt.Key_Home) { stick = false; positionViewAtBeginning() } }
            WheelHandler { onWheel: e => { lines.stick = false; e.accepted = false; settle.restart() } }
            Timer { id: settle; interval: 250; onTriggered: lines.stick = lines.atYEnd }
            delegate: Item {
                id: line
                required property string time
                required property string service
                required property string text
                required property int level
                width: ListView.view.width - 12
                height: Math.max(20, message.implicitHeight + 3)
                Words { id: at; visible: line.time !== ""; width: visible ? 72 : 0; text: line.time; color: theme.faint; font.family: monoFont; font.pixelSize: 13; y: 1; x: 0 }
                Words { id: who; visible: lines.serviceWidth > 0; width: visible ? lines.serviceWidth : 0; text: line.service; color: theme.body; font.family: monoFont; font.pixelSize: 13; y: 1; x: at.width }
                Words { id: message; x: at.width + who.width; y: 1; width: parent.width - x; text: line.text; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone; font.family: monoFont; font.pixelSize: 13; color: line.level === 2 ? theme.bad : line.level === 1 ? theme.warning : theme.body }
            }
        }
        Words { visible: view.log.count === 0; anchors.centerIn: parent; text: view.log.search ? qsTr("No line matches") : qsTr("Nothing written yet"); color: theme.dim }
        AppButton { visible: !lines.stick && view.log.count > 0; glyph: "down"; text: qsTr("Newest"); anchors { right: parent.right; bottom: parent.bottom; margins: 12 } onClicked: { lines.stick = true; lines.positionViewAtEnd() } }
    }
}
