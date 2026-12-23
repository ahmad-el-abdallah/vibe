// What Backend does when the user asks for something. How things are shown is
// in backend.cpp.
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QStorageInfo>
#include <QTcpSocket>
#include <QtConcurrent>

#include "backend.h"
#include "redact.h"
#include "remover.h"
#include "util.h"

bool Backend::demoOnly() {
    if (m_demo)
        emit notify(tr("This is the demo, so nothing on your computer changed"), "info", {}, {});
    return m_demo;
}

void Backend::setBusy(const QString &id, bool on) {
    if (on == m_busy.contains(id))
        return;
    if (on)
        m_busy << id;
    else
        m_busy.removeAll(id);
    emit busyChanged();
    scheduleRebuild();
}

void Backend::work(const QString &busyId, std::function<backup::Outcome()> job, std::function<void(backup::Outcome)> done) {
    setBusy(busyId, true);
    auto *watcher = new QFutureWatcher<backup::Outcome>(this);
    connect(watcher, &QFutureWatcher<backup::Outcome>::finished, this, [this, watcher, busyId, done = std::move(done)] {
        watcher->deleteLater();
        setBusy(busyId, false);
        done(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, std::move(job)));
}

// ---------------------------------------------------------------- GitHub

void Backend::installGh() {
    if (demoOnly())
        return;
    const auto install = GitHub::installCommand();
    const QString line = install.download ? QString() : install.display;
    const bool opened = line.isEmpty() ? m_launcher->terminal(util::home(), {QCoreApplication::applicationFilePath(), "install-gh"})
                                       : m_launcher->terminalShell(util::home(), line);
    if (!opened) {
        emit notify(tr("No terminal could be opened. Run the command yourself, then come back."), "bad", {}, {});
        return;
    }
    // The terminal can't say when it is done, but a new program in one of
    // these folders can.
    for (const QString &folder : {QString("/usr/bin"), QString("/usr/local/bin"), util::home() + "/.local/bin"})
        if (QFileInfo(folder).isDir() && !m_programs.directories().contains(folder))
            m_programs.addPath(folder);
}

void Backend::checkGh() { if (!m_demo) github.check(); }
void Backend::signIn() { if (!demoOnly()) github.signIn(); }
void Backend::cancelSignIn() { github.cancelSignIn(); }
void Backend::openSignInPage() { openUrl("https://github.com/login/device"); }
void Backend::signOut() { if (!demoOnly()) github.signOut(); }
void Backend::switchAccount(const QString &account) { if (!demoOnly()) github.switchAccount(account); }

void Backend::refresh() {
    if (demoOnly())
        return;
    github.states.clear();
    github.refresh();
    m_sshChecked = false;
    scan();
}

void Backend::setRepoFilter(const QString &key, const QVariant &value) {
    if (!m_filter.contains(key) || m_filter[key] == value)
        return;
    m_filter[key] = value;
    rebuildRepos();
    emit viewChanged();
}

QString Backend::clone(const QString &fullName, const QString &folderName, const QString &parent) {
    const QString name = folderName.isEmpty() ? fullName.section('/', 1) : folderName;
    const QString folder = parent.isEmpty() ? store.folder() : util::expand(parent);
    if (!util::validFolderName(name))
        return tr("This name can't be used for a folder.");
    const QString target = folder + "/" + name;
    if (QFileInfo(target).exists() || QFileInfo(target).isSymLink())
        return "exists";
    if (demoOnly())
        return {};
    if (!QDir().mkpath(folder))
        return tr("The folder %1 could not be made.").arg(util::tilde(folder));
    if (const QString problem = Cloner::problem(target); !problem.isEmpty())
        return problem;
    cloner.add(fullName, target);
    return {};
}

QString Backend::freeFolderName(const QString &name) const { return Cloner::freeName(store.folder(), name); }

void Backend::cancelClone(const QString &fullName) {
    if (demoOnly())
        return;
    const auto task = cloner.tasks.value(fullName.toLower());
    if (task.state == Cloner::Task::Failed)
        cloner.dismiss(fullName);
    else
        cloner.cancel(fullName);
}

QVariantMap Backend::missing() const {
    qint64 bytes = 0;
    int count = 0, taken = 0;
    for (const Repo &r : github.repos) {
        if (r.owner.compare(github.login, Qt::CaseInsensitive) != 0 || primary(r.key()) || cloner.tasks.contains(r.fullName.toLower()))
            continue;
        ++count;
        bytes += r.sizeKb * 1024;
        taken += QFileInfo::exists(store.folder() + "/" + r.name);
    }
    const QStorageInfo disk(QFileInfo::exists(store.folder()) ? store.folder() : util::home());
    return {{"count", count}, {"size", util::size(bytes)}, {"free", m_diskFree}, {"folder", util::tilde(store.folder())}, {"taken", taken},
            {"tooLarge", !m_demo && disk.isValid() && bytes > disk.bytesAvailable()}};
}

void Backend::cloneAllMissing() {
    if (demoOnly())
        return;
    const QList<Repo> repos = github.repos;
    for (const Repo &r : repos)
        if (r.owner.compare(github.login, Qt::CaseInsensitive) == 0 && !primary(r.key()) && !cloner.tasks.contains(r.fullName.toLower()))
            clone(r.fullName, freeFolderName(r.name));
}

// ---------------------------------------------------------------- projects

void Backend::openProject(const QString &path) {
    if (!local(path))
        return;
    m_current = path;
    if (!m_demo)
        inspect({path});
    loadProjectDetails();
    rebuildProject();
}

void Backend::closeProject() {
    m_current.clear();
    rebuildProject();
}

void Backend::loadProjectDetails() {
    const QString path = m_current;
    const Local *l = local(path);
    if (!l || m_demo)
        return;
    if (l->git && !m_commits.contains(path)) {
        auto *watcher = new QFutureWatcher<QList<git::Commit>>(this);
        connect(watcher, &QFutureWatcher<QList<git::Commit>>::finished, this, [this, watcher, path] {
            watcher->deleteLater();
            m_commits.insert(path, watcher->result());
            rebuildProject();
        });
        watcher->setFuture(QtConcurrent::run(&m_pool, [path] { return git::log(path, 6); }));
    }
    if (ai.has("t3") && !m_threadsLoading.contains(path)) {
        m_threadsLoading.insert(path);
        ai.threads(path, [this, path](const QList<AiThread> &threads) {
            m_threadsLoading.remove(path);
            m_threads.insert(path, threads);
            rebuildProject();
        });
    }
}

void Backend::setProjectSort(const QString &sort) {
    m_projectSort = sort;
    store.setSetting("projectSort", sort);
    rebuild();
}

void Backend::showCollection(const QString &id) {
    m_collection = id;
    rebuild();
}

void Backend::openApp(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    touch(path);
    if (opensDesktop(*l)) {
        m_launcher->desktopFile(l->info.desktop);
        return;
    }
    const Runner::State run = m_runner.state(path);
    bool approved = false;
    const Runner::Known known = knownRun(*l, &approved);
    if (run.active()) {
        openWhenReady(path, run.port ? run.port : known.port);
        return;
    }
    if (!approved)
        askRun(path, "open");
    else
        startThen(path, "open");
}

void Backend::openAi(const QString &path, const QString &tool) {
    if (demoOnly())
        return;
    touch(path);
    const QString chosen = tool.isEmpty() ? aiTool() : tool;
    if (chosen.isEmpty() || !ai.open(chosen, path))
        emit notify(tr("%1 could not be opened").arg(ai.name(chosen)), "bad", {}, {});
}

void Backend::openEditor(const QString &path) {
    if (demoOnly())
        return;
    touch(path);
    if (!m_launcher->editor(path, store.setting("editor").toString()))
        emit notify(tr("No code editor was found. Choose one in Settings."), "bad", "settings", {});
}

void Backend::openTerminal(const QString &path) {
    if (demoOnly())
        return;
    touch(path);
    if (!m_launcher->terminal(path))
        emit notify(tr("No terminal was found on this computer"), "bad", {}, {});
}

void Backend::openFiles(const QString &path) {
    if (!demoOnly())
        m_launcher->files(path);
}

void Backend::openOnGitHub(const QString &fullName, const QString &page) {
    openUrl("https://github.com/" + fullName + (page.isEmpty() ? QString() : "/" + page));
}

void Backend::openUrl(const QString &url) {
    if (!demoOnly() && !m_launcher->url(url))
        emit notify(tr("This address could not be opened"), "bad", {}, {});
}

void Backend::copy(const QString &text, const QString &what) {
    QGuiApplication::clipboard()->setText(text);
    emit notify(what.isEmpty() ? tr("Copied") : what, "good", {}, {});
}

void Backend::copyLogs() { copy(m_logs.text(), tr("Log copied")); }

void Backend::startWorking(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    const QJsonObject desk = store.value(path, "desk").toObject();
    bool approved = false;
    const Runner::Known known = knownRun(*l, &approved);
    const bool app = canOpen(*l) && desk["app"].toBool(true);
    const bool service = app && !opensDesktop(*l);
    if (service && !m_runner.state(path).active() && !approved) {
        askRun(path, "desk");
        return;
    }
    touch(path);
    const QString desktop = l->info.desktop, tool = aiTool();
    const int port = known.port;

    auto arrange = [=, this](bool appReady) {
        QList<std::function<bool()>> steps;
        if (app && !service)
            steps << [this, desktop] { return m_launcher->desktopFile(desktop); };
        else if (app && appReady) {
            const int at = m_runner.state(path).port ? m_runner.state(path).port : port;
            if (at)
                steps << [this, at] { return m_launcher->url(QString("http://localhost:%1").arg(at)); };
        }
        if (!tool.isEmpty() && desk["ai"].toBool(true))
            steps << [this, tool, path] { return ai.open(tool, path); };
        if (desk["terminal"].toBool(true))
            steps << [this, path] { return m_launcher->terminal(path); };
        if (desk["editor"].toBool(false))
            steps << [this, path] { return m_launcher->editor(path, store.setting("editor").toString()); };
        if (!Hyprland::available()) {
            for (const auto &step : std::as_const(steps))
                step();
        } else {
            hyprland.windows([=, this](const QList<Hyprland::Window> &windows) {
                // The desk may still be open from before: go back to it.
                const int before = desk["workspace"].toInt();
                const QJsonArray opened = store.value(path, "deskWindows").toArray();
                for (const Hyprland::Window &window : windows)
                    if (window.workspace > 0 && opened.contains(window.address)) {
                        hyprland.focus(window.workspace);
                        return;
                    }
                const int workspace = Hyprland::freeWorkspace(windows, before, 0);
                QJsonObject changed = store.value(path, "desk").toObject();
                changed["workspace"] = workspace;
                store.setValue(path, "desk", changed);
                hyprland.open(workspace, steps, [this, path](const QStringList &addresses) { store.setValue(path, "deskWindows", QJsonArray::fromStringList(addresses)); });
            });
        }
        if (service && !appReady)
            openWhenReady(path, port);
    };

    if (!service || m_runner.state(path).active()) {
        arrange(true);
        return;
    }
    // The app's window comes first, so it gets the large place. Give it a
    // moment to be ready, but don't hold back the rest for a long build.
    setBusy("run:" + path, true);
    m_runner.start(known, [this, path](const QString &error) {
        setBusy("run:" + path, false);
        if (!error.isEmpty())
            emit notify(tr("%1 did not start: %2").arg(QFileInfo(path).fileName(), error), "bad", "logs", path);
    });
    waitForPort(path, port, 8000, arrange);
}

void Backend::setDeskItem(const QString &path, const QString &item, bool on) {
    QJsonObject desk = store.value(path, "desk").toObject();
    desk[item] = on;
    store.setValue(path, "desk", desk);
}

void Backend::startProject(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    bool approved = false;
    knownRun(*l, &approved);
    if (approved)
        startThen(path, {});
    else
        askRun(path, {});
}

void Backend::stopProject(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    setBusy("run:" + path, true);
    m_runner.stop(knownRun(*l), [this, path, name = nameOf(*l)](const QString &error) {
        setBusy("run:" + path, false);
        if (!error.isEmpty())
            emit notify(tr("%1 did not stop: %2").arg(name, error), "bad", {}, {});
    });
}

void Backend::restartProject(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    setBusy("run:" + path, true);
    m_runner.restart(knownRun(*l), [this, path, name = nameOf(*l)](const QString &error) {
        setBusy("run:" + path, false);
        if (!error.isEmpty())
            emit notify(tr("%1 did not start: %2").arg(name, error), "bad", "logs", path);
    });
}

void Backend::stopAll() {
    if (demoOnly())
        return;
    QStringList paths;
    for (const Local &l : std::as_const(locals))
        if (isProject(l) && m_runner.state(l.path).active())
            paths << l.path;
    for (const QString &path : std::as_const(paths))
        stopProject(path);
}

void Backend::askRun(const QString &path, const QString &then) {
    const Local *l = local(path);
    if (!l)
        return;
    bool approved = false;
    const Runner::Known known = knownRun(*l, &approved);
    QVariantList options;
    for (const detect::Run &run : l->info.runs)
        if (run.kind != "desktop")
            options << QVariantMap{{"kind", run.kind}, {"command", run.command}, {"port", run.port}};
    emit runQuestion({{"path", path}, {"place", util::tilde(path)}, {"name", nameOf(*l)}, {"kind", known.kind.isEmpty() ? "command" : known.kind},
                      {"command", known.command}, {"port", known.port}, {"options", options}, {"approved", approved}, {"opens", opensDesktop(*l)}, {"then", then}});
}

void Backend::confirmRun(const QString &path, const QString &kind, const QString &command, int port, const QString &then) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    if (kind == "none") {
        store.setValue(path, "run", QJsonObject{{"kind", kind}});
        m_runner.forget(path, [this](const QString &) { afterInspect(); });
        afterInspect();
        scheduleRebuild();
        return;
    }
    const QString line = command.trimmed();
    QJsonObject run{{"kind", kind}, {"command", line}, {"port", port}};
    if (kind == "command" && std::none_of(l->info.runs.begin(), l->info.runs.end(), [&](const detect::Run &found) { return found.command == line; }))
        run["typed"] = true;
    if (kind == "system" || kind == "user") {
        // Only a unit Vibe found itself; the question can't name another one.
        for (const detect::Run &found : l->info.runs)
            if (found.kind == kind && found.command == command)
                run["unit"] = found.unit;
        if (!run.contains("unit"))
            return;
    }
    if (kind == "command" && line.isEmpty()) {
        store.setValue(path, "run", {});
        afterInspect();
        return;
    }
    store.setValue(path, "run", run);
    afterInspect();
    if (then == "save") {
        // The service starts with the computer: it must know the new command.
        if (kind == "command" && m_runner.state(path).enabled)
            m_runner.setEnabled(knownRun(*l), true);
        return;
    }
    if (then == "desk")
        startWorking(path);
    else
        startThen(path, then);
}

void Backend::startThen(const QString &path, const QString &then) {
    const Local *l = local(path);
    if (!l)
        return;
    const Runner::Known known = knownRun(*l);
    if (known.kind == "compose" && !docker.daemonUp) {
        emit notify(tr("%1 is off. Start it first.").arg(docker.engine == "podman" ? "Podman" : "Docker"), "bad", "docker", {});
        return;
    }
    touch(path);
    setBusy("run:" + path, true);
    m_runner.start(known, [this, path, then, port = known.port, name = nameOf(*l)](const QString &error) {
        setBusy("run:" + path, false);
        if (!error.isEmpty())
            emit notify(tr("%1 did not start: %2").arg(name, error), "bad", "logs", path);
        else if (then == "open")
            openWhenReady(path, port);
    });
}

// Tries for a limited time whether the project answers on its port.
void Backend::waitForPort(const QString &path, int port, int limitMs, std::function<void(bool)> done) {
    auto *timer = new QTimer(this);
    auto finished = std::make_shared<bool>(false);
    auto finish = [timer, finished, done = std::move(done)](bool ready) {
        if (std::exchange(*finished, true))
            return;
        timer->deleteLater();
        done(ready);
    };
    auto passed = std::make_shared<int>(0);
    connect(timer, &QTimer::timeout, this, [=, this] {
        *passed += timer->interval();
        const Runner::State run = m_runner.state(path);
        if (*passed >= limitMs || run.state == "failed") {
            finish(false);
            return;
        }
        const int at = run.port ? run.port : port;
        if (!at)
            return;
        auto *socket = new QTcpSocket(timer);
        connect(socket, &QTcpSocket::connected, timer, [finish] { finish(true); });
        connect(socket, &QTcpSocket::errorOccurred, socket, &QObject::deleteLater);
        socket->connectToHost("localhost", quint16(at));
    });
    timer->start(300);
}

void Backend::openWhenReady(const QString &path, int port) {
    // An app with a window of its own never opens a port, so don't wait as long for one.
    waitForPort(path, port, port || m_runner.state(path).port ? 90000 : 30000, [this, path, port](bool ready) {
        const Runner::State run = m_runner.state(path);
        const Local *l = local(path);
        const QString name = l ? nameOf(*l) : QFileInfo(path).fileName();
        if (ready)
            m_launcher->url(QString("http://localhost:%1").arg(run.port ? run.port : port));
        else if (run.state == "failed")
            emit notify(tr("%1 crashed, exit code %2").arg(name).arg(run.exitCode), "bad", "logs", path);
        else if (run.active())
            emit notify(run.port || port ? tr("%1 is running but does not answer yet").arg(name) : tr("%1 is running").arg(name),
                        "info", "logs", path);
    });
}

void Backend::setStartsWithComputer(const QString &path, bool on) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    bool approved = false;
    const Runner::Known known = knownRun(*l, &approved);
    if (on && !approved) {
        askRun(path, {});
        return;
    }
    m_runner.setEnabled(known, on, [this](const QString &error) {
        if (!error.isEmpty())
            emit notify(error, "bad", {}, {});
        scheduleRebuild();
    });
}

void Backend::addCommand(const QString &path, const QString &command) {
    const QString line = command.trimmed();
    QJsonArray commands = store.value(path, "commands").toArray();
    if (line.isEmpty() || commands.contains(line))
        return;
    commands << line;
    store.setValue(path, "commands", commands);
}

void Backend::removeCommand(const QString &path, int index) {
    QJsonArray commands = store.value(path, "commands").toArray();
    if (index < 0 || index >= commands.size())
        return;
    commands.removeAt(index);
    store.setValue(path, "commands", commands);
}

void Backend::runCommand(const QString &path, int index) {
    const QString line = store.value(path, "commands").toArray().at(index).toString();
    if (line.isEmpty() || demoOnly())
        return;
    touch(path);
    if (!m_launcher->terminalShell(path, line))
        emit notify(tr("No terminal was found on this computer"), "bad", {}, {});
}

void Backend::setNotes(const QString &path, const QString &notes) { store.setValue(path, "notes", notes.trimmed()); }

void Backend::pull(const QString &path) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    work("pull:" + path, [path] { return backup::pull(path); }, [this, path, name = nameOf(*l)](const backup::Outcome &o) {
        emit notify(o.ok ? tr("%1 is up to date").arg(name) : tr("%1 was not changed: %2").arg(name, o.error), o.ok ? "good" : "bad", {}, {});
        inspect({path});
    });
}

void Backend::useHttps(const QString &path) {
    const Local *l = local(path);
    const Repo *r = l ? repo(l->repoKey) : nullptr;
    if (!r || demoOnly())
        return;
    QString remote;
    for (const git::Remote &one : l->remotes)
        if (const auto url = RemoteUrl::parse(one.url); url && url->ssh && url->github())
            remote = one.name;
    if (remote.isEmpty())
        return;
    proc::start(this, {"git", {"-C", path, "remote", "set-url", "--", remote, r->url + ".git"}, {}, {}, 10000, {}}, [this, path](const proc::Result &result) {
        if (Local *l = local(path); l && result.ok())
            l->sshBroken = false;
        emit notify(result.ok() ? tr("This project uses HTTPS now") : result.error(), result.ok() ? "good" : "bad", {}, {});
        inspect({path});
    });
}

void Backend::addToProjects(const QString &path) {
    store.setValue(util::expand(path), "added", true);
    scan();
}

// ---------------------------------------------------------------- collections

QJsonArray Backend::savedCollections() const {
    QJsonArray list;
    for (const QVariant &value : m_collections) {
        // The suggested names stay unwritten, so they follow the language.
        const QVariantMap c = value.toMap();
        QJsonObject o{{"id", c["id"].toString()}};
        for (const QJsonValue &saved : store.setting("collections").toArray())
            if (saved["id"] == o["id"] && saved.toObject().contains("name"))
                o["name"] = saved["name"];
        list << o;
    }
    return list;
}

void Backend::addCollection(const QString &name) {
    const QString clean = name.simplified().left(60);
    if (clean.isEmpty())
        return;
    QJsonArray list = savedCollections();
    QString id = util::slug(clean);
    for (int i = 2; std::any_of(list.begin(), list.end(), [&](const QJsonValue &c) { return c["id"].toString() == id; }); ++i)
        id = util::slug(clean) + "-" + QString::number(i);
    list << QJsonObject{{"id", id}, {"name", clean}};
    store.setSetting("collections", list);
    rebuild();
}

void Backend::renameCollection(const QString &id, const QString &name) {
    const QString clean = name.simplified().left(60);
    QJsonArray list = savedCollections();
    for (qsizetype i = 0; i < list.size(); ++i)
        if (list.at(i)["id"].toString() == id && !clean.isEmpty())
            list[i] = QJsonObject{{"id", id}, {"name", clean}};
    store.setSetting("collections", list);
    rebuild();
}

void Backend::removeCollection(const QString &id) {
    QJsonArray list = savedCollections();
    for (qsizetype i = list.size() - 1; i >= 0; --i)
        if (list.at(i)["id"].toString() == id)
            list.removeAt(i);
    // One left keeps the suggested ones from coming back.
    store.setSetting("collections", list);
    store.setSetting("collectionsChosen", true);
    if (m_collection == id)
        m_collection.clear();
    rebuild();
}

void Backend::moveCollection(const QString &id, int by) {
    QJsonArray list = savedCollections();
    for (qsizetype i = 0; i < list.size(); ++i)
        if (list.at(i)["id"].toString() == id) {
            const qsizetype to = qBound<qsizetype>(0, i + by, list.size() - 1);
            const QJsonValue moved = list[i];
            list.removeAt(i);
            list.insert(to, moved);
            break;
        }
    store.setSetting("collections", list);
    rebuild();
}

void Backend::putInCollection(const QString &path, const QString &id) {
    store.setValue(path, "collection", id);
    rebuild();
}

// ---------------------------------------------------------------- AI

void Backend::setAiTool(const QString &tool) {
    store.setSetting("aiTool", tool);
    rebuild();
}

void Backend::ask(const QString &path, const QString &tool, const QString &message, const QString &branch, bool worktree) {
    const QString text = message.trimmed();
    if (text.isEmpty() || demoOnly())
        return;
    const Local *l = local(path);
    if (l && l->git && !worktree && !branch.isEmpty() && branch != l->state.branch) {
        // Switching the branch under the user's own files is not Vibe's to do.
        emit notify(tr("%1 is on the branch %2. Choose \"New worktree\" to work on %3.").arg(nameOf(*l), l->state.branch, branch), "bad", {}, {});
        return;
    }
    touch(path);
    setBusy("ask", true);
    ai.ask(tool.isEmpty() ? aiTool() : tool, path, text, worktree ? branch : QString(), [this, path](const QString &error, const QString &link) {
        setBusy("ask", false);
        if (!error.isEmpty()) {
            emit notify(error, "bad", {}, {});
            return;
        }
        emit asked();
        if (!link.isEmpty()) {
            emit notify(tr("The thread started"), "good", "link", link);
            m_threadsLoading.remove(path);
            if (path == m_current)
                loadProjectDetails();
        }
    });
}

void Backend::loadThreads() {
    if (m_demo || !ai.has("t3"))
        return;
    QList<const Local *> list;
    for (const Local &l : std::as_const(locals))
        if (isProject(l))
            list << &l;
    for (const Local *l : std::as_const(list)) {
        const QString path = l->path;
        if (m_threadsLoading.contains(path))
            continue;
        m_threadsLoading.insert(path);
        ai.threads(path, [this, path](const QList<AiThread> &threads) {
            m_threadsLoading.remove(path);
            m_threads.insert(path, threads);
            rebuildThreads();
        });
    }
    rebuildThreads();
}

void Backend::rebuildThreads() {
    QList<AiThread> all;
    for (const auto &threads : std::as_const(m_threads))
        all += threads;
    std::stable_sort(all.begin(), all.end(), [](const AiThread &a, const AiThread &b) { return a.updated > b.updated; });
    QVariantList rows;
    for (const AiThread &t : std::as_const(all)) {
        const Local *l = local(t.project);
        if (!l)
            continue;
        const bool working = t.status == "working" || t.status == "running", waiting = t.status == "waiting";
        rows << QVariantMap{{"key", t.id}, {"title", t.title}, {"project", nameOf(*l)}, {"path", t.project}, {"link", t.link}, {"model", t.model},
                            {"when", util::ago(t.updated)}, {"state", waiting ? "waiting" : working ? "working" : ""},
                            {"stateText", waiting ? tr("Waiting for you") : working ? tr("Working") : QString()}, {"picture", picture(pictureKey(*l))}};
    }
    m_threadList.set(rows);
    emit viewChanged();
}

QString Backend::errorQuestion() const {
    const QString context = m_logs.errorContext();
    if (context.isEmpty())
        return {};
    // In English on purpose: it goes to the tool, not to the window.
    return "This error is in the log. Find the cause and fix it.\n\n" + redact::hide(context);
}

// ---------------------------------------------------------------- running, containers, logs

void Backend::setLive(bool live) {
    m_live = live;
    if (!m_demo)
        m_runner.setLive(m_live && m_seen);
}

void Backend::setSeen(bool seen) {
    m_seen = seen;
    setLive(m_live);
}

void Backend::setDocker(bool on) { if (!demoOnly()) docker.setDaemon(on); }

void Backend::composeAction(const QString &path, const QString &action) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    bool approved = false;
    knownRun(*l, &approved);
    if (!approved && action != "stop") {
        askRun(path, {});
        return;
    }
    if (!docker.daemonUp) {
        emit notify(tr("%1 is off. Start it first.").arg(docker.engine == "podman" ? "Podman" : "Docker"), "bad", "docker", {});
        return;
    }
    const QString id = "run:" + path;
    setBusy(id, true);
    docker.composeAction(action, path, l->info.composeFile, [this, id, path, name = nameOf(*l)](const proc::Result &r) {
        setBusy(id, false);
        if (!r.ok())
            emit notify(name + ": " + r.error(), "bad", "logs", path);
    });
}

void Backend::containerAction(const QString &id, const QString &action) {
    if (demoOnly())
        return;
    setBusy("container:" + id, true);
    docker.containerAction(action, id, [this, id](const proc::Result &r) {
        setBusy("container:" + id, false);
        if (!r.ok())
            emit notify(r.error(), "bad", {}, {});
    });
}

void Backend::showLogs(const QString &path, const QString &service) {
    const Local *l = local(path);
    if (!l)
        return;
    if (m_logPath != path) {
        m_logPath = path;
        emit logChanged();
        if (!m_demo) {
            Runner::Known known = knownRun(*l);
            const Runner::State run = m_runner.state(path);
            if (run.kind == "compose" || (known.kind.isEmpty() && !l->info.composeFile.isEmpty()))
                known.kind = "compose";
            const proc::Spec spec = m_runner.logSpec(known, 500);
            if (spec.program.isEmpty())
                m_logs.stop(), m_logs.clear();
            else
                m_logs.follow(spec, known.kind == "compose" ? LogModel::Compose : spec.program == "tail" ? LogModel::Plain : LogModel::Journal, nameOf(*l));
        } else {
            demoLogs(path);
        }
    }
    m_logs.setService(service);
}

void Backend::showContainerLogs(const QString &id) {
    if (demoOnly())
        return;
    for (const Container &c : std::as_const(docker.containers))
        if (c.id == id) {
            m_logPath = "container:" + id;
            emit logChanged();
            m_logs.follow({docker.engine, {"logs", "--timestamps", "--follow", "--tail", "500", id}, {}, {}, 0, {}}, LogModel::DockerSingle, c.name);
            m_logs.setService({});
        }
}

void Backend::stopLogs() {
    if (!m_demo)
        m_logs.stop();
    m_logPath.clear();
    emit logChanged();
}

// ---------------------------------------------------------------- backups

QVariantList Backend::problemList(const backup::Check &check) const {
    QVariantList list;
    for (const backup::Problem &p : check.problems) {
        const QString text = p.kind == backup::Problem::Secret ? tr("%1 looks like a password or key").arg(p.what)
                             : p.kind == backup::Problem::SecretFile ? tr("This kind of file usually holds passwords")
                             : p.kind == backup::Problem::TooLarge ? tr("Larger than 100 MB, GitHub does not accept it")
                             : tr("%1 does not belong in a repository").arg(p.what);
        list << QVariantMap{{"file", p.line ? QString("%1:%2").arg(p.file).arg(p.line) : p.file}, {"text", text},
                            {"blocking", p.kind == backup::Problem::TooLarge}};
        if (list.size() >= 50)
            break;
    }
    return list;
}

void Backend::startReview(const QString &path) {
    const Local *l = local(path);
    if (!l || !l->git)
        return;
    if (m_demo) {
        demoReview(path);
        return;
    }
    const quint64 round = ++m_reviewRound;
    m_selected.clear();
    m_review = {{"path", path}, {"name", nameOf(*l)}, {"branch", l->state.branch}, {"loading", true}, {"files", QVariantList()}, {"selected", 0},
                {"file", ""}, {"diff", ""}, {"message", ""}, {"suggestion", ""}, {"check", ""}, {"problems", QVariantList()}, {"canPush", repo(l->repoKey) != nullptr}};
    emit reviewChanged();
    auto *watcher = new QFutureWatcher<QList<git::Change>>(this);
    connect(watcher, &QFutureWatcher<QList<git::Change>>::finished, this, [this, watcher, round] {
        watcher->deleteLater();
        if (round != m_reviewRound)
            return;
        m_changes = watcher->result();
        QVariantList files;
        for (const git::Change &c : std::as_const(m_changes)) {
            static const char *const kinds[] = {"changed", "new", "deleted", "renamed", "conflict"};
            const bool conflict = c.kind == git::Change::Conflict;
            files << QVariantMap{{"path", c.path}, {"kind", kinds[c.kind]}, {"on", !conflict}};
            if (!conflict)
                m_selected << c.path;
        }
        m_review["files"] = files;
        m_review["selected"] = m_selected.size();
        m_review["loading"] = false;
        // Something honest to start from; the user usually writes a better one.
        if (m_changes.size() == 1) {
            const git::Change &c = m_changes.first();
            const QString file = QFileInfo(c.path).fileName();
            m_review["suggestion"] = (c.kind == git::Change::New ? "Add " : c.kind == git::Change::Deleted ? "Remove " : "Update ") + file;
        }
        emit reviewChanged();
        if (!m_changes.isEmpty())
            showDiff(m_changes.first().path);
        reviewCheck();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path] { return git::changes(path); }));
}

void Backend::closeReview() {
    ++m_reviewRound;
    m_review.clear();
    emit reviewChanged();
}

void Backend::showDiff(const QString &file) {
    if (m_demo) {
        demoDiff(file);
        return;
    }
    const QString path = m_review["path"].toString();
    for (const git::Change &change : std::as_const(m_changes)) {
        if (change.path != file)
            continue;
        m_review["file"] = file;
        emit reviewChanged();
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, file, path] {
            watcher->deleteLater();
            if (m_review["path"] != path || m_review["file"] != file)
                return;
            m_review["diff"] = watcher->result();
            emit reviewChanged();
        });
        watcher->setFuture(QtConcurrent::run(&m_pool, [path, change] { return git::diff(path, change); }));
        return;
    }
}

void Backend::selectFile(const QString &file, bool on) {
    QVariantList files = m_review["files"].toList();
    m_selected.clear();
    for (QVariant &value : files) {
        QVariantMap row = value.toMap();
        if (row["path"] == file || file.isEmpty())
            row["on"] = on && row["kind"] != "conflict";
        if (row["on"].toBool())
            m_selected << row["path"].toString();
        value = row;
    }
    m_review["files"] = files;
    m_review["selected"] = m_selected.size();
    emit reviewChanged();
    reviewCheck();
}

void Backend::selectAllFiles(bool on) { selectFile({}, on); }

void Backend::reviewCheck() {
    if (m_demo)
        return;
    const quint64 round = ++m_reviewRound;
    const QString path = m_review["path"].toString();
    m_review["check"] = m_selected.isEmpty() ? "" : "running";
    m_review["problems"] = QVariantList();
    emit reviewChanged();
    if (m_selected.isEmpty())
        return;
    auto *watcher = new QFutureWatcher<backup::Check>(this);
    connect(watcher, &QFutureWatcher<backup::Check>::finished, this, [this, watcher, round] {
        watcher->deleteLater();
        if (round != m_reviewRound)
            return;
        const backup::Check check = watcher->result();
        m_review["check"] = !check.ran ? "failed" : check.problems.isEmpty() ? "clean" : "problems";
        m_review["problems"] = problemList(check);
        emit reviewChanged();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path, files = m_selected] { return backup::checkFiles(path, files); }));
}

void Backend::commit(const QString &message, bool push, bool anyway) {
    if (demoOnly() || m_selected.isEmpty() || message.trimmed().isEmpty() || isBusy("commit"))
        return;
    const QString path = m_review["path"].toString();
    const QStringList files = m_selected;
    if (!anyway) {
        // The files may have changed since they were checked for the list.
        auto check = std::make_shared<backup::Check>();
        work("commit", [path, files, check] { *check = backup::checkFiles(path, files); return backup::Outcome{true, {}}; },
             [this, message, push, check, path](const backup::Outcome &) {
            if (check->problems.isEmpty() && check->ran) {
                commit(message, push, true);
                return;
            }
            emit pushQuestion({{"action", push ? "commitPush" : "commit"}, {"path", path}, {"name", m_review["name"]}, {"message", message},
                               {"problems", problemList(*check)}, {"ran", check->ran}});
        });
        return;
    }
    work("commit", [path, files, message] { return backup::commit(path, files, message.trimmed()); }, [this, path, push](const backup::Outcome &o) {
        if (!o.ok) {
            emit notify(tr("Nothing was committed: %1").arg(o.error), "bad", {}, {});
            return;
        }
        touch(path);
        closeReview();
        inspect({path});
        if (push)
            this->push(path);
        else
            emit notify(tr("Committed, but not pushed yet"), "good", "push", path);
    });
}

void Backend::push(const QString &path, bool anyway) {
    const Local *l = local(path);
    if (!l || demoOnly() || isBusy("push:" + path))
        return;
    if (anyway) {
        doPush(path);
        return;
    }
    auto check = std::make_shared<backup::Check>();
    work("push:" + path, [path, check] {
        QStringList branches;
        for (const git::Branch &b : git::inspect(path).unpushedBranches())
            branches << b.name;
        *check = backup::checkPush(path, branches);
        return backup::Outcome{true, {}};
    }, [this, path, check, name = nameOf(*l)](const backup::Outcome &) {
        if (check->problems.isEmpty() && check->ran)
            doPush(path);
        else
            emit pushQuestion({{"action", "push"}, {"path", path}, {"name", name}, {"problems", problemList(*check)}, {"ran", check->ran}});
    });
}

void Backend::doPush(const QString &path) {
    work("push:" + path, [path, login = github.login] {
        QStringList branches;
        for (const git::Branch &b : git::inspect(path).unpushedBranches())
            branches << b.name;
        if (branches.isEmpty())
            return backup::Outcome{true, {}};
        return backup::push(path, branches, login);
    }, [this, path](const backup::Outcome &o) {
        const Local *l = local(path);
        const QString name = l ? nameOf(*l) : QFileInfo(path).fileName();
        emit notify(o.ok ? tr("%1 is pushed to GitHub").arg(name) : tr("%1 was not pushed: %2").arg(name, o.error), o.ok ? "good" : "bad", {}, {});
        inspect({path});
        if (const Repo *r = l ? repo(l->repoKey) : nullptr)
            github.fetchStates({r->fullName});
    });
}

void Backend::createRepo(const QString &path, const QString &name, bool anyway) {
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    auto check = std::make_shared<backup::Check>();
    work("create:" + path, [path, name, anyway, check]() -> backup::Outcome {
        if (!anyway) {
            QStringList branches;
            const git::State state = git::inspect(path);
            for (const git::Branch &b : state.branches)
                if (b.name == state.branch)
                    branches << b.name;
            *check = backup::checkPush(path, branches);
            if (!check->ran || !check->problems.isEmpty())
                return {false, "check"};
        }
        return backup::createRepo(path, name, true);
    }, [this, path, name, check](const backup::Outcome &o) {
        if (o.error == "check") {
            emit pushQuestion({{"action", "create"}, {"path", path}, {"name", name}, {"problems", problemList(*check)}, {"ran", check->ran}});
            return;
        }
        emit notify(o.ok ? tr("%1 is a private repository on GitHub now").arg(name) : o.error, o.ok ? "good" : "bad", {}, {});
        if (o.ok) {
            github.refresh();
            scan();
        }
    });
}

void Backend::initGit(const QString &path) {
    if (!local(path) || demoOnly())
        return;
    work("init:" + path, [path] { return backup::init(path); }, [this, path](const backup::Outcome &o) {
        if (!o.ok) {
            emit notify(o.error, "bad", {}, {});
            return;
        }
        emit notify(tr("Git is set up. Review the files, then make the first commit."), "good", {}, {});
        scan();
    });
}

void Backend::hideFromBackups(const QString &path, bool hide) {
    QStringList hidden = store.list("hiddenBackups");
    hidden.removeAll(path);
    if (path.isEmpty())
        hidden.clear();
    else if (hide)
        hidden << path;
    store.setList("hiddenBackups", hidden);
    rebuild();
}

void Backend::checkBackups() {
    if (!demoOnly())
        scan();
}

// ---------------------------------------------------------------- new project, moving

void Backend::newProject(const QString &name, const QString &type, const QString &description, bool onGitHub) {
    if (demoOnly())
        return;
    const QString folder = store.folder() + "/" + name;
    work("new", [=, parent = store.folder()] { return backup::create({parent, name, type, description, onGitHub}); }, [this, folder, onGitHub](const backup::Outcome &o) {
        const bool made = QFileInfo(folder).isDir();
        if (!o.ok)
            emit notify(o.error, "bad", {}, {});
        if (!o.ok && !made)
            return;
        if (onGitHub && o.ok)
            github.refresh();
        emit created(folder);
        touch(folder);
        // Shown as soon as the scan of ~/Vibe has it.
        m_openAfterScan = folder;
        scan(store.folder());
    });
}

void Backend::prepareMove(const QString &path) {
    const Local *l = local(path);
    if (!l)
        return;
    const Repo *r = repo(l->repoKey);
    const QString to = store.folder() + "/" + (r ? r->name : QFileInfo(path).fileName());
    m_move = {{"path", path}, {"to", to}, {"name", nameOf(*l)}, {"from", util::tilde(path)}, {"toPlace", util::tilde(to)}, {"state", "checking"},
              {"findings", QVariantList()}, {"blocked", false}, {"canStop", false}, {"step", ""}, {"error", ""}};
    emit moveChanged();
    if (m_demo) {
        demoMove();
        return;
    }
    if (m_moveCancel)
        m_moveCancel->store(true);
    m_moveCancel = std::make_shared<std::atomic<bool>>(false);
    mover::Situation situation{docker.containers, docker.daemonUp, !docker.engine.isEmpty()};
    auto *watcher = new QFutureWatcher<QList<mover::Finding>>(this);
    connect(watcher, &QFutureWatcher<QList<mover::Finding>>::finished, this, [this, watcher, path] {
        watcher->deleteLater();
        if (m_move["path"] != path || m_move["state"] != "checking")
            return;
        QVariantList rows;
        bool blocked = false, canStop = false;
        for (const mover::Finding &f : watcher->result()) {
            rows << QVariantMap{{"id", f.id}, {"title", f.title}, {"detail", f.detail}, {"level", int(f.level)}};
            blocked |= f.level == mover::Finding::Blocking;
            canStop |= f.level == mover::Finding::Blocking && (f.id == "containers" || f.id == "units" || f.id == "processes") && m_runner.state(path).active();
        }
        m_move["findings"] = rows;
        m_move["blocked"] = blocked;
        m_move["canStop"] = canStop;
        m_move["state"] = "ready";
        emit moveChanged();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path, to, situation, cancel = m_moveCancel] { return mover::check(path, to, situation, cancel.get()); }));
}

void Backend::startMove(bool leaveLink) {
    if (demoOnly() || m_move["state"] != "ready" || m_move["blocked"].toBool())
        return;
    const QString from = m_move["path"].toString(), to = m_move["to"].toString();
    QDir().mkpath(store.folder());
    m_move["state"] = "moving";
    emit moveChanged();
    m_moveCancel = std::make_shared<std::atomic<bool>>(false);
    auto progress = [this](const QString &step) {
        QMetaObject::invokeMethod(this, [this, step] {
            m_move["step"] = step;
            emit moveChanged();
        });
    };
    work("move", [=, cancel = m_moveCancel] {
        const mover::Outcome o = mover::move(from, to, leaveLink, cancel.get(), progress);
        return backup::Outcome{o.ok, o.error};
    }, [this, from, to](const backup::Outcome &o) {
        if (!o.ok) {
            m_move["state"] = "ready";
            m_move["error"] = o.error;
            emit moveChanged();
            return;
        }
        store.moveProject(from, to);
        const QString name = m_move["name"].toString();
        m_move.clear();
        emit moveChanged();
        if (m_current == from)
            m_openAfterScan = to;
        emit notify(tr("%1 is in %2 now").arg(name, util::tilde(QFileInfo(to).absolutePath())), "good", "undoMove", {});
        scan();
    });
}

void Backend::cancelMove() {
    if (m_moveCancel)
        m_moveCancel->store(true);
    if (m_move["state"] != "moving") {
        m_move.clear();
        emit moveChanged();
    }
}

void Backend::undoMove() {
    if (demoOnly())
        return;
    const mover::Record last = mover::lastMove();
    if (!last.valid())
        return;
    work("move", [] { const mover::Outcome o = mover::undo(); return backup::Outcome{o.ok, o.error}; }, [this, last](const backup::Outcome &o) {
        if (o.ok) {
            store.moveProject(last.to, last.from);
            if (m_current == last.to)
                m_openAfterScan = last.from;
        }
        emit notify(o.ok ? tr("Moved back to %1").arg(util::tilde(last.from)) : o.error, o.ok ? "good" : "bad", {}, {});
        scan();
    });
}

void Backend::stopForMove() {
    const QString path = m_move["path"].toString();
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    m_move["state"] = "checking";
    emit moveChanged();
    m_runner.stop(knownRun(*l), [this, path](const QString &error) {
        if (!error.isEmpty())
            emit notify(error, "bad", {}, {});
        prepareMove(path);
    });
}

// ---------------------------------------------------------------- deleting

void Backend::prepareRemoval(const QString &path, const QString &fullName) {
    if (m_removal["state"] == "removing")
        return;
    const Local *l = local(path);
    const Repo *r = fullName.isEmpty() ? nullptr : repo("github.com/" + fullName.toLower());
    if (!r && l)
        r = repo(l->repoKey);
    if (!l && !r)
        return;
    const bool mine = r && r->owner.compare(github.login, Qt::CaseInsensitive) == 0 && github.status == GitHub::Connected;
    QStringList others;
    if (r)
        for (const Local *clone : clonesOf(r->key()))
            if (clone->path != path)
                others << util::tilde(clone->path);
    m_removal = {{"path", l ? path : QString()}, {"place", l ? util::tilde(path) : QString()}, {"name", l ? nameOf(*l) : r->name},
                 {"fullName", r ? r->fullName : QString()}, {"repoName", r ? r->name : QString()}, {"canGitHub", mine}, {"others", others},
                 {"state", l ? "checking" : "ready"}, {"findings", QVariantList()}, {"blocked", false}, {"canStop", false}, {"refused", false}, {"error", ""}};
    emit removalChanged();
    if (m_demo) {
        demoRemoval();
        return;
    }
    if (!l)
        return;
    const Runner::State run = m_runner.state(path);
    remover::Situation situation{{docker.containers, docker.daemonUp, !docker.engine.isEmpty()}, store.folder(), {}, run.active() && run.kind == "command"};
    for (const Local &other : std::as_const(locals))
        situation.projects << other.path;
    auto *watcher = new QFutureWatcher<QList<mover::Finding>>(this);
    connect(watcher, &QFutureWatcher<QList<mover::Finding>>::finished, this, [this, watcher, path] {
        watcher->deleteLater();
        if (m_removal["path"] != path || m_removal["state"] != "checking")
            return;
        QVariantList rows;
        bool blocked = false, canStop = false;
        for (const mover::Finding &f : watcher->result()) {
            rows << QVariantMap{{"id", f.id}, {"title", f.title}, {"detail", f.detail}, {"level", int(f.level)}};
            blocked |= f.level == mover::Finding::Blocking;
            canStop |= f.id == "containers" && m_runner.state(path).active();
        }
        m_removal["findings"] = rows;
        m_removal["blocked"] = blocked;
        m_removal["canStop"] = canStop;
        m_removal["state"] = "ready";
        emit removalChanged();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [path, situation] { return remover::check(path, situation); }));
}

void Backend::startRemoval(bool folder, bool gitHub, const QString &typedName) {
    if (demoOnly() || m_removal["state"] != "ready" || !(folder || gitHub))
        return;
    const QString path = m_removal["path"].toString(), fullName = m_removal["fullName"].toString();
    if (folder && (path.isEmpty() || m_removal["blocked"].toBool()))
        return;
    // Nothing brings a repository back for sure, so its name is asked for.
    if (gitHub && (!m_removal["canGitHub"].toBool() || typedName.trimmed() != m_removal["repoName"].toString()))
        return;
    m_removal["state"] = "removing";
    m_removal["error"] = "";
    m_removal["refused"] = false;
    emit removalChanged();
    if (!gitHub) {
        removeFolder(path, {});
        return;
    }
    QStringList names{fullName}, clones;
    for (auto it = github.renames.cbegin(); it != github.renames.cend(); ++it)
        if (it.value().compare(fullName, Qt::CaseInsensitive) == 0)
            names << it.key();
    for (const Local *clone : clonesOf("github.com/" + fullName.toLower()))
        if (!folder || clone->path != path)
            clones << clone->path;
    setBusy("remove", true);
    // GitHub goes first: when it refuses, the folder is still where it was.
    github.remove(fullName, [this, path, folder, fullName, names, clones](const QString &error, bool refused) {
        setBusy("remove", false);
        if (!error.isEmpty()) {
            m_removal["state"] = "ready";
            m_removal["error"] = error;
            m_removal["refused"] = refused;
            emit removalChanged();
            return;
        }
        auto finish = [this, path, folder, fullName, names] {
            if (folder) {
                m_removal["canGitHub"] = false; // done, should the folder fail
                removeFolder(path, names);
                return;
            }
            m_removal.clear();
            emit removalChanged();
            emit notify(tr("%1 is deleted on GitHub").arg(fullName), "good", {}, {});
            scan();
        };
        if (clones.isEmpty()) {
            finish();
            return;
        }
        work("remove", [clones, names] {
            for (const QString &clone : clones)
                remover::disconnect(clone, names);
            return backup::Outcome{true, {}};
        }, [finish](const backup::Outcome &) { finish(); });
    });
}

void Backend::removeFolder(const QString &path, const QStringList &goneRepo) {
    auto failed = [this](const QString &error) {
        m_removal["state"] = "ready";
        m_removal["error"] = error;
        emit removalChanged();
        scan();
    };
    setBusy("remove", true);
    m_runner.forget(path, [this, path, goneRepo, failed](const QString &error) {
        if (!error.isEmpty()) {
            setBusy("remove", false);
            failed(error);
            return;
        }
        auto trashed = std::make_shared<QString>();
        work("remove", [path, trashed, goneRepo] {
            const remover::Outcome o = remover::trash(path);
            *trashed = o.trashed;
            if (!o.ok && !goneRepo.isEmpty())
                remover::disconnect(path, goneRepo);
            return backup::Outcome{o.ok, o.error};
        }, [this, path, goneRepo, trashed, failed](const backup::Outcome &o) {
            if (!o.ok) {
                failed(o.error);
                return;
            }
            // Another project may get this path, and its command was never agreed to.
            m_removed.insert(path, {*trashed, goneRepo, store.value(path, "run")});
            store.setValue(path, "run", {});
            const QString name = m_removal["name"].toString();
            m_removal.clear();
            emit removalChanged();
            if (m_logPath == path)
                stopLogs();
            if (m_current == path)
                m_current.clear();
            locals.removeIf([&](const Local &l) { return l.path == path; });
            emit removed(path);
            emit notify(goneRepo.isEmpty() ? tr("%1 is in the trash").arg(name) : tr("%1 is deleted on GitHub, and its folder is in the trash").arg(name),
                        "good", trashed->isEmpty() ? QString() : QString("undoRemoval"), path);
            scheduleRebuild();
            scan();
        });
    });
}

void Backend::cancelRemoval() {
    if (m_removal["state"] == "removing" || m_removal.isEmpty())
        return;
    m_removal.clear();
    emit removalChanged();
}

void Backend::stopForRemoval() {
    const QString path = m_removal["path"].toString();
    const Local *l = local(path);
    if (!l || demoOnly())
        return;
    m_removal["state"] = "checking";
    emit removalChanged();
    m_runner.stop(knownRun(*l), [this, path, fullName = m_removal["fullName"].toString()](const QString &error) {
        if (!error.isEmpty())
            emit notify(error, "bad", {}, {});
        if (m_removal["path"] == path)
            prepareRemoval(path, fullName);
    });
}

void Backend::allowRemoval() {
    const QString line = "gh auth refresh --hostname github.com --scopes delete_repo";
    if (!demoOnly() && !m_launcher->terminalShell(util::home(), line))
        emit notify(tr("No terminal could be opened. Run this yourself: %1").arg(line), "bad", {}, {});
}

void Backend::undoRemoval(const QString &path) {
    if (demoOnly() || !m_removed.contains(path))
        return;
    const Removed was = m_removed.value(path);
    work("remove", [path, was] {
        const remover::Outcome o = remover::restore(was.trashed, path);
        if (o.ok && !was.goneRepo.isEmpty())
            remover::disconnect(path, was.goneRepo);
        return backup::Outcome{o.ok, o.error};
    }, [this, path, was](const backup::Outcome &o) {
        if (o.ok) {
            m_removed.remove(path);
            store.setValue(path, "run", was.run);
        }
        emit notify(o.ok ? tr("%1 is back").arg(util::tilde(path)) : o.error, o.ok ? "good" : "bad", o.ok ? "open" : "", path);
        scan();
    });
}

// ---------------------------------------------------------------- search

void Backend::search(const QString &typed) {
    const QString text = typed.trimmed();
    QVariantList rows;
    m_actions.clear();
    auto add = [&](const QString &group, const QString &title, const QString &detail, const QString &icon, const QString &hint, const QString &what,
                   const QString &argument, const QVariantMap &pic = {}) {
        rows << QVariantMap{{"key", what + "\n" + argument}, {"group", group}, {"title", title}, {"detail", detail}, {"icon", icon}, {"hint", hint}, {"picture", pic}};
        m_actions << qMakePair(what, argument);
    };
    // Names that start with the text come first, then the rest.
    auto rank = [&](const QString &name) {
        if (text.isEmpty())
            return 1;
        const qsizetype at = name.indexOf(text, 0, Qt::CaseInsensitive);
        return at < 0 ? 0 : at == 0 ? 2 : 1;
    };
    QList<const Local *> found;
    for (const Local &l : std::as_const(locals))
        if (isProject(l) && rank(nameOf(l)) > 0)
            found << &l;
    std::stable_sort(found.begin(), found.end(), [&](const Local *a, const Local *b) {
        const int ra = rank(nameOf(*a)), rb = rank(nameOf(*b));
        return ra != rb ? ra > rb : lastWorked(*a) > lastWorked(*b);
    });
    const QString projectsGroup = tr("Projects"), commandsGroup = tr("Commands"), tool = aiTool();
    for (qsizetype i = 0; i < qMin<qsizetype>(found.size(), 6); ++i)
        add(projectsGroup, nameOf(*found[i]), util::tilde(found[i]->path), "folder", tr("Open project"), "project", found[i]->path, picture(pictureKey(*found[i])));

    if (!text.isEmpty()) {
        int count = 0;
        for (const Repo &r : std::as_const(github.repos))
            if (!primary(r.key()) && rank(r.name) > 0 && ++count <= 4)
                add(tr("Repositories"), r.fullName, r.description, "github", tr("Clone"), "clone", r.fullName, picture(r.key()));
    }
    if (!text.isEmpty() && !found.isEmpty()) {
        const Local &l = *found.first();
        const QString name = nameOf(l);
        const Runner::Known known = knownRun(l);
        const Runner::State run = m_runner.state(l.path);
        add(commandsGroup, tr("Start working on %1").arg(name), {}, "desk", {}, "desk", l.path);
        if (run.active())
            add(commandsGroup, tr("Stop %1").arg(name), {}, "stop", {}, "stop", l.path);
        else if (!known.kind.isEmpty())
            add(commandsGroup, tr("Start %1").arg(name), known.command, "play", {}, "start", l.path);
        if (!known.kind.isEmpty())
            add(commandsGroup, tr("Show %1 logs").arg(name), {}, "logs", {}, "logs", l.path);
        add(commandsGroup, tr("Open %1 in a terminal").arg(name), {}, "terminal", {}, "terminal", l.path);
    }
    for (const Local &l : std::as_const(locals)) {
        if (!isProject(l) || text.isEmpty())
            continue;
        const QJsonArray commands = store.value(l.path, "commands").toArray();
        for (int i = 0; i < commands.size(); ++i)
            if (rank(commands[i].toString()) > 0 || (found.size() == 1 && found.first()->path == l.path))
                add(tr("Saved commands"), commands[i].toString(), nameOf(l), "play", {}, "command", QString::number(i) + ":" + l.path);
    }
    const struct { QString title, icon, what, argument; } pages[] = {
        {tr("New project"), "plus", "ui", "new"}, {tr("Refresh repositories"), "refresh", "refresh", ""}, {tr("Clone all missing"), "download", "ui", "cloneAll"},
        {tr("Projects"), "projects", "page", "projects"}, {tr("GitHub"), "github", "page", "github"}, {tr("Running"), "play", "page", "running"},
        {tr("Containers"), "cube", "page", "containers"}, {tr("Logs"), "logs", "page", "logs"}, {tr("Backups"), "cloud", "page", "backups"},
        {tr("Settings"), "settings", "page", "settings"}, {tr("Settings: Vibe folder"), "settings", "page", "settings"},
        {tr("Settings: code editor"), "settings", "page", "settings"}, {tr("Settings: AI tool"), "settings", "page", "settings"},
        {tr("Settings: folders to search"), "settings", "page", "settings"}, {tr("Keyboard shortcuts"), "menu", "ui", "shortcuts"}};
    int count = 0;
    for (const auto &page : pages)
        if (rank(page.title) > 0 && (!text.isEmpty() || ++count <= 2))
            add(page.what == "page" ? tr("Go to") : commandsGroup, page.title, {}, page.icon, {}, page.what, page.argument);
    if (!text.isEmpty() && !tool.isEmpty() && !locals.isEmpty()) {
        const Local *target = local(m_current);
        const QString path = target ? target->path : !found.isEmpty() ? found.first()->path : m_hero["path"].toString();
        if (const Local *l = local(path))
            add(tr("Ask AI"), tr("Ask %1: \"%2\"").arg(ai.name(tool), text), tool == "t3" ? tr("in a new thread in %1").arg(nameOf(*l)) : tr("in %1").arg(nameOf(*l)),
                tool == "t3" ? "t3" : "sparkle", {}, "ask", path + "\n" + text);
    }
    // Rows of one group stand together, in the order the groups first appear.
    QStringList order;
    for (const QVariant &row : std::as_const(rows))
        if (!order.contains(row.toMap()["group"].toString()))
            order << row.toMap()["group"].toString();
    QVariantList sorted;
    QList<QPair<QString, QString>> actions;
    for (const QString &group : std::as_const(order))
        for (qsizetype i = 0; i < rows.size(); ++i)
            if (rows[i].toMap()["group"].toString() == group) {
                sorted << rows[i];
                actions << m_actions[i];
            }
    m_actions = actions;
    m_results.set(sorted);
}

void Backend::runResult(int row) {
    const auto [what, argument] = m_actions.value(row);
    if (what == "project" || what == "logs" || what == "page")
        emit showPage(what == "page" ? argument : what, what == "page" ? QString() : argument);
    else if (what == "ui" || what == "clone")
        emit openSearchItem(what == "ui" ? argument : what, what == "ui" ? QString() : argument);
    else if (what == "desk")
        startWorking(argument);
    else if (what == "start")
        startProject(argument);
    else if (what == "stop")
        stopProject(argument);
    else if (what == "terminal")
        openTerminal(argument);
    else if (what == "refresh")
        refresh();
    else if (what == "command")
        runCommand(argument.section(':', 1), argument.section(':', 0, 0).toInt());
    else if (what == "ask")
        ask(argument.section('\n', 0, 0), {}, argument.section('\n', 1), {}, false);
}

void Backend::setSetting(const QString &key, const QVariant &value) {
    if (key == "folder") {
        const QString folder = util::expand(value.toString().trimmed());
        if (!util::inside(folder, util::home()) || folder == util::home()) {
            emit notify(tr("Choose a folder inside your home folder"), "bad", {}, {});
            return;
        }
        store.setSetting("folder", util::tilde(folder));
        if (!m_demo)
            scan();
    } else if (key == "addScanFolder" || key == "removeScanFolder") {
        QStringList folders = store.list("scanFolders");
        const QString folder = util::expand(value.toString().trimmed());
        if (key == "addScanFolder" && !QFileInfo(folder).isDir()) {
            emit notify(tr("There is no folder %1").arg(util::tilde(folder)), "bad", {}, {});
            return;
        }
        folders.removeAll(folder);
        folders.removeAll(util::tilde(folder));
        if (key == "addScanFolder")
            folders << util::tilde(folder);
        store.setList("scanFolders", folders);
        if (!m_demo)
            scan();
    } else if (key == "editor" || key == "aiTool" || key == "corners") {
        store.setSetting(key, value.toString());
        emit settingChanged(key, value);
    }
    rebuild();
}

QString Backend::unfinished() const {
    if (m_demo)
        return {};
    if (!cloner.tasks.isEmpty())
        for (const auto &task : cloner.tasks)
            if (task.state != Cloner::Task::Failed)
                return tr("Repositories are still being cloned. Closing Vibe stops that; nothing half-finished is left behind.");
    if (isBusy("move"))
        return tr("A project is being moved. Let it finish first.");
    if (isBusy("remove"))
        return tr("A project is being deleted. Let it finish first.");
    for (const QVariant &value : m_busy)
        if (const QString id = value.toString(); id == "commit" || id.startsWith("push:") || id.startsWith("pull:") || id.startsWith("create:"))
            return tr("Git is still working on a project. Let it finish first.");
    return {};
}

void Backend::raise(const QString &path) {
    if (!path.isEmpty() && local(path))
        emit showPage("project", path);
    emit raiseRequested();
}
