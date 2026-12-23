import QtQuick

// The AI tool Vibe's buttons use, and how it is drawn.
QtObject {
    readonly property string id: backend.aiTool
    readonly property string name: { for (const t of backend.aiTools) if (t.id === id) return t.name; return "" }
    readonly property string badge: id === "t3" ? "T3" : ""
    readonly property string glyph: id && id !== "t3" ? "sparkle" : ""
}
