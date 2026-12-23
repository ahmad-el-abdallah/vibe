import QtQuick
import QtQuick.Layouts

// Connecting GitHub through its own tool: a code to enter on github.com.
ColumnLayout {
    id: step
    readonly property var account: backend.account
    readonly property bool waiting: (account.code || "") !== ""
    spacing: 14
    Words {
        Layout.fillWidth: true; wrapMode: Text.Wrap
        text: step.waiting ? (step.account.copied ? qsTr("Enter this code on github.com. It is already copied.") : qsTr("Enter this code on github.com.")) : qsTr("You enter a short code on github.com")
    }
    Rectangle {
        visible: step.waiting
        Layout.fillWidth: true
        implicitHeight: 74; radius: 7 * theme.round
        color: theme.panel; border.color: theme.outline
        TextInput {
            anchors.centerIn: parent
            text: step.account.code || ""; readOnly: true; selectByMouse: true
            color: theme.foreground; selectionColor: theme.accent; selectedTextColor: theme.accentForeground
            font.family: monoFont; font.pixelSize: 34; font.letterSpacing: 3
            Accessible.name: qsTr("One-time code %1").arg(text)
        }
    }
    Row {
        spacing: 8
        AppButton { visible: !step.waiting; implicitHeight: 42; primary: true; glyph: "github"; busy: step.account.signingIn === true; enabled: !busy; text: step.account.signInError ? qsTr("Try again") : qsTr("Connect GitHub"); onClicked: backend.signIn() }
        AppButton { visible: step.waiting; implicitHeight: 42; primary: true; glyph: "external"; text: qsTr("Open github.com"); onClicked: backend.openSignInPage() }
        AppButton { visible: step.waiting; implicitHeight: 42; glyph: "copy"; text: qsTr("Copy code"); onClicked: backend.copy(step.account.code, qsTr("Code copied")) }
        AppButton { visible: step.account.signingIn === true; implicitHeight: 42; flat: true; text: qsTr("Cancel"); onClicked: backend.cancelSignIn() }
    }
    Row {
        visible: step.waiting
        spacing: 8
        Dot { level: 1; anchors.verticalCenter: parent.verticalCenter }
        Words { text: qsTr("Waiting for you to approve it"); color: theme.dim; font.pixelSize: 13 }
    }
    Words { visible: (step.account.signInError || "") !== ""; text: step.account.signInError || ""; color: theme.bad; wrapMode: Text.Wrap; Layout.fillWidth: true }
    Words { text: qsTr("The GitHub CLI keeps your sign-in. Vibe never sees or stores it."); color: theme.dim; font.pixelSize: 13; wrapMode: Text.Wrap; Layout.fillWidth: true }
}
