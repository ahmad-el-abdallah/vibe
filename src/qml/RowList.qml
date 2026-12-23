import QtQuick
import QtQuick.Controls.Basic

// A list that is one stop for Tab: the arrows move through it, Enter does the
// row's main action, and Tab goes on to the row's own buttons.
ListView {
    id: list
    signal activated(int row)
    signal menuWanted(int row)
    readonly property bool keyboard: activeFocus
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    activeFocusOnTab: count > 0
    currentIndex: 0
    highlightMoveDuration: 0
    highlightFollowsCurrentItem: true
    keyNavigationEnabled: true
    reuseItems: true
    cacheBuffer: 200
    Accessible.role: Accessible.List
    ScrollBar.vertical: Scroller {}
    Keys.onReturnPressed: if (currentIndex >= 0) activated(currentIndex)
    Keys.onEnterPressed: if (currentIndex >= 0) activated(currentIndex)
    Keys.onMenuPressed: if (currentIndex >= 0) menuWanted(currentIndex)
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Home) { currentIndex = 0; event.accepted = true }
        else if (event.key === Qt.Key_End) { currentIndex = count - 1; event.accepted = true }
        else if (event.key === Qt.Key_PageDown) { currentIndex = Math.min(count - 1, currentIndex + 10); event.accepted = true }
        else if (event.key === Qt.Key_PageUp) { currentIndex = Math.max(0, currentIndex - 10); event.accepted = true }
    }
}
