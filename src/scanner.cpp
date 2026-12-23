#include "scanner.h"

#include <QDir>
#include <QFileInfo>
#include <QQueue>
#include <QSet>
#include <QStorageInfo>
#include <sys/stat.h>

#include "util.h"

namespace scanner {

namespace {

constexpr int maxDepth = 9;

quint64 device(const QString &path) {
    struct stat info {};
    return ::lstat(QFile::encodeName(path).constData(), &info) == 0 ? quint64(info.st_dev) : 0;
}

// A network or phone mount inside the home folder could take minutes.
bool slowMount(const QString &path) {
    const QByteArray type = QStorageInfo(path).fileSystemType();
    return type.startsWith("nfs") || type.startsWith("fuse") || type == "cifs" || type == "smb3" || type == "9p"
           || type == "sshfs" || type == "autofs";
}

} // namespace

bool skipped(const QString &name, const QString &path) {
    static const QSet<QString> names{
        "node_modules", "bower_components", "__pycache__", "venv", "virtualenv", "site-packages", "target",
        "Trash", "lost+found", "snap", "DerivedData", "Pods", ".git"};
    if (names.contains(name) || name.endsWith(".app"))
        return true;
    // Hidden folders hold tools' own clones (.codex, .cargo, .local/share, .cache).
    if (name.startsWith('.'))
        return true;
    // Go's downloaded modules: ~/go/pkg.
    if (name == "pkg" && path == util::home() + "/go/pkg")
        return true;
    return QFileInfo::exists(path + "/pyvenv.cfg");
}

QList<Found> scan(const QStringList &roots, const std::atomic<bool> *cancel) {
    struct Folder { QString path; int depth; quint64 device; };
    QList<Found> found;
    QSet<QString> seen;
    QQueue<Folder> queue;
    for (const QString &root : roots) {
        const QString path = QFileInfo(root).canonicalFilePath();
        if (!path.isEmpty())
            queue.enqueue({path, 0, device(path)});
    }
    while (!queue.isEmpty()) {
        if (cancel && cancel->load())
            break;
        const Folder folder = queue.dequeue();
        if (seen.contains(folder.path))
            continue;
        seen.insert(folder.path);
        if (const auto location = git::locate(folder.path))
            found << Found{*location, git::remotes(location->commonDir), git::headBranch(location->gitDir)};
        if (folder.depth >= maxDepth)
            continue;
        // Clones can hold more clones, so the walk goes on below one.
        const auto entries = QDir(folder.path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : entries) {
            const QString path = entry.absoluteFilePath();
            if (skipped(entry.fileName(), path))
                continue;
            const quint64 on = device(path);
            if (on != folder.device && slowMount(path))
                continue;
            queue.enqueue({path, folder.depth + 1, on});
        }
    }
    return found;
}

} // namespace scanner
