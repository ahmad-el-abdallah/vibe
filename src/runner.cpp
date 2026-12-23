#include "runner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSet>
#include <QtConcurrent>
#include <csignal>
#include <sys/syscall.h>
#include <unistd.h>

#include "util.h"

namespace {

QString scriptPath(const QString &path) {
    return util::configDir() + "/run/" + Runner::unitName(path).section('.', 0, 0) + ".sh";
}
QString pidFile(const QString &path) { return util::stateDir() + "/run/" + Runner::unitName(path).section('.', 0, 0) + ".pid"; }

// A process with this number may be a new one; its start time tells.
QString startTime(qint64 pid) {
    const QString stat = QString::fromUtf8(util::readFile(QString("/proc/%1/stat").arg(pid), 4096));
    return stat.mid(stat.lastIndexOf(')') + 2).section(' ', 19, 19);
}

qint64 livePid(const QString &path) {
    const QStringList saved = QString::fromUtf8(util::readFile(pidFile(path), 200)).trimmed().split(' ');
    const qint64 pid = saved.value(0).toLongLong();
    return saved.size() == 2 && pid > 1 && startTime(pid) == saved[1] ? pid : 0;
}

// The TCP ports the processes of a control group listen on.
int listeningPort(const QString &controlGroup) {
    const QString root = "/sys/fs/cgroup" + controlGroup;
    if (controlGroup.isEmpty() || !QFileInfo(root).isDir())
        return 0;
    QStringList files{root + "/cgroup.procs"};
    for (QDirIterator it(root, {"cgroup.procs"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        files << it.next();
    QSet<QByteArray> sockets;
    for (const QString &file : files)
        for (const QByteArray &pid : util::readFile(file).split('\n')) {
            if (pid.isEmpty())
                continue;
            const QDir fds("/proc/" + QString::fromLatin1(pid) + "/fd");
            for (const QString &fd : fds.entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
                char target[64];
                const auto n = ::readlink(QFile::encodeName(fds.filePath(fd)).constData(), target, sizeof target);
                if (n > 9 && qstrncmp(target, "socket:[", 8) == 0)
                    sockets.insert(QByteArray(target + 8, n - 9));
            }
        }
    int best = 0;
    for (const char *table : {"/proc/net/tcp", "/proc/net/tcp6"})
        for (const QByteArray &line : util::readFile(table).split('\n')) {
            const QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() > 9 && f[3] == "0A" && sockets.contains(f[9])) {
                const int port = f[1].mid(f[1].lastIndexOf(':') + 1).toInt(nullptr, 16);
                best = best == 0 ? port : qMin(best, port);
            }
        }
    return best;
}

} // namespace

Runner::Runner(Store *store, Docker *docker, Systemd *systemd, QObject *parent)
    : QObject(parent), m_store(store), m_docker(docker), m_systemd(systemd) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] { refresh(); });
    m_sample.setInterval(2000);
    connect(&m_sample, &QTimer::timeout, this, [this] { refresh(); });
    connect(docker, &Docker::changed, this, &Runner::changed);
    connect(systemd, &Systemd::unitChanged, this, [this](const QString &name, bool) {
        for (const Known &project : m_projects)
            if (project.unit == name || unitName(project.path) == name) {
                m_debounce.start();
                // A server needs a moment before it listens.
                for (const int wait : {1500, 5000, 15000})
                    QTimer::singleShot(wait, this, &Runner::findPorts);
                return;
            }
    });
}

QString Runner::unitName(const QString &path) {
    // Two projects may have the same folder name in different places.
    const QByteArray hash = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(6);
    return "vibe-" + util::slug(QFileInfo(path).fileName()) + "-" + QString::fromLatin1(hash) + ".service";
}

QString Runner::logFile(const QString &path) { return util::stateDir() + "/run/" + unitName(path).section('.', 0, 0) + ".log"; }

QString Runner::unitText(const Known &project, const QString &script, const QString &pathVariable) {
    // % starts a specifier in a unit file, and quotes need escaping.
    auto plain = [](QString text) { return text.replace('%', "%%").replace('\n', ' '); };
    auto quoted = [&](QString text) { return "\"" + plain(text.replace('\\', "\\\\").replace('"', "\\\"")) + "\""; };
    return "# Written by Vibe for " + plain(util::tilde(project.path)) + ". Vibe writes it again on every start.\n"
           "[Unit]\nDescription=" + plain(QFileInfo(project.path).fileName()) + " (started by Vibe)\n\n"
           "[Service]\nType=exec\nWorkingDirectory=" + plain(project.path) + "\n"
           "Environment=" + quoted("PATH=" + pathVariable) + "\n"
           "ExecStart=/bin/sh " + quoted(script).replace('$', "$$") + "\nTimeoutStopSec=10\n\n"
           "[Install]\nWantedBy=default.target\n";
}

QString Runner::writeUnit(const Known &project) {
    const QString script = scriptPath(project.path);
    if (!util::writeFile(script, ("#!/bin/sh\n# Written by Vibe. Change the command in Vibe, not here.\n" + project.command + "\n").toUtf8()))
        return tr("Vibe could not write %1.").arg(util::tilde(script));
    if (!m_systemd->available(true))
        return {};
    const QString unit = util::home() + "/.config/systemd/user/" + unitName(project.path);
    if (!util::writeFile(unit, unitText(project, script, proc::launchEnvironment().value("PATH")).toUtf8()))
        return tr("Vibe could not write %1.").arg(util::tilde(unit));
    return {};
}

void Runner::systemctl(const QStringList &args, bool user, std::function<void(QString)> done) {
    // For the computer's own services polkit asks for permission.
    proc::start(this, {"systemctl", (user ? QStringList{"--user"} : QStringList{}) + args, {}, {}, 180000, {}},
                [done = std::move(done)](const proc::Result &r) {
        if (r.ok())
            done({});
        else if (r.err.contains("dismissed") || r.err.contains("authentication") || r.err.contains("Access denied"))
            done(tr("Permission was not given."));
        else
            done(r.error());
    });
}

void Runner::setProjects(const QList<Known> &projects) {
    m_projects = projects;
    refresh();
}

Runner::State Runner::state(const QString &path) const {
    State state = m_states.value(path);
    // Containers count as running however they were started.
    int up = 0, restarting = 0;
    double cpu = -1;
    qint64 memory = -1, since = 0;
    for (const Container &c : m_docker->containers) {
        if (c.workingDir.isEmpty() || QDir::cleanPath(c.workingDir) != path || !c.running())
            continue;
        ++up;
        restarting += c.state == "restarting";
        if (c.cpu >= 0)
            cpu = qMax(cpu, 0.) + c.cpu;
        if (c.memory >= 0)
            memory = qMax<qint64>(memory, 0) + c.memory;
        if (const qint64 at = c.started.toSecsSinceEpoch(); c.started.isValid() && (since == 0 || at < since))
            since = at;
    }
    if (up > 0 && !state.active()) {
        state.state = restarting == up ? "starting" : "running";
        state.kind = "compose";
        state.containers = up;
        state.cpu = cpu;
        state.memory = memory;
        state.since = since;
        state.port = 0;
        for (const Known &project : m_projects)
            if (project.path == path)
                state.port = project.port;
    }
    if (state.state.isEmpty())
        state.state = "stopped";
    return state;
}

void Runner::refresh(std::function<void()> done) {
    QStringList user, system;
    for (const Known &project : m_projects) {
        if (ownUnit(project))
            user << unitName(project.path);
        else if (!project.unit.isEmpty())
            (project.kind == "user" ? user : system) << project.unit;
    }
    if (!m_systemd->available(true)) {
        for (const Known &project : m_projects) {
            if (!ownUnit(project))
                continue;
            State &state = m_states[project.path];
            const qint64 pid = livePid(project.path);
            state.kind = "command";
            state.state = pid ? "running" : "stopped";
            state.port = project.port;
            if (pid && !m_pids.contains(project.path))
                watchPid(project.path, pid);
        }
    }
    auto apply = [this](const QList<Systemd::Unit> &units) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (const Systemd::Unit &unit : units)
            for (const Known &project : m_projects) {
                const bool own = ownUnit(project) && unitName(project.path) == unit.name && unit.user;
                if (!own && !(project.unit == unit.name && !project.unit.isEmpty() && unit.user == (project.kind == "user")))
                    continue;
                State &state = m_states[project.path];
                const int port = state.port;
                const bool wasRunning = state.state == "running";
                state = State();
                state.kind = project.kind;
                state.unit = unit.name;
                state.state = unit.active == "activating" ? "starting" : unit.running() ? "running" : unit.failed() ? "failed" : "stopped";
                state.since = unit.since;
                state.memory = unit.memory;
                state.exitCode = unit.exitCode;
                state.enabled = unit.enabled == "enabled";
                state.canEnable = own || unit.enabled == "enabled" || unit.enabled == "disabled";
                state.port = project.port ? project.port : unit.running() ? port : 0;
                m_portsWanted |= own && state.port == 0 && !wasRunning && state.state == "running"; // it may run since before Vibe opened
                if (unit.cpuNs >= 0 && unit.running()) {
                    const auto last = m_cpu.value(unit.name, {-1, 0});
                    if (last.first >= 0 && now > last.second && unit.cpuNs >= last.first)
                        state.cpu = double(unit.cpuNs - last.first) / (double(now - last.second) * 1e6) * 100;
                    m_cpu.insert(unit.name, {unit.cpuNs, now});
                }
            }
    };
    // A service that was never started is still the project's way to run.
    for (const Known &project : m_projects)
        if (ownUnit(project) && !m_states.contains(project.path)) {
            m_states[project.path].kind = "command";
            m_states[project.path].canEnable = m_systemd->available(true);
        }
    m_systemd->show(user, true, [this, apply, system, done](const QList<Systemd::Unit> &units) {
        apply(units);
        m_systemd->show(system, false, [this, apply, done](const QList<Systemd::Unit> &units) {
            apply(units);
            emit changed();
            if (std::exchange(m_portsWanted, false))
                findPorts();
            if (done)
                done();
        });
    });
}

void Runner::findPorts() {
    QStringList units;
    for (const Known &project : m_projects)
        if (project.port == 0 && ownUnit(project) && m_states.value(project.path).state == "running")
            units << unitName(project.path);
    if (units.isEmpty())
        return;
    m_systemd->show(units, true, [this](const QList<Systemd::Unit> &units) {
        for (const Systemd::Unit &unit : units) {
            auto *watcher = new QFutureWatcher<int>(this);
            connect(watcher, &QFutureWatcher<int>::finished, this, [this, watcher, name = unit.name] {
                watcher->deleteLater();
                const int port = watcher->result();
                for (const Known &project : m_projects)
                    if (unitName(project.path) == name && port && m_states[project.path].port != port) {
                        m_states[project.path].port = port;
                        emit changed();
                    }
            });
            watcher->setFuture(QtConcurrent::run([group = unit.controlGroup] { return listeningPort(group); }));
        }
    });
}

void Runner::setLive(bool live) {
    if (live == m_sample.isActive())
        return;
    if (live) {
        m_sample.start();
        refresh();
        findPorts();
    } else {
        m_sample.stop();
        m_cpu.clear();
    }
    m_docker->setLive(live);
}

void Runner::watchPid(const QString &path, qint64 pid) {
    // Readable once the process ends, so nobody has to keep asking.
    const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
    if (fd < 0)
        return;
    auto *notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    m_pids.insert(path, notifier);
    connect(notifier, &QSocketNotifier::activated, this, [this, path, fd, notifier] {
        notifier->setEnabled(false);
        notifier->deleteLater();
        m_pids.remove(path);
        ::close(fd);
        QFile::remove(pidFile(path));
        refresh();
    });
}

void Runner::start(const Known &project, std::function<void(QString)> done) {
    auto finish = [this, done](const QString &error) {
        refresh();
        if (done)
            done(error);
    };
    if (project.kind == "compose") {
        m_docker->composeAction("start", project.path, project.composeFile,
                                [finish](const proc::Result &r) { finish(r.ok() ? QString() : r.error()); });
    } else if (project.kind == "system" || project.kind == "user") {
        systemctl({"start", "--", project.unit}, project.kind == "user", finish);
    } else if (project.kind == "command") {
        if (const QString error = writeUnit(project); !error.isEmpty()) {
            finish(error);
            return;
        }
        if (m_systemd->available(true)) {
            const QString unit = unitName(project.path);
            systemctl({"daemon-reload"}, true, [this, unit, finish](const QString &) {
                systemctl({"reset-failed", "--", unit}, true, [this, unit, finish](const QString &) {
                    systemctl({"restart", "--", unit}, true, finish);
                });
            });
            return;
        }
        if (livePid(project.path)) {
            finish({});
            return;
        }
        QDir().mkpath(QFileInfo(logFile(project.path)).absolutePath());
        QProcess process;
        process.setProgram("setsid");
        process.setArguments({"/bin/sh", scriptPath(project.path)});
        process.setWorkingDirectory(project.path);
        process.setProcessEnvironment(proc::launchEnvironment());
        process.setStandardInputFile(QProcess::nullDevice());
        process.setStandardOutputFile(logFile(project.path));
        process.setStandardErrorFile(logFile(project.path), QIODevice::Append);
        qint64 pid = 0;
        if (!process.startDetached(&pid)) {
            finish(tr("The program could not be started."));
            return;
        }
        util::writeFile(pidFile(project.path), QString("%1 %2").arg(pid).arg(startTime(pid)).toUtf8());
        finish({});
    } else {
        finish(tr("Vibe does not know how to run this project yet."));
    }
}

void Runner::stop(const Known &project, std::function<void(QString)> done) {
    auto finish = [this, done](const QString &error) {
        refresh();
        if (done)
            done(error);
    };
    const State now = state(project.path);
    if (now.kind == "compose" || project.kind == "compose") {
        m_docker->composeAction("stop", project.path, project.composeFile,
                                [finish](const proc::Result &r) { finish(r.ok() ? QString() : r.error()); });
    } else if (project.kind == "system" || project.kind == "user") {
        systemctl({"stop", "--", project.unit}, project.kind == "user", finish);
    } else if (project.kind == "command" && m_systemd->available(true)) {
        systemctl({"stop", "--", unitName(project.path)}, true, finish);
    } else if (const qint64 pid = livePid(project.path); pid > 1) {
        ::kill(-pid, SIGTERM); // setsid made it the leader of its own group
        QTimer::singleShot(5000, this, [path = project.path, pid] {
            if (livePid(path) == pid)
                ::kill(-pid, SIGKILL);
        });
        QTimer::singleShot(300, this, [finish] { finish({}); });
    } else {
        finish({});
    }
}

void Runner::restart(const Known &project, std::function<void(QString)> done) {
    if (project.kind == "system" || project.kind == "user") {
        systemctl({"restart", "--", project.unit}, project.kind == "user", [this, done](const QString &error) {
            refresh();
            if (done)
                done(error);
        });
    } else if (project.kind == "compose") {
        m_docker->composeAction("restart", project.path, project.composeFile, [done](const proc::Result &r) {
            if (done)
                done(r.ok() ? QString() : r.error());
        });
    } else {
        stop(project, [this, project, done](const QString &error) {
            if (error.isEmpty())
                start(project, done);
            else if (done)
                done(error);
        });
    }
}

void Runner::setEnabled(const Known &project, bool enabled, std::function<void(QString)> done) {
    const bool user = project.kind != "system";
    const QString unit = ownUnit(project) ? unitName(project.path) : project.unit;
    auto apply = [this, enabled, unit, user, done] {
        systemctl({enabled ? "enable" : "disable", "--", unit}, user, [this, done](const QString &error) {
            refresh();
            if (done)
                done(error);
        });
    };
    if (ownUnit(project)) {
        if (const QString error = writeUnit(project); !error.isEmpty()) {
            if (done)
                done(error);
            return;
        }
        systemctl({"daemon-reload"}, true, [apply](const QString &) { apply(); });
        return;
    }
    apply();
}

void Runner::forget(const QString &path, std::function<void(QString)> done) {
    const QString unit = unitName(path), file = util::home() + "/.config/systemd/user/" + unit;
    auto clean = [this, path, file, done](const QString &error) {
        if (error.isEmpty()) {
            for (const QString &own : {file, scriptPath(path), logFile(path)})
                QFile::remove(own);
            m_states.remove(path);
            if (m_systemd->available(true))
                systemctl({"daemon-reload"}, true, [](const QString &) {});
        }
        refresh();
        if (done)
            done(error);
    };
    if (m_systemd->available(true) && QFileInfo::exists(file)) {
        systemctl({"disable", "--now", "--", unit}, true, clean);
        return;
    }
    Known own;
    own.path = path;
    own.kind = "command";
    if (livePid(path))
        stop(own, clean);
    else
        clean({});
}

proc::Spec Runner::logSpec(const Known &project, int lines) const {
    const QString count = QString::number(lines);
    if (project.kind == "compose") {
        QStringList args = m_docker->composeCommand();
        if (args.isEmpty())
            return {};
        const QString program = args.takeFirst();
        if (!project.composeFile.isEmpty())
            args << "-f" << project.composeFile;
        args << "logs" << "--no-color" << "--timestamps" << "--follow" << "--tail" << count;
        return {program, args, project.path, {}, 0, {}};
    }
    if (project.kind == "command" && !m_systemd->available(true))
        return {"tail", {"-n", count, "-F", logFile(project.path)}, {}, {}, 0, {}};
    const QString unit = ownUnit(project) ? unitName(project.path) : project.unit;
    if (unit.isEmpty())
        return {};
    QStringList args{"--no-pager", "--follow", "--lines", count, "--output", "json", "--output-fields", "MESSAGE,PRIORITY"};
    args << (project.kind == "system" ? "--unit" : "--user-unit") << unit;
    return {"journalctl", args, {}, {}, 0, {}};
}
