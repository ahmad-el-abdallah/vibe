import QtQuick
import QtQuick.Controls.Basic

ScrollPage {
    id: page
    readonly property var docker: backend.dockerState
    onVisibleChanged: backend.setLive(visible)
    Component.onCompleted: if (visible) backend.setLive(true)
    PageHeader {
        width: parent.width
        title: qsTr("Containers")
        text: page.docker.installed ? page.docker.text : ""
        AppButton { implicitHeight: 34; visible: page.docker.installed && !page.docker.up && page.docker.canControl; primary: true; busy: page.docker.busy; enabled: !busy; text: qsTr("Start %1").arg(page.docker.name); onClicked: backend.setDocker(true) }
    }
    Words {
        visible: (page.docker.error || "") !== ""
        width: parent.width; topPadding: 14
        text: page.docker.error || ""; color: theme.bad; wrapMode: Text.Wrap
    }
    Repeater {
        model: backend.containers
        delegate: ContainerRow { width: parent ? parent.width : 0; numbers: true; onLogs: window.go("logs") }
    }
    Item {
        width: parent.width; height: 360
        visible: backend.containers.count === 0
        Empty {
            anchors.centerIn: parent
            glyph: "cube"
            title: !page.docker.installed ? qsTr("Docker is not installed") : qsTr("No containers")
            text: !page.docker.installed ? qsTr("Vibe also works with Podman. Without either, projects that need no containers run as usual.") : qsTr("Projects with a compose file show their containers here.")
        }
    }
}
