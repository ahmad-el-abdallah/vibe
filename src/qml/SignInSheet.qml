import QtQuick
import QtQuick.Layouts
Sheet {
    id: sheet
    property string before
    property int accounts: 0
    title: backend.account.status === "missing" ? qsTr("Install the GitHub CLI") : qsTr("Connect your GitHub account"); sheetWidth: 560
    Component.onCompleted: { before = backend.account.status + backend.account.login; accounts = (backend.account.accounts || []).length }
    onClosed: if (backend.account.signingIn) backend.cancelSignIn()
    Connections {
        target: backend
        function onAccountChanged() {
            const a = backend.account
            if (a.status === "connected" && !a.signingIn && (a.status + a.login !== sheet.before || (a.accounts || []).length > sheet.accounts)) sheet.close()
        }
    }
    ColumnLayout {
        visible: backend.account.status === "missing"
        Layout.fillWidth: true; spacing: 14
        Code { Layout.fillWidth: true; visible: text !== ""; text: backend.account.command || "" }
        AppButton { implicitHeight: 42; primary: true; glyph: "download"; text: qsTr("Install"); onClicked: backend.installGh() }
    }
    SignInStep { visible: backend.account.status !== "missing"; Layout.fillWidth: true }
}
