import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The first run: install the GitHub CLI, connect, and find what is here.
ScrollPage {
    id: page
    readonly property var account: backend.account
    readonly property int step: account.status === "missing" || account.status === "checking" ? 1 : account.status === "signedOut" ? 2 : 3
    readonly property bool found: step === 3 && backend.ready && account.refreshing !== true
    property bool myself: false

    component Step: RowLayout {
        id: row
        property int number
        property string title
        property string done
        property string later
        default property alias content: slot.data
        readonly property bool finished: page.step > number
        readonly property bool now: page.step === number
        width: parent.width
        spacing: 14
        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 26; implicitHeight: 26; radius: 13 * theme.round
            color: row.finished || row.now ? theme.accent : theme.button
            Glyph { visible: row.finished; anchors.centerIn: parent; name: "check"; size: 14; color: theme.accentForeground }
            Words { visible: !row.finished; anchors.centerIn: parent; text: row.number; font.pixelSize: 13; font.weight: Font.DemiBold; color: row.now ? theme.accentForeground : theme.body }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Heading { text: row.finished && row.done ? row.done : row.title; font.pixelSize: 15; Layout.fillWidth: true; Layout.topMargin: 3 }
            Words { visible: !row.now && text !== ""; text: row.later; color: theme.dim; wrapMode: Text.Wrap; Layout.fillWidth: true }
            ColumnLayout { id: slot; visible: row.now; Layout.fillWidth: true; spacing: 14 }
        }
    }
    Column {
        width: Math.min(575, parent.width)
        readonly property real start: Math.max(0, Math.min(72 - page.margin, (parent.width - width) / 2))
        x: window.mirrored ? parent.width - width - start : start
        topPadding: 32
        spacing: 26
        Image { anchors.left: parent.left; source: "qrc:/vibe.svg"; width: 72; height: 72; sourceSize: Qt.size(144, 144) }
        Column {
            width: parent.width; spacing: 6
            Heading { text: qsTr("Set up Vibe"); font.pixelSize: 28; width: parent.width }
            Words { text: qsTr("Three steps, then all your repositories are here."); font.pixelSize: 15; width: parent.width; wrapMode: Text.Wrap }
        }
        Step {
            number: 1; title: qsTr("Install the GitHub CLI"); done: qsTr("GitHub CLI installed"); later: page.account.version ? qsTr("Version %1").arg(page.account.version) : ""
            Words { text: qsTr("Vibe uses it to sign in and to clone. It is not on this computer yet."); wrapMode: Text.Wrap; Layout.fillWidth: true }
            Code { visible: text !== ""; text: page.account.command || ""; Layout.fillWidth: true }
            Words { visible: page.account.download === true; text: qsTr("There is no package for your system, so Vibe downloads the official release from github.com/cli/cli, checks it, and puts it in ~/.local/bin."); wrapMode: Text.Wrap; color: theme.dim; Layout.fillWidth: true }
            Row {
                spacing: 8
                AppButton { implicitHeight: 42; primary: true; glyph: "download"; text: qsTr("Install"); onClicked: { page.myself = false; backend.installGh() } }
                AppButton { implicitHeight: 42; flat: true; text: qsTr("I will do it myself"); onClicked: { page.myself = true; if (page.account.command) backend.copy(page.account.command, qsTr("Command copied")) } }
            }
            Words { text: page.myself ? qsTr("Vibe goes on by itself once gh is installed.") : page.account.download ? qsTr("Opens a terminal that shows the download.") : qsTr("Opens a terminal so you can type your password."); color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; Layout.fillWidth: true }
            AppButton { visible: page.myself; flat: true; ink: theme.dim; text: qsTr("Check again"); onClicked: backend.checkGh() }
        }
        Step {
            number: 2; title: qsTr("Connect your GitHub account"); done: qsTr("Connected as %1").arg(page.account.login || ""); later: finished ? "" : qsTr("You enter a short code on github.com")
            SignInStep { Layout.fillWidth: true }
        }
        Step {
            number: 3; title: qsTr("Find projects already on this computer"); later: qsTr("Looks through your home folder for clones")
            Words { visible: !page.found; text: qsTr("Looking through your home folder"); color: theme.dim }
            Words { visible: page.found; text: qsTr("%1 of your %2 repositories are already here.").arg(backend.counts.here || 0).arg(backend.counts.repos || 0); Layout.fillWidth: true; wrapMode: Text.Wrap }
            AppButton { visible: page.found; implicitHeight: 42; primary: true; text: qsTr("Show my repositories"); onClicked: { window.setupDone = true; window.go("github") } }
        }
    }
}
