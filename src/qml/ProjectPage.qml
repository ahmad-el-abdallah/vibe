import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ScrollPage {
    id: page
    readonly property var project: backend.project
    readonly property string path: project.path || ""
    readonly property bool wide: width - margin * 2 > 980
    readonly property var service: project.service || ({})
    readonly property var desk: project.desk || ({ items: [] })
    readonly property var gallery: project.gallery || []
    AiTool { id: ai }

    spacing: 24

    RowLayout {
        width: parent.width
        spacing: 16
        IconButton { glyph: window.mirrored ? "right" : "left"; hint: qsTr("Back"); implicitWidth: 24; onClicked: window.back(); Layout.leftMargin: -4 }
        Picture { size: 52; picture: page.project.picture; fallback: "folder" }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Heading { text: page.project.name || ""; font.pixelSize: 24; Layout.fillWidth: true }
            Row {
                Layout.fillWidth: true
                spacing: 8
                Glyph { visible: page.project.isPrivate === true; name: "lock"; size: 13; color: theme.dim; anchors.verticalCenter: parent.verticalCenter }
                // The whole line when there is room, then without the owner, then without the repository.
                Words {
                    id: where
                    readonly property var parts: [page.project.repo, page.project.place, page.project.branch].filter(t => t)
                    readonly property string all: parts.join("  ·  ")
                    readonly property string less: [(page.project.repo || "").split("/").pop(), page.project.place, page.project.branch].filter(t => t).join("  ·  ")
                    readonly property string least: [page.project.place, page.project.branch].filter(t => t).join("  ·  ")
                    TextMetrics { id: allSize; font: where.font; text: where.all }
                    TextMetrics { id: lessSize; font: where.font; text: where.less }
                    width: parent.width - 21
                    text: allSize.advanceWidth + 4 < width ? all : lessSize.advanceWidth + 4 < width ? less : least
                    elide: Text.ElideMiddle
                }
            }
        }
        Row {
            id: buttons
            readonly property bool words: page.width > 1080
            spacing: words ? 12 : 6
            AppButton { implicitHeight: 34; glyph: "external"; visible: page.project.canOpen === true; text: buttons.words ? qsTr("Open app") : ""; hint: buttons.words ? "" : qsTr("Open app"); onClicked: backend.openApp(page.path) }
            AppButton { implicitHeight: 34; visible: ai.id !== ""; badge: ai.badge; glyph: ai.glyph; text: buttons.words ? ai.name : ""; hint: buttons.words ? "" : ai.name; onClicked: backend.openAi(page.path) }
            AppButton { implicitHeight: 34; glyph: "code"; text: buttons.words ? qsTr("Editor") : ""; hint: buttons.words ? "" : qsTr("Editor"); onClicked: backend.openEditor(page.path) }
            AppButton { implicitHeight: 34; glyph: "terminal"; text: buttons.words ? qsTr("Terminal") : ""; hint: buttons.words ? "" : qsTr("Terminal"); onClicked: backend.openTerminal(page.path) }
            AppButton { implicitHeight: 34; glyph: "folder"; text: buttons.words ? qsTr("Files") : ""; hint: buttons.words ? "" : qsTr("Files"); onClicked: backend.openFiles(page.path) }
            IconButton { id: more; implicitHeight: 34; implicitWidth: 34; glyph: "more"; hint: qsTr("More"); onClicked: menu.popup(more, more.width - menu.width, more.height + 2) }
        }
        ProjectMenu { id: menu; page: true; path: page.path; repo: page.project.repo || ""; collection: page.project.collection || ""; inVibe: page.project.inVibe === true }
    }

    GridLayout {
        width: parent.width
        columns: page.wide ? 2 : 1
        columnSpacing: 32; rowSpacing: 28

        // ------------------------------------------------ left
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Layout.preferredWidth: 100
            spacing: 22

            Item {
                Layout.fillWidth: true
                visible: page.gallery.length > 0
                implicitHeight: shots.itemWidth * 9 / 16 * 1.03
                ListView {
                    id: shots
                    readonly property int shown: width > 640 ? 3 : 2
                    readonly property real itemWidth: (width - 13 * (shown - 1)) / shown
                    anchors.fill: parent
                    orientation: ListView.Horizontal
                    spacing: 13; clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: page.gallery
                    delegate: AbstractButton {
                        id: shot
                        required property string modelData
                        required property int index
                        width: shots.itemWidth; height: ListView.view.height
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: qsTr("Picture %1 of %2").arg(index + 1).arg(page.gallery.length)
                        onActiveFocusChanged: if (activeFocus) shots.positionViewAtIndex(index, ListView.Contain)
                        onClicked: window.ask("GalleryView", { pictures: page.gallery, index: index })
                        Keys.onReturnPressed: click()
                        background: Rectangle { color: theme.panel; radius: 7 * theme.round }
                        contentItem: Item {
                            Picture { anchors { fill: parent; margins: 1 } width: parent.width - 2; height: parent.height - 2; mode: "cover"; corner: 7; picture: ({ oid: shot.modelData }) }
                            Rectangle { anchors.fill: parent; color: "transparent"; border.color: shot.visualFocus ? theme.accent : theme.line; border.width: shot.visualFocus ? 2 : 1; radius: 7 * theme.round }
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }

            AskBox { Layout.fillWidth: true; visible: ai.id !== ""; project: page.project }

            GridLayout {
                Layout.fillWidth: true
                readonly property bool both: threads.visible && commits.visible && page.width > 700
                columns: both ? 2 : 1
                columnSpacing: 32; rowSpacing: 22
                ColumnLayout {
                    id: threads
                    visible: backend.aiTools.some(t => t.id === "t3")
                    Layout.fillWidth: true; Layout.preferredWidth: 40; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    SectionTitle { text: qsTr("AI threads"); action: (page.project.threads || []).length ? qsTr("See all") : ""; onTriggered: window.go("threads") }
                    Repeater {
                        model: page.project.threads || []
                        delegate: LinkRow { required property var modelData; text: modelData.title; note: modelData.status === "waiting" ? qsTr("Waiting for you") : modelData.status === "working" ? qsTr("Working") : modelData.when; noteColor: modelData.status === "waiting" ? theme.warning : theme.dim; onClicked: backend.openUrl(modelData.link) }
                    }
                    Words { visible: (page.project.threads || []).length === 0; text: page.project.threadsLoading ? qsTr("Asking T3 Code") : qsTr("No threads yet"); color: theme.dim; Layout.topMargin: 4 }
                }
                ColumnLayout {
                    id: commits
                    visible: page.project.git === true
                    Layout.fillWidth: true; Layout.preferredWidth: 60; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    SectionTitle { text: qsTr("Commits"); note: page.project.branch || "" }
                    Repeater {
                        model: (page.project.commits || []).slice(0, 4)
                        delegate: LinkRow { required property var modelData; enabled: !!page.project.repo; text: modelData.subject; note: modelData.when; hint: qsTr("Show this commit on GitHub"); onClicked: backend.openOnGitHub(page.project.repo, "commit/" + modelData.oid) }
                    }
                    Words { visible: (page.project.commits || []).length === 0; text: qsTr("No commits yet"); color: theme.dim; Layout.topMargin: 4 }
                }
            }

            ColumnLayout {
                visible: (page.project.containers || []).length > 0
                Layout.fillWidth: true
                spacing: 8
                SectionTitle { text: qsTr("Containers"); note: page.project.composeFile || ""; mono: false }
                GridLayout {
                    Layout.fillWidth: true
                    columns: page.width > 700 ? 2 : 1
                    columnSpacing: 32; rowSpacing: 0
                    Repeater {
                        model: page.project.containers || []
                        delegate: Item {
                            id: box
                            required property var modelData
                            Layout.fillWidth: true; Layout.preferredWidth: 50
                            implicitHeight: 30
                            Accessible.role: Accessible.ListItem
                            Accessible.name: modelData.service + ", " + modelData.status
                            Dot { id: boxDot; level: !box.modelData.running ? (box.modelData.level === 2 ? 2 : 0) : box.modelData.level === 2 ? 2 : box.modelData.level === 1 ? 1 : 3; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
                            Words { text: box.modelData.service; anchors { left: boxDot.right; leftMargin: 8; right: port.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
                            Words { id: port; text: box.modelData.level === 2 ? box.modelData.status : box.modelData.port || qsTr("no port"); color: box.modelData.level === 2 ? theme.bad : theme.dim; anchors { right: parent.right; verticalCenter: parent.verticalCenter } }
                            HoverHandler { id: overBox }
                            Tip { shown: overBox.hovered; text: box.modelData.status }
                        }
                    }
                }
            }
        }

        // ------------------------------------------------ right
        ColumnLayout {
            Layout.preferredWidth: page.wide ? 332 : -1
            Layout.maximumWidth: page.wide ? 332 : 100000
            Layout.fillWidth: !page.wide
            Layout.alignment: Qt.AlignTop
            spacing: 18

            DeskView { Layout.fillWidth: true; project: page.project }

            Line { Layout.fillWidth: true }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 9
                SectionTitle { text: qsTr("Service"); note: page.service.text || ""; mono: false; noteColor: page.service.failed ? theme.bad : page.service.state === "running" ? theme.good : theme.dim }
                Item {
                    visible: !!page.service.kind
                    Layout.fillWidth: true; implicitHeight: 26
                    Words { id: commandText; text: page.service.approved ? page.service.command : qsTr("Found: %1").arg(page.service.command || ""); color: page.service.approved ? theme.body : theme.dim; font.family: monoFont; font.pixelSize: 13; anchors { left: parent.left; right: change.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        HoverHandler { id: overCommand }
                        Tip { shown: overCommand.hovered && commandText.truncated; text: page.service.command || "" } }
                    AppButton { id: change; flat: true; implicitHeight: 24; leftPadding: 6; rightPadding: 6; ink: hovered ? theme.foreground : theme.dim; font.weight: Font.Normal; text: qsTr("Change"); Accessible.name: qsTr("Change how it runs"); anchors { right: parent.right; rightMargin: -6; verticalCenter: parent.verticalCenter } onClicked: backend.askRun(page.path, "save") }
                }
                // Without a command there is nothing to start, only a place to write one.
                Words { visible: !page.service.kind; text: page.project.canOpen ? qsTr("It opens as an app of its own. To run something else, write the command.") : qsTr("Vibe knows no command that runs this project. If it has one, write it here."); color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; Layout.fillWidth: true }
                RowLayout {
                    visible: !page.service.kind
                    Layout.fillWidth: true
                    spacing: 8
                    AppField {
                        id: runLine
                        Layout.fillWidth: true
                        placeholderText: qsTr("Command that runs it"); font.family: monoFont; font.pixelSize: 13
                        function save() { if (text.trim() === "") return; backend.confirmRun(page.path, "command", text, 0, "save"); text = "" }
                        onAccepted: save()
                        Keys.onEscapePressed: { text = ""; focus = false }
                        Connections { target: page; function onPathChanged() { runLine.text = "" } }
                    }
                    AppButton { implicitHeight: 34; text: qsTr("Save"); enabled: runLine.text.trim() !== ""; onClicked: runLine.save() }
                }
                Flow {
                    visible: !!page.service.kind || page.service.active === true
                    Layout.fillWidth: true
                    spacing: 8
                    AppButton { visible: !page.service.active; glyph: "play"; text: qsTr("Start"); busy: page.service.busy === true; enabled: !busy; onClicked: backend.startProject(page.path) }
                    AppButton { visible: page.service.active === true; glyph: "stop"; text: qsTr("Stop"); busy: page.service.busy === true; enabled: !busy; onClicked: backend.stopProject(page.path) }
                    AppButton { visible: page.service.active === true; glyph: "restart"; text: qsTr("Restart"); enabled: !page.service.busy; onClicked: backend.restartProject(page.path) }
                    AppButton { visible: !!page.service.kind; glyph: "logs"; text: qsTr("Logs"); onClicked: window.go("logs", page.path) }
                }
                Item {
                    visible: page.service.canEnable === true
                    Layout.fillWidth: true; implicitHeight: 28
                    Words { text: qsTr("Start with the computer"); anchors { left: parent.left; right: boot.left; rightMargin: 10; verticalCenter: parent.verticalCenter } }
                    Toggle { id: boot; text: qsTr("Start with the computer"); on: page.service.enabled === true; anchors { right: parent.right; verticalCenter: parent.verticalCenter } onClicked: backend.setStartsWithComputer(page.path, !on) }
                }
            }

            Line { Layout.fillWidth: true }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                SectionTitle { text: "GitHub" }
                Repeater {
                    model: page.project.github || []
                    delegate: Item {
                        id: fact
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: Math.max(28, factText.implicitHeight + 6)
                        Words {
                            id: factText
                            text: fact.modelData.text; wrapMode: Text.Wrap
                            color: fact.modelData.level === 1 ? theme.warning : fact.modelData.level === 2 ? theme.bad : theme.body
                            anchors { left: parent.left; right: parent.right; rightMargin: fact.modelData.button ? factButton.width + 10 : 18; verticalCenter: parent.verticalCenter }
                        }
                        AppButton {
                            id: factButton
                            visible: fact.modelData.button !== ""
                            text: fact.modelData.button
                            Accessible.name: text + ", " + fact.modelData.text
                            busy: backend.busy.includes(fact.modelData.action + ":" + page.path)
                            enabled: !busy
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            onClicked: ["actions", "pulls", "issues"].includes(fact.modelData.action) ? backend.openOnGitHub(page.project.repo, fact.modelData.action) : window.act(fact.modelData.action, page.path)
                        }
                        Dot { visible: fact.modelData.level === 3; anchors { right: parent.right; verticalCenter: parent.verticalCenter } }
                    }
                }
            }

            Line { Layout.fillWidth: true }
            ColumnLayout {
                id: commands
                property bool adding: false
                Layout.fillWidth: true
                spacing: 6
                SectionTitle { text: qsTr("Saved commands"); action: commands.adding ? "" : qsTr("Add"); onTriggered: { commands.adding = true; line.forceActiveFocus() } }
                Repeater {
                    model: page.project.commands || []
                    delegate: Item {
                        id: saved
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true; implicitHeight: 30
                        HoverHandler { id: overSaved }
                        Words { text: saved.modelData; font.family: monoFont; font.pixelSize: 13; anchors { left: parent.left; right: savedActions.left; rightMargin: 8; verticalCenter: parent.verticalCenter } }
                        Row {
                            id: savedActions
                            spacing: 4
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            IconButton { glyph: "close"; hint: qsTr("Remove this command"); opacity: overSaved.hovered || visualFocus ? 1 : 0; onClicked: backend.removeCommand(page.path, saved.index) }
                            AppButton { glyph: "play"; text: qsTr("Run"); Accessible.name: qsTr("Run %1").arg(saved.modelData); onClicked: backend.runCommand(page.path, saved.index) }
                        }
                    }
                }
                Words { visible: !(page.project.commands || []).length && !commands.adding; text: qsTr("None yet"); color: theme.dim }
                AppField {
                    id: line
                    visible: commands.adding
                    Layout.fillWidth: true
                    placeholderText: qsTr("Command, then Enter"); font.family: monoFont; font.pixelSize: 13
                    onAccepted: { backend.addCommand(page.path, text); text = ""; commands.adding = false }
                    Keys.onEscapePressed: { text = ""; commands.adding = false }
                }
            }

            Line { Layout.fillWidth: true }
            ColumnLayout {
                id: notes
                property bool editing: false
                Layout.fillWidth: true
                spacing: 8
                function save() { backend.setNotes(page.path, area.text); editing = false }
                SectionTitle { text: qsTr("Notes"); action: notes.editing ? qsTr("Save") : qsTr("Edit"); onTriggered: { if (notes.editing) { notes.save(); return } area.text = page.project.notes || ""; notes.editing = true; area.forceActiveFocus() } }
                Words { visible: !notes.editing; text: page.project.notes || qsTr("Nothing written yet"); color: page.project.notes ? theme.body : theme.dim; wrapMode: Text.Wrap; Layout.fillWidth: true }
                AppArea { id: area; visible: notes.editing; Layout.fillWidth: true; Layout.minimumHeight: 90; placeholderText: qsTr("Notes for yourself, kept outside the project"); Keys.onEscapePressed: notes.editing = false; onActiveFocusChanged: if (!activeFocus && notes.editing) notes.save() }
            }
        }
    }
}
