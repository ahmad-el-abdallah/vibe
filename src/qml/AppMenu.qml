import QtQuick
import QtQuick.Controls.Basic

Menu {
    id: menu
    // [{text, glyph, action, checked, enabled}], or {line: true}
    property var entries: []
    signal chosen(var entry)

    padding: 5
    implicitWidth: 240
    background: Rectangle { color: theme.panel; border.color: theme.outline; radius: 8 * theme.round }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: window.reducedMotion ? 0 : 90 } }

    Instantiator {
        model: menu.entries
        delegate: AppMenuItem { entry: modelData; onTriggered: menu.chosen(modelData) }
        onObjectAdded: (index, object) => menu.insertItem(index, object)
        onObjectRemoved: (index, object) => menu.removeItem(object)
    }
}
