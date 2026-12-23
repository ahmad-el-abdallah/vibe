import QtQuick

// What can be done with a project, from its card and its page.
AppMenu {
    id: menu
    property string path
    property string repo
    property string collection
    property bool inVibe: true
    property bool page: false
    implicitWidth: 250
    entries: {
        const list = []
        if (!page) list.push({ text: qsTr("Open project"), glyph: "projects", act: "open" }, { text: qsTr("Open in editor"), glyph: "code", act: "editor" },
                             { text: qsTr("Open terminal here"), glyph: "terminal", act: "terminal" }, { text: qsTr("Show files"), glyph: "folder", act: "files" })
        if (repo) list.push({ text: qsTr("Open on GitHub"), glyph: "github", act: "github" })
        list.push({ text: qsTr("Copy path"), glyph: "copy", act: "copy" }, { text: qsTr("Change how it runs"), glyph: "play", act: "run" })
        if (!inVibe) list.push({ text: qsTr("Move to Vibe"), glyph: "move", act: "move" })
        for (const c of backend.collections)
            list.push({ text: qsTr("In %1").arg(c.name), checked: c.id === collection, glyph: c.icon, act: "collection", id: c.id })
        list.push({ text: qsTr("Delete"), glyph: "trash", act: "delete", danger: true })
        return list
    }
    onChosen: e => {
        if (e.act === "open") window.go("project", path)
        else if (e.act === "editor") backend.openEditor(path)
        else if (e.act === "terminal") backend.openTerminal(path)
        else if (e.act === "files") backend.openFiles(path)
        else if (e.act === "github") backend.openOnGitHub(repo)
        else if (e.act === "copy") backend.copy(path, qsTr("Path copied"))
        else if (e.act === "run") backend.askRun(path, "save")
        else if (e.act === "move") window.ask("MoveSheet", { path: path })
        else if (e.act === "delete") window.ask("DeleteSheet", { path: path, fullName: repo })
        else if (e.act === "collection") backend.putInCollection(path, e.id)
    }
}
