#include "mover.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "gitrepo.h"
#include "proc.h"
#include "util.h"

namespace mover {

namespace {

QString tr(const char *text, int n = -1) { return QCoreApplication::translate("mover", text, nullptr, n); }

QString recordFile() { return util::stateDir() + "/moves.json"; }

QString linkTarget(const QString &path) {
    char target[4096];
    const auto n = ::readlink(QFile::encodeName(path).constData(), target, sizeof target);
    return n > 0 ? QFile::decodeName(QByteArray(target, n)) : QString();
}

} // namespace

int renameNew(const QString &from, const QString &to) {
    const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to);
    if (::syscall(SYS_renameat2, AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), 1 /* RENAME_NOREPLACE */) == 0)
        return 0;
    if (errno != EINVAL && errno != ENOSYS)
        return errno;
    // Some file systems don't know the flag.
    struct stat info {};
    if (::lstat(b.constData(), &info) == 0)
        return EEXIST;
    return ::rename(a.constData(), b.constData()) == 0 ? 0 : errno;
}

namespace {

QByteArray hashOf(const QString &path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result() : QByteArray();
}

void save(const Record &record) {
    QJsonArray moves = util::readJson(recordFile())["moves"].toArray();
    moves << QJsonObject{{"from", record.from}, {"to", record.to}, {"link", record.link}, {"when", record.when}};
    while (moves.size() > 20)
        moves.removeFirst();
    util::writeJson(recordFile(), {{"moves", moves}});
}

void forgetLast() {
    QJsonArray moves = util::readJson(recordFile())["moves"].toArray();
    if (!moves.isEmpty())
        moves.removeLast();
    util::writeJson(recordFile(), {{"moves", moves}});
}

// Linked worktrees and the clone remember each other by full path.
void repairWorktrees(const QString &path) {
    if (const auto at = git::locate(path); at && (at->kind == git::Location::Worktree || QFileInfo(at->commonDir + "/worktrees").isDir()))
        proc::run({"git", {"-C", path, "worktree", "repair"}, {}, {}, 30000, {}});
}

} // namespace

QList<Process> processesIn(const QString &folder) {
    QList<Process> found;
    const qint64 self = QCoreApplication::applicationPid();
    for (const QString &pid : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        const qint64 id = pid.toLongLong(&number);
        if (!number || id == self)
            continue;
        const QString base = "/proc/" + pid;
        bool uses = util::inside(linkTarget(base + "/cwd"), folder) || util::inside(linkTarget(base + "/exe"), folder);
        if (!uses) {
            const QDir fds(base + "/fd");
            for (const QString &fd : fds.entryList(QDir::Files | QDir::System | QDir::Dirs | QDir::NoDotAndDotDot))
                if (util::inside(linkTarget(fds.filePath(fd)), folder)) {
                    uses = true;
                    break;
                }
        }
        if (uses)
            found << Process{id, QString::fromUtf8(util::readFile(base + "/comm", 100)).trimmed()};
    }
    return found;
}

QStringList containersUsing(const QString &folder, const Situation &situation, bool running) {
    QStringList names;
    for (const Container &container : situation.containers) {
        bool uses = util::inside(QDir::cleanPath(container.workingDir), folder);
        for (const QString &mount : container.mounts)
            uses |= util::inside(mount, folder);
        if (uses && container.running() == running)
            names << container.service;
    }
    return names;
}

QStringList unitsNaming(const QString &folder) {
    QStringList units;
    const QByteArray needle = folder.toUtf8();
    for (const QString &place : {QString("/etc/systemd/system"), QString("/etc/systemd/user"), util::home() + "/.config/systemd/user"})
        for (QDirIterator it(place, {"*.service", "*.timer", "*.path", "*.mount", "*.conf"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString file = it.next();
            if (util::readFile(file, 256 * 1024).contains(needle) && !units.contains(QFileInfo(file).fileName()))
                units << QFileInfo(file).fileName();
        }
    return units;
}

QList<Finding> check(const QString &from, const QString &to, const Situation &situation, const std::atomic<bool> *cancel) {
    QList<Finding> found;
    auto stopped = [&] { return cancel && cancel->load(); };
    if (QFileInfo::exists(to) || QFileInfo(to).isSymLink())
        found << Finding{Finding::Blocking, "target", tr("%1 already exists").arg(util::tilde(to)), tr("Vibe never overwrites a folder. Choose another name.")};

    // Git
    if (const auto at = git::locate(from)) {
        const git::State state = git::inspect(from);
        const int branches = int(state.branches.size());
        if (!state.valid)
            found << Finding{Finding::Warning, "git", tr("Git can't read this project"), state.error};
        else if (state.uncommitted > 0)
            found << Finding{Finding::Good, "git",
                             tr("%1 and %2").arg(tr("%Ln uncommitted changes", state.uncommitted), tr("%Ln local branches", branches)),
                             tr("Moved exactly as they are")};
        else
            found << Finding{Finding::Good, "git", tr("No uncommitted changes"), tr("%Ln local branches", branches)};
        if (QFileInfo(at->commonDir + "/worktrees").isDir() && !QDir(at->commonDir + "/worktrees").isEmpty())
            found << Finding{Finding::Warning, "worktrees", tr("Other worktrees belong to this project"), tr("Vibe repairs their paths after the move.")};
    }
    if (stopped())
        return found;

    // Processes
    if (const QList<Process> processes = processesIn(from); !processes.isEmpty()) {
        QStringList names;
        for (const Process &process : processes)
            names << process.name;
        names.removeDuplicates();
        found << Finding{Finding::Blocking, "processes", tr("%Ln running programs use this folder", int(processes.size())),
                         tr("Close them first: %1").arg(names.mid(0, 6).join(", "))};
    } else {
        found << Finding{Finding::Good, "processes", tr("No running program uses this folder"), {}};
    }

    // Containers
    const QStringList running = containersUsing(from, situation, true), stoppedOnes = containersUsing(from, situation, false);
    if (!running.isEmpty())
        found << Finding{Finding::Blocking, "containers", tr("%Ln running containers use this folder", int(running.size())),
                         tr("Stop them first: %1").arg(running.mid(0, 6).join(", "))};
    else if (!stoppedOnes.isEmpty())
        found << Finding{Finding::Warning, "containers", tr("%Ln stopped containers use this folder", int(stoppedOnes.size())),
                         tr("They remember the old path. The link below keeps them working.")};
    else if (situation.dockerKnown)
        found << Finding{Finding::Good, "containers", tr("No Docker containers use this folder"), {}};
    else if (situation.dockerInstalled)
        found << Finding{Finding::Warning, "containers", tr("Docker is off, so its containers were not checked"),
                         tr("If some use this folder, the link below keeps them working.")};

    // systemd
    const QStringList units = unitsNaming(from);
    if (!units.isEmpty())
        found << Finding{Finding::Warning, "units", tr("%Ln system services use the old path", int(units.size())), units.mid(0, 4).join(", ")};

    // T3 Code
    if (!proc::find("t3").isEmpty() && !stopped()) {
        const auto r = proc::run({"t3", {"thread", "list", "--project", from, "--json"}, {}, {}, 20000, {}}, cancel);
        const int threads = int(QJsonDocument::fromJson(r.out).array().size());
        if (r.ok())
            found << Finding{Finding::Warning, "t3", tr("T3 Code project with %Ln threads", threads),
                             tr("T3 Code remembers the old path. The link below keeps it working.")};
    }

    // Python environments write their full path into every script.
    QStringList environments;
    for (QDirIterator it(from, {"pyvenv.cfg"}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext() && !stopped();) {
        const QString relative = QDir(from).relativeFilePath(QFileInfo(it.next()).path());
        if (relative.count('/') < 5)
            environments << relative;
    }
    if (!environments.isEmpty())
        found << Finding{Finding::Warning, "venv", tr("Python environment in %1").arg(environments.mid(0, 3).join(", ")),
                         tr("It stores its old path. Create it again after the move, or keep the link.")};

    // Files that mention the old path. Only what git tracks, or a walk is endless.
    QStringList files;
    if (git::locate(from)) {
        const auto grep = proc::run({"git", {"-C", from, "-c", "core.quotePath=false", "grep", "-lIF", "--untracked", "-e", from, "-e", util::tilde(from), "--"}, {}, {}, 60000, {}}, cancel);
        files = QString::fromUtf8(grep.out).split('\n', Qt::SkipEmptyParts);
    }
    if (!files.isEmpty())
        found << Finding{Finding::Warning, "paths", tr("%Ln files mention the old path", int(files.size())), files.mid(0, 3).join(", ")};
    return found;
}

bool sameTree(const QString &a, const QString &b, QString *difference) {
    auto differs = [&](const QString &path) {
        if (difference)
            *difference = path;
        return false;
    };
    const auto all = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
    auto entries = [&](const QString &root) {
        QStringList list;
        for (QDirIterator it(root, all, QDirIterator::Subdirectories); it.hasNext();)
            list << it.next().mid(root.size() + 1);
        list.sort();
        return list;
    };
    const QStringList names = entries(a);
    if (const QStringList others = entries(b); names != others)
        return differs(names.size() > others.size() ? names.value(others.size()) : others.value(names.size()));
    for (const QString &name : names) {
        struct stat x {}, y {};
        const QString p = a + "/" + name, q = b + "/" + name;
        if (::lstat(QFile::encodeName(p).constData(), &x) != 0 || ::lstat(QFile::encodeName(q).constData(), &y) != 0
            || x.st_mode != y.st_mode)
            return differs(name);
        if (S_ISLNK(x.st_mode) && linkTarget(p) != linkTarget(q))
            return differs(name);
        if (S_ISREG(x.st_mode)) {
            if (x.st_size != y.st_size)
                return differs(name);
            const QByteArray hash = hashOf(p);
            if (hash.isEmpty() || hash != hashOf(q))
                return differs(name);
        }
    }
    return true;
}

static Outcome relocate(const QString &from, const QString &to, const std::atomic<bool> *cancel, const Progress &progress, bool forceCopy) {
    QDir().mkpath(QFileInfo(to).absolutePath());
    int error = forceCopy ? EXDEV : renameNew(from, to);
    if (error == 0)
        return {true, {}};
    if (error == EEXIST || error == ENOTEMPTY)
        return {false, tr("%1 already exists. Vibe never overwrites a folder.").arg(util::tilde(to))};
    if (error != EXDEV)
        return {false, tr("The folder could not be moved: %1").arg(qt_error_string(error))};

    // Another disk: copy beside the target, compare, and only then let go of
    // the original.
    const QString part = QFileInfo(to).absolutePath() + "/.vibe-moving-" + QFileInfo(to).fileName() + "-" + QString::number(QDateTime::currentMSecsSinceEpoch());
    auto giveUp = [&](const QString &message) {
        QDir(part).removeRecursively(); // our own copy, never the original
        return Outcome{false, message};
    };
    if (progress)
        progress(tr("Copying to the other disk"));
    const auto copy = proc::run({"cp", {"-a", "--reflink=auto", "--", from, part}, {}, {}, 0, {}}, cancel);
    if (!copy.ok())
        return giveUp(copy.cancelled ? tr("The move was cancelled. Nothing changed.") : tr("Copying failed, so nothing was moved: %1").arg(copy.error()));
    if (progress)
        progress(tr("Comparing the copy with the original"));
    QString difference;
    if (!sameTree(from, part, &difference))
        return giveUp(tr("The copy is not the same as the original (%1), so nothing was moved.").arg(difference));
    if (cancel && cancel->load())
        return giveUp(tr("The move was cancelled. Nothing changed."));
    error = renameNew(part, to);
    if (error != 0)
        return giveUp(tr("The folder could not be moved: %1").arg(qt_error_string(error)));
    if (progress)
        progress(tr("Removing the original"));
    if (!QDir(from).removeRecursively())
        return {true, tr("The project was copied, but some of the old folder could not be removed: %1").arg(util::tilde(from))};
    return {true, {}};
}

Outcome move(const QString &from, const QString &to, bool leaveLink, const std::atomic<bool> *cancel, const Progress &progress, bool forceCopy) {
    const QFileInfo source(from);
    if (!source.isDir() || source.isSymLink())
        return {false, tr("%1 is not a folder any more.").arg(util::tilde(from))};
    if (util::inside(to, from) || util::inside(from, to))
        return {false, tr("A folder can't be moved into itself.")};
    // Looked at again: something may have started since the checks were shown.
    if (const auto processes = processesIn(from); !processes.isEmpty())
        return {false, tr("%1 started using this folder. Close it and try again.").arg(processes.first().name)};
    const Outcome moved = relocate(from, to, cancel, progress, forceCopy);
    if (!moved.ok)
        return moved;
    QString note = moved.error;
    bool linked = false;
    if (leaveLink && !QFileInfo::exists(from)) {
        linked = ::symlink(QFile::encodeName(to).constData(), QFile::encodeName(from).constData()) == 0;
        if (!linked)
            note = tr("The project was moved, but no link could be left at %1.").arg(util::tilde(from));
    }
    repairWorktrees(to);
    save({from, to, linked, QDateTime::currentSecsSinceEpoch()});
    return {true, note};
}

Record lastMove() {
    const QJsonArray moves = util::readJson(recordFile())["moves"].toArray();
    if (moves.isEmpty())
        return {};
    const QJsonObject o = moves.last().toObject();
    const Record record{o["from"].toString(), o["to"].toString(), o["link"].toBool(), o["when"].toInteger()};
    // Something else is at the old place by now, or the project moved on.
    const QFileInfo old(record.from);
    const bool ourLink = old.isSymLink() && linkTarget(record.from) == record.to;
    if (!QFileInfo(record.to).isDir() || ((old.exists() || old.isSymLink()) && !ourLink))
        return {};
    return record;
}

Outcome undo() {
    const Record record = lastMove();
    if (!record.valid())
        return {false, tr("There is no move to take back.")};
    if (const auto processes = processesIn(record.to); !processes.isEmpty())
        return {false, tr("%1 started using this folder. Close it and try again.").arg(processes.first().name)};
    const bool link = QFileInfo(record.from).isSymLink();
    if (link && !QFile::remove(record.from))
        return {false, tr("The link at %1 could not be removed.").arg(util::tilde(record.from))};
    const Outcome back = relocate(record.to, record.from, nullptr, {}, false);
    if (!back.ok) {
        if (link) // leave things as they were
            [[maybe_unused]] const int put = ::symlink(QFile::encodeName(record.to).constData(), QFile::encodeName(record.from).constData());
        return back;
    }
    repairWorktrees(record.from);
    forgetLast();
    return back;
}

} // namespace mover
