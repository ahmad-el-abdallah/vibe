import QtQuick
import QtQuick.Controls.Basic

// A button that shows its choice and opens the others.
AppButton {
    id: control
    // [{text, value}]
    property var options: []
    property var value
    signal picked(var value)
    readonly property var current: { for (const o of options) if (o.value === value) return o; return options.length ? options[0] : null }

    text: current ? (current.shown || current.text) : ""
    rightPadding: leftPadding + 20
    onClicked: menu.popup(control, 0, control.height + 4)
    Keys.onDownPressed: click()
    Accessible.role: Accessible.ButtonDropDown
    Glyph {
        name: "down"; size: 12; color: theme.dim
        anchors { right: parent.right; rightMargin: control.leftPadding - 2; verticalCenter: parent.verticalCenter }
    }
    AppMenu {
        id: menu
        implicitWidth: Math.max(180, control.width)
        entries: control.options.map(o => ({ text: o.text, value: o.value, checked: o.value === control.value }))
        onChosen: entry => control.picked(entry.value)
    }
}
