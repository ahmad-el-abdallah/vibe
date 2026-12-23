import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: window

    property string page: "projects"
    property string pageArgument
    property string lastPage: "projects"
    readonly property bool mirrored: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool reducedMotion: theme.reducedMotion
    readonly property bool narrow: width < 1060
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.cursorPosition !== undefined
    readonly property bool keyboardMoved: activeFocusItem !== null && activeFocusItem.focusReason !== undefined
                                          && (activeFocusItem.focusReason === Qt.TabFocusReason || activeFocusItem.focusReason === Qt.BacktabFocusReason)
    readonly property string gitHubState: backend.account.status
    // Only while there is nothing at all to show; later problems stay on the
    // GitHub page, with the projects still in reach.
    readonly property bool settingUp: !setupDone && (!backend.demo || startPage.startsWith("setup")) && (gitHubState === "missing" || gitHubState === "signedOut" || setupStarted)
    property bool setupStarted: false
    property bool setupDone: false
    onSettingUpChanged: if (settingUp) setupStarted = true

    width: 1440
    height: 960
    minimumWidth: 640
    minimumHeight: 480
    visible: true
    title: page === "project" && backend.project.name ? backend.project.name + " - Vibe" : "Vibe"
    color: theme.background

    function go(name, argument) {
        if (page !== "project") lastPage = page
        pageArgument = argument || ""
        if (name === "project") backend.openProject(pageArgument)
        else if (name === "logs" && pageArgument) backend.showLogs(pageArgument)
        else if (name === "projects") backend.showCollection(pageArgument)
        page = name
        body.forceActiveFocus()
    }
    function back() { go(lastPage === "project" ? "projects" : lastPage, lastPage === "projects" ? backend.collection : "") }
    function ask(sheet, properties) { sheets.open(sheet, properties || {}) }
    function act(action, argument) {
        if (action === "push") backend.push(argument)
        else if (action === "pull") backend.pull(argument)
        else if (action === "review") { go("backups"); backend.startReview(argument) }
        else if (action === "logs") go("logs", argument)
        else if (action === "open") go("project", argument)
        else if (action === "init") backend.initGit(argument)
        else if (action === "create") ask("CreateRepoSheet", { path: argument })
        else if (action === "https") ask("HttpsSheet", { path: argument })
        else if (action === "terminal") backend.openTerminal(argument)
        else if (action === "docker") backend.setDocker(true)
        else if (action === "settings") go("settings")
        else if (action === "undoMove") backend.undoMove()
        else if (action === "undoRemoval") backend.undoRemoval(argument)
        else if (action === "link") backend.openUrl(argument)
        else if (action === "hide") backend.hideFromBackups(argument)
    }

    Component.onCompleted: {
        // The demo can also start on a question, a review or the first run, for tests and pictures.
        if (settingUp) page = "github"
        else if (backend.demo && startPage.startsWith("review:")) act("review", startPage.slice(7))
        else if (backend.demo && startPage.includes("Sheet")) {
            const [sheet, path] = startPage.split(":")
            Qt.callLater(ask, sheet, path ? { path: path, fullName: path } : {})
        } else if (startPage.startsWith("project:")) go("project", startPage.slice(8))
        else if (startPage in pages.files) go(startPage)
        else if (backend.projects.count === 0 && !backend.hero.path) page = "github"
        body.forceActiveFocus()
    }
    onActiveChanged: backend.windowActive(active)
    onClosing: close => {
        const why = backend.unfinished()
        if (why && !sheets.leaving) { close.accepted = false; ask("LeaveSheet", { why: why }) }
    }

    Connections {
        target: backend
        function onNotify(text, kind, action, argument) { toasts.show(text, kind, action, argument) }
        function onRunQuestion(question) { window.ask("RunSheet", { question: question }) }
        function onPushQuestion(question) { window.ask("PushSheet", { question: question }) }
        function onShowPage(page, argument) { search.close(); sheets.close(); window.go(page, argument) }
        function onRemoved(path) { if (window.page === "project" && window.pageArgument === path) window.back() }
        function onRaiseRequested() { window.show() }
        function onOpenSearchItem(what, argument) {
            if (what === "new") window.ask("NewProjectSheet")
            else if (what === "cloneAll") window.ask("CloneAllSheet")
            else if (what === "shortcuts") window.ask("ShortcutsSheet")
            else if (what === "clone") { window.go("github"); window.clone(argument) }
        }
    }
    function clone(fullName) {
        const problem = backend.clone(fullName)
        if (problem === "exists") ask("CloneSheet", { fullName: fullName, taken: true })
        else if (problem) toasts.show(problem, "bad", "", "")
    }

    Shortcut { sequence: "Ctrl+K"; enabled: !settingUp; onActivated: search.open() }
    Shortcut { sequence: "Ctrl+N"; enabled: !settingUp; onActivated: window.ask("NewProjectSheet") }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.refresh() }
    Shortcut { sequence: "F5"; onActivated: backend.refresh() }
    Shortcut { sequence: "Ctrl+,"; enabled: !settingUp; onActivated: window.go("settings") }
    Shortcut { sequence: "Ctrl+Q"; onActivated: window.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: window.close() }
    Shortcut { sequence: "F1"; onActivated: window.ask("ShortcutsSheet") }
    Shortcut { sequence: "?"; enabled: !window.typing; onActivated: window.ask("ShortcutsSheet") }
    Shortcut { sequence: "/"; enabled: !window.typing && !settingUp; onActivated: { const p = pages.current; if (p && p.focusSearch) p.focusSearch(); else search.open() } }
    Shortcut { sequence: "Escape"; enabled: !settingUp; onActivated: window.typing ? body.forceActiveFocus() : backend.review.path ? backend.closeReview() : window.page === "project" ? window.back() : undefined }
    Shortcut { sequence: "Alt+Left"; enabled: window.page === "project"; onActivated: window.back() }
    Instantiator {
        model: ["projects", "github", "running", "threads", "containers", "logs", "backups"]
        delegate: Shortcut { required property int index; required property string modelData; sequence: "Ctrl+" + (index + 1); enabled: !window.settingUp; onActivated: window.go(modelData) }
    }

    Item {
        id: body
        anchors.fill: parent
        focus: true
        LayoutMirroring.enabled: window.mirrored
        LayoutMirroring.childrenInherit: true

        Loader {
            anchors.fill: parent
            active: window.settingUp
            source: active ? "SetupPage.qml" : ""
        }

        TopBar {
            id: top
            visible: !window.settingUp
            anchors { left: parent.left; right: parent.right; top: parent.top }
            onSearchClicked: search.open()
        }
        SideBar {
            id: side
            visible: !window.settingUp
            anchors { left: parent.left; top: top.bottom; bottom: parent.bottom }
        }
        Item {
            id: pages
            visible: !window.settingUp
            anchors { left: side.right; right: parent.right; top: top.bottom; bottom: parent.bottom }
            readonly property var files: ({ projects: "ProjectsPage", github: "GitHubPage", running: "RunningPage", threads: "ThreadsPage",
                                            containers: "ContainersPage", logs: "LogsPage", backups: "BackupsPage", settings: "SettingsPage", project: "ProjectPage" })
            property var current: null
            Repeater {
                // A page stays once it was opened, so it keeps its place.
                model: Object.keys(pages.files)
                delegate: Loader {
                    id: loader
                    required property string modelData
                    readonly property bool shown: window.page === modelData && pages.visible
                    anchors.fill: parent
                    visible: shown
                    enabled: shown
                    active: false
                    source: pages.files[modelData] + ".qml"
                    onShownChanged: if (shown) { active = true; pages.current = item }
                    onLoaded: if (shown) pages.current = item
                    Component.onCompleted: if (shown) active = true
                }
            }
        }
    }

    SearchPanel { id: search }
    Sheets { id: sheets }
    Toasts { id: toasts }
}
