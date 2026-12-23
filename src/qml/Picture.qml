import QtQuick
import QtQuick.Window

// A project's picture from its README, or a quiet icon when it has none.
Item {
    id: root
    property var picture: ({})
    property int size: 34
    property string mode: "square"      // square, fit or cover
    property real corner: size * .2
    property string fallback: "branch"
    readonly property bool has: !!(picture && picture.oid)

    width: size
    height: size

    Rectangle {
        anchors.fill: parent
        visible: !root.has && root.mode === "square"
        radius: root.corner * theme.round
        color: theme.panel
        Glyph { anchors.centerIn: parent; name: root.fallback; size: root.size * .45; color: theme.dim }
    }
    Image {
        anchors.centerIn: parent
        width: root.width; height: root.height
        visible: root.has
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        readonly property real dpr: Screen.devicePixelRatio
        sourceSize: Qt.size(Math.ceil(root.width * dpr), Math.ceil(root.height * dpr))
        source: root.has && root.width > 0 ? "image://picture/" + root.picture.oid + "/" + root.mode + "/" + Math.round(root.corner * theme.round * dpr) : ""
    }
}
