#include "remover.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include "gitrepo.h"
#include "proc.h"
#include "remoteurl.h"
#include "runner.h"
#include "util.h"

namespace remover {

namespace {

QString tr(const char *text, int n = -1) { return QCoreApplication::translate("remover", text, nullptr, n); }

using mover::Finding;

} // namespace

QList<Finding> check(const QString &path, const Situation &situation) {
    QList<Finding> found;
    if (!QFileInfo(path).isDir())
        return {Finding{Finding::Blocking, "gone", tr("%1 is not there any more").arg(util::tilde(path)), {}}};
    if (util::inside(util::home(), path) || util::inside(situation.vibeFolder, path))
        return {Finding{Finding::Blocking, "place", tr("This folder holds more than this project"), tr("Vibe does not delete it.")}};

    // Work that exists nowhere else.
    if (const auto at = git::locate(path)) {
        const git::State state = git::inspect(path);
        int commits = 0;
        for (const git::Branch &branch : state.branches)
            commits += branch.unpushed;
        if (!state.valid)
            found << Finding{Finding::Warning, "git", tr("Git can't read this project"), state.error};
        if (state.uncommitted > 0)
            found << Finding{Finding::Warning, "uncommitted", tr("%Ln uncommitted changes", state.uncommitted), tr("They are only in this folder.")};
        if (commits > 0)
            found << Finding{Finding::Warning, "commits", tr("%Ln commits not pushed", commits), tr("They are only in this folder.")};
        if (state.stashes > 0)
            found << Finding{Finding::Warning, "stashes", tr("%Ln stashes, only on this computer", state.stashes), {}};
        if (state.valid && state.uncommitted == 0 && commits == 0 && state.stashes == 0)
            found << Finding{Finding::Good, "git", tr("Everything is pushed"), {}};
        // What git leaves out on purpose is easily forgotten.
        const auto ignored = proc::run({"git", {"-C", path, "-c", "core.quotePath=false", "ls-files", "--others", "--ignored", "--exclude-standard", "--directory", "--",
                                                ":(glob)**/.env", ":(glob)**/.env.*"}, {}, {}, 30000, {}});
        if (const QStringList files = QString::fromUtf8(ignored.out).split('\n', Qt::SkipEmptyParts); ignored.ok() && !files.isEmpty())
            found << Finding{Finding::Warning, "ignored", tr("%Ln files with settings that git ignores", int(files.size())), files.mid(0, 4).join(", ")};
        if (at->kind == git::Location::Clone && QFileInfo(at->commonDir + "/worktrees").isDir() && !QDir(at->commonDir + "/worktrees").isEmpty())
            found << Finding{Finding::Warning, "worktrees", tr("Other worktrees belong to this project"), tr("They stop working without this folder.")};
    } else {
        found << Finding{Finding::Warning, "git", tr("Not in git yet"), tr("This folder is the only copy.")};
    }

    QStringList inside;
    for (const QString &other : situation.projects)
        if (other != path && util::inside(other, path))
            inside << util::tilde(other);
    if (!inside.isEmpty())
        found << Finding{Finding::Warning, "projects", tr("%Ln other projects are inside this folder", int(inside.size())), inside.mid(0, 4).join(", ")};

    if (const QStringList running = mover::containersUsing(path, situation.docker, true); !running.isEmpty())
        found << Finding{Finding::Blocking, "containers", tr("%Ln running containers use this folder", int(running.size())),
                         tr("Stop them first: %1").arg(running.mid(0, 6).join(", "))};
    if (situation.ownService) {
        found << Finding{Finding::Warning, "service", tr("It is running now"), tr("Vibe stops it first.")};
    } else if (const auto processes = mover::processesIn(path); !processes.isEmpty()) {
        QStringList names;
        for (const mover::Process &process : processes)
            names << process.name;
        names.removeDuplicates();
        found << Finding{Finding::Warning, "processes", tr("%Ln running programs use this folder", int(processes.size())),
                         tr("Close them first, or they go on working in the trash: %1").arg(names.mid(0, 6).join(", "))};
    }
    QStringList units = mover::unitsNaming(path);
    units.removeAll(Runner::unitName(path)); // Vibe takes its own away
    if (!units.isEmpty())
        found << Finding{Finding::Warning, "units", tr("%Ln system services use this folder", int(units.size())), units.mid(0, 4).join(", ")};
    return found;
}

Outcome trash(const QString &path) {
    // Qt makes the trash, but not the folder around it.
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    QString at;
    if (QFile::moveToTrash(path, &at) && !QFileInfo::exists(path))
        return {true, {}, at};
    return {false, tr("The folder could not be put in the trash, so it was left as it is."), {}};
}

Outcome restore(const QString &trashed, const QString &path) {
    if (trashed.isEmpty() || !QFileInfo::exists(trashed))
        return {false, tr("It is not in the trash any more."), {}};
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (mover::renameNew(trashed, path) != 0)
        return {false, QFileInfo::exists(path) ? tr("%1 already exists").arg(util::tilde(path)) : tr("The folder could not be taken out of the trash."), {}};
    // <trash>/files/name has its note in <trash>/info/name.trashinfo.
    const QFileInfo file(trashed);
    if (file.dir().dirName() == "files")
        QFile::remove(QFileInfo(file.absolutePath()).absolutePath() + "/info/" + file.fileName() + ".trashinfo");
    return {true, {}, {}};
}

void disconnect(const QString &path, const QStringList &fullNames) {
    const auto at = git::locate(path);
    if (!at)
        return;
    const QString sshConfig = QString::fromUtf8(util::readFile(util::home() + "/.ssh/config", 256 * 1024));
    for (const git::Remote &remote : git::remotes(at->commonDir))
        if (const auto url = RemoteUrl::parse(remote.url, sshConfig); url && url->github() && fullNames.contains(url->fullName(), Qt::CaseInsensitive))
            proc::run({"git", {"-C", path, "remote", "remove", remote.name}, {}, {}, 30000, {}});
}

} // namespace remover
