import QtQuick

// Opens one question at a time, made when it is needed.
Item {
    id: root
    property var current: null
    property bool leaving: false
    anchors.fill: parent

    function open(name, properties) {
        close()
        const component = Qt.createComponent(name + ".qml")
        if (component.status !== Component.Ready) { console.warn(component.errorString()); return }
        current = component.createObject(root, properties)
        current.closed.connect(((sheet) => () => { if (root.current === sheet) root.current = null; sheet.destroy() })(current))
    }
    function close() { if (current) current.close() }
}
