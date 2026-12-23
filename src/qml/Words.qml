import QtQuick

// Text as Vibe shows it: never markup, because names and descriptions come
// from repositories.
Text {
    color: theme.body
    font.pixelSize: 14
    textFormat: Text.PlainText
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
}
