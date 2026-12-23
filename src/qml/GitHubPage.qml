import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page
    readonly property var account: backend.account
    readonly property var filter: backend.repoFilter
    readonly property var counts: backend.counts
    readonly property real margin: width > 700 ? 28 : 18
    readonly property real tableWidth: width - margin * 2
    readonly property int statusWidth: tableWidth > 820 ? 449 : 330
    readonly property int languageWidth: tableWidth > 960 ? 112 : 0
    readonly property int pushedWidth: tableWidth > 820 ? 90 : 0
    readonly property bool connected: account.status === "connected" || account.status === "checking"
    function focusSearch() { search.forceActiveFocus() }

    ColumnLayout {
        id: head
        x: page.margin; y: 24
        width: page.tableWidth
        spacing: 0
        PageHeader {
            Layout.fillWidth: true
            title: "GitHub"
            text: {
                if (page.account.status === "missing") return qsTr("The GitHub CLI is missing, so this is the list from last time")
                if (page.account.status === "signedOut") return qsTr("Not signed in, so this is the list from last time")
                const all = qsTr("%Ln repositories from %1", "", page.counts.repos || 0).arg(page.account.login || "GitHub")
                if (page.account.offline) return all + ", " + (page.account.checked ? qsTr("offline, last %1").arg(page.account.checked) : qsTr("offline"))
                return page.account.checked ? all + ", " + page.account.checked : all
            }
            AppButton { implicitHeight: 34; glyph: "refresh"; text: page.width > 760 ? qsTr("Refresh") : ""; hint: text ? "" : qsTr("Refresh"); busy: page.account.refreshing === true; visible: page.connected; onClicked: backend.refresh() }
            AppButton { implicitHeight: 34; glyph: "download"; text: qsTr("Clone all missing"); visible: page.connected && (page.counts.missing || 0) > 0; onClicked: window.ask("CloneAllSheet") }
            AppButton { implicitHeight: 34; primary: true; text: qsTr("Connect GitHub"); visible: !page.connected; onClicked: window.ask("SignInSheet") }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.topMargin: 16
            visible: (page.account.error || "") !== ""
            implicitHeight: problem.implicitHeight + 20
            radius: 7 * theme.round; color: theme.panel
            Row {
                anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                spacing: 10
                Glyph { name: "warning"; color: theme.bad; anchors.verticalCenter: parent.verticalCenter }
                Words { id: problem; text: qsTr("GitHub answered: %1").arg(page.account.error || ""); wrapMode: Text.Wrap; width: parent.width - 30; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        GridLayout {
            Layout.fillWidth: true; Layout.topMargin: 18
            // By the words' own width: they are longer in some languages.
            readonly property real wide: places.implicitWidth + filters.implicitWidth + 40
            columns: page.tableWidth > wide + 269 ? 4 : page.tableWidth > wide ? 3 : 1
            columnSpacing: 9; rowSpacing: 10
            AppField {
                id: search
                glyph: "search"; placeholderText: qsTr("Filter repositories")
                Layout.preferredWidth: 260; Layout.fillWidth: parent.columns < 4; Layout.columnSpan: parent.columns === 3 ? 3 : 1
                onTextChanged: backend.setRepoFilter("text", text)
                Keys.onEscapePressed: text ? text = "" : list.forceActiveFocus()
                Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason)
            }
            Tabs {
                id: places
                label: qsTr("Where the repositories are")
                value: page.filter.tab
                options: [{ text: qsTr("All"), value: "all", count: page.counts.all || 0 }, { text: qsTr("On this computer"), value: "here", count: page.counts.here || 0 },
                          { text: qsTr("Not cloned"), value: "missing", count: page.counts.missing || 0 }]
                onPicked: v => backend.setRepoFilter("tab", v)
            }
            Item { visible: parent.columns > 1; Layout.fillWidth: true }
            Row {
                id: filters
                Layout.leftMargin: parent.columns > 1 ? 0 : -10
                spacing: 4
                AppButton {
                    id: shown
                    flat: true; implicitHeight: 34
                    text: page.filter.visibility === "public" ? qsTr("Public") : page.filter.visibility === "private" ? qsTr("Private") : qsTr("Any visibility")
                    tail: 21
                    onClicked: shownMenu.popup(shown, 0, height + 4)
                    Glyph { name: "down"; size: 12; color: theme.dim; anchors { right: parent.right; rightMargin: 13; verticalCenter: parent.verticalCenter } }
                    AppMenu {
                        id: shownMenu
                        implicitWidth: 260
                        entries: [{ text: qsTr("Any visibility"), checked: page.filter.visibility === "", key: "visibility", value: "" },
                                  { text: qsTr("Public"), checked: page.filter.visibility === "public", key: "visibility", value: "public" },
                                  { text: qsTr("Private"), checked: page.filter.visibility === "private", key: "visibility", value: "private" },
                                  { text: qsTr("Show archived"), checked: page.filter.archived, key: "archived", value: !page.filter.archived },
                                  { text: qsTr("Show forks"), checked: page.filter.forks, key: "forks", value: !page.filter.forks },
                                  { text: qsTr("Show organisations and shared"), checked: page.filter.others, key: "others", value: !page.filter.others }]
                        onChosen: e => backend.setRepoFilter(e.key, e.value)
                    }
                }
                Dropdown {
                    flat: true; implicitHeight: 34
                    value: page.filter.language
                    options: [{ text: qsTr("Any language"), value: "" }].concat(backend.repoLanguages.map(l => ({ text: l, value: l })))
                    onPicked: v => backend.setRepoFilter("language", v)
                }
                Dropdown {
                    flat: true; implicitHeight: 34
                    value: page.filter.sort
                    options: [{ text: qsTr("Last pushed"), value: "pushed" }, { text: qsTr("Name"), value: "name" }, { text: qsTr("Size"), value: "size" }]
                    onPicked: v => backend.setRepoFilter("sort", v)
                }
            }
        }
        Item {
            Layout.fillWidth: true; Layout.topMargin: 5
            implicitHeight: 34
            visible: list.count > 0
            Words { text: qsTr("Repository"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.left; leftMargin: 50; verticalCenter: parent.verticalCenter } }
            Words { visible: page.languageWidth > 0; text: qsTr("Language"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -(page.statusWidth + page.pushedWidth + page.languageWidth); verticalCenter: parent.verticalCenter } }
            Words { visible: page.pushedWidth > 0; text: qsTr("Pushed"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -(page.statusWidth + page.pushedWidth); verticalCenter: parent.verticalCenter } }
            Words { text: qsTr("On this computer"); color: theme.dim; font.pixelSize: 13; anchors { left: parent.right; leftMargin: -page.statusWidth; verticalCenter: parent.verticalCenter } }
        }
    }

    RowList {
        id: list
        anchors { top: head.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        model: backend.repos
        Accessible.name: qsTr("Repositories")
        bottomMargin: 24
        delegate: RepoRow { width: ListView.view.width; margin: page.margin; statusWidth: page.statusWidth; languageWidth: page.languageWidth; pushedWidth: page.pushedWidth; view: list }
        onActivated: row => { const r = backend.repos.get(row); r.path ? window.go("project", r.path) : r.status === "missing" ? window.clone(r.fullName) : undefined }
        onMenuWanted: row => { if (currentItem) currentItem.openMenu() }
    }

    Column { // the shape of the list while it loads the first time
        anchors { top: head.bottom; topMargin: 34; left: parent.left; right: parent.right; margins: page.margin }
        visible: backend.repos.count === 0 && page.account.refreshing === true
        spacing: 18
        Repeater {
            model: 6
            delegate: Row {
                spacing: 16
                Rectangle { width: 34; height: 34; radius: 7 * theme.round; color: theme.panel }
                Column { spacing: 8; Rectangle { width: 150 + (index * 37) % 90; height: 11; radius: 4; color: theme.panel } Rectangle { width: 330 - (index * 53) % 120; height: 10; radius: 4; color: theme.panel } }
            }
        }
    }
    Empty {
        id: empty
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 60
        visible: backend.repos.count === 0 && page.account.refreshing !== true
        readonly property bool none: !page.counts.repos
        glyph: none ? "github" : "search"
        title: !page.connected ? qsTr("Connect GitHub to see your repositories") : none ? (page.account.offline ? qsTr("GitHub can't be reached") : qsTr("No repositories yet")) : qsTr("No repository matches")
        text: !page.connected ? "" : none ? (page.account.offline ? qsTr("Check your internet connection, then refresh.") : qsTr("New repositories on GitHub show up here. You can also start one with New project.")) : qsTr("Change the filters, or clear them to see everything.")
        AppButton { visible: !empty.none; text: qsTr("Clear filters"); onClicked: { search.text = ""; for (const [k, v] of [["tab", "all"], ["visibility", ""], ["language", ""], ["archived", true], ["forks", true]]) backend.setRepoFilter(k, v) } }
    }
}
