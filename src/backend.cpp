// What Backend knows, and how it becomes the rows and words on screen.
// What it does when asked is in backend_actions.cpp.
#include "backend.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QLocale>
#include <QStorageInfo>
#include <QtConcurrent>
#include <algorithm>

#include "util.h"

namespace {

QString cacheFile() { return util::cacheDir() + "/projects.json"; }

QVariantMap pictureMap(const Pictures::Info &info) {
    return {{"oid", info.oid}, {"tint", info.tint}, {"known", info.known},
            {"wide", info.size.width() > info.size.height() * 1.25},
            {"ratio", info.size.isEmpty() ? 1.0 : double(info.size.width()) / info.size.height()}};
}

} // namespace

QJsonObject Local::toJson() const {
    QJsonArray branches;
    for (const git::Branch &b : state.branches)
        if (b.unpushed > 0 || b.name == state.branch)
            branches << QJsonObject{{"name", b.name}, {"oid", b.oid}, {"unpushed", b.unpushed}, {"upstream", b.upstream},
                                    {"behind", b.behind}, {"when", b.committed.toSecsSinceEpoch()}};
    return {{"path", path}, {"repo", repoKey}, {"git", git}, {"empty", empty}, {"worktree", worktree}, {"branch", state.branch},
            {"uncommitted", state.uncommitted}, {"stashes", state.stashes}, {"branches", branches}, {"type", info.type},
            {"collection", info.collection}, {"compose", info.composeFile}, {"ssh", sshBroken}};
}

Local Local::fromJson(const QJsonObject &o) {
    Local l;
    l.path = o["path"].toString();
    l.repoKey = o["repo"].toString();
    l.git = o["git"].toBool();
    l.empty = o["empty"].toBool();
    l.worktree = o["worktree"].toBool();
    l.sshBroken = o["ssh"].toBool();
    l.state.valid = l.git;
    l.state.branch = o["branch"].toString();
    l.state.uncommitted = o["uncommitted"].toInt();
    l.state.stashes = o["stashes"].toInt();
    for (const QJsonValue &b : o["branches"].toArray()) {
        git::Branch branch;
        branch.name = b["name"].toString();
        branch.oid = b["oid"].toString();
        branch.upstream = b["upstream"].toString();
        branch.unpushed = b["unpushed"].toInt();
        branch.behind = b["behind"].toInt();
        branch.committed = QDateTime::fromSecsSinceEpoch(b["when"].toInteger());
        l.state.branches << branch;
    }
    l.info.type = o["type"].toString();
    l.info.collection = o["collection"].toString();
    l.info.composeFile = o["compose"].toString();
    return l;
}

Backend::Backend(bool demo, QObject *parent, Launcher *launcher)
    : QObject(parent), docker(&systemd), ai(launcher), m_demo(demo), m_launcher(launcher), m_runner(&store, &docker, &systemd) {
    m_filter = {{"text", ""}, {"tab", "all"}, {"visibility", ""}, {"language", ""}, {"archived", true}, {"forks", true},
                {"others", false}, {"sort", "pushed"}};
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 6));
    store.setReadOnly(demo);
    m_projectSort = store.setting("projectSort", "worked").toString();

    // Many small changes arrive together; one pass over the lists is enough.
    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(12);
    connect(&m_rebuild, &QTimer::timeout, this, &Backend::rebuild);
    m_reinspect.setSingleShot(true);
    m_reinspect.setInterval(600);
    connect(&m_reinspect, &QTimer::timeout, this, [this] {
        const QStringList paths(m_dirty.begin(), m_dirty.end());
        m_dirty.clear();
        inspect(paths);
    });
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(1200);
    connect(&m_rescan, &QTimer::timeout, this, [this] { scan(store.folder()); });

    connect(&github, &GitHub::changed, this, [this] {
        if (!github.code.isEmpty() && github.code != m_copiedCode) {
            m_copiedCode = github.code;
            QGuiApplication::clipboard()->setText(github.code);
        }
        emit accountChanged();
        scheduleRebuild();
    });
    connect(&github, &GitHub::reposChanged, this, [this] {
        // Which clones belong to which repository may be different now.
        QList<scanner::Found> found;
        for (const Local &l : std::as_const(locals))
            if (l.git)
                found << scanner::Found{git::locate(l.path).value_or(git::Location{l.path, {}, {}, git::Location::Clone}), l.remotes, l.state.branch};
        if (m_scanned)
            setScanned(found);
        requestPictures();
        scheduleRebuild();
    });
    connect(&github, &GitHub::statesChanged, this, [this] {
        for (const Local &l : std::as_const(locals)) {
            // The API knows newer commits than the clone has fetched.
            const Repo *r = repo(l.repoKey);
            const git::Branch *branch = l.state.current();
            if (!r || !branch || unpushedCommits(l) > 0)
                continue;
            const QString there = github.states.value(r->fullName.toLower()).heads.value(branch->name);
            if (!there.isEmpty() && there != branch->oid)
                github.countBehind(r->fullName, branch->oid, branch->name);
        }
        scheduleRebuild();
    });
    connect(&docker, &Docker::changed, this, &Backend::scheduleRebuild);
    connect(&m_runner, &Runner::changed, this, &Backend::scheduleRebuild);
    connect(&docker, &Docker::failed, this, [this](const QString &message) { emit notify(message, "bad", {}, {}); });
    connect(&store, &Store::failed, this, [this](const QString &message) { emit notify(message, "bad", {}, {}); });
    connect(&store, &Store::changed, this, &Backend::scheduleRebuild);
    connect(&pictures, &Pictures::ready, this, &Backend::scheduleRebuild);
    connect(&cloner, &Cloner::changed, this, [this] {
        rebuildRepos();
        emit viewChanged();
    });
    connect(&cloner, &Cloner::finished, this, [this](const QString &fullName, const QString &target) {
        emit notify(tr("%1 is on this computer now").arg(fullName.section('/', 1)), "good", "open", target);
        scan(QFileInfo(target).absolutePath());
    });
    connect(&m_programs, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (github.status == GitHub::Missing && !proc::find("gh").isEmpty()) {
            m_programs.removePaths(m_programs.directories());
            github.check();
        }
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &path) {
        if (path == store.folder()) {
            m_rescan.start();
            return;
        }
        for (const Local &l : std::as_const(locals))
            if (l.git && util::inside(path, l.path))
                m_dirty.insert(l.path);
        if (!m_reinspect.isActive())
            m_reinspect.start();
    });
}

Backend::~Backend() {
    m_cancel->store(true);
    if (m_moveCancel)
        m_moveCancel->store(true);
    m_pool.waitForDone(5000);
}

void Backend::loadCache() {
    github.loadCache();
    for (const QJsonValue &value : util::readJson(cacheFile())["projects"].toArray()) {
        const Local l = Local::fromJson(value.toObject());
        if (QFileInfo(l.path).isDir())
            locals << l;
    }
    requestPictures();
    rebuild();
}

void Backend::start() {
    if (m_started)
        return;
    m_started = true;
    m_sinceInspect.start();
    ai.detect();
    systemd.watch();
    docker.check();
    github.check();
    scan();
}

void Backend::lookOnce() {
    m_once = true;
    github.loadCache();
    github.login = github.login.isEmpty() ? github.repos.isEmpty() ? QString() : github.repos.first().owner : github.login;
    QStringList roots{util::home(), store.folder()};
    for (const QString &folder : store.list("scanFolders"))
        roots << util::expand(folder);
    setScanned(scanner::scan(roots));
    for (Local &l : locals) {
        const Repo *r = repo(l.repoKey);
        if (l.git)
            l.state = git::inspect(l.path);
        l.info = detect::inspect(l.path, r ? r->language : QString());
        l.inspected = true;
    }
    ai.detect();
}

void Backend::scheduleRebuild() {
    if (!m_rebuild.isActive())
        m_rebuild.start();
}

void Backend::retranslate() { rebuild(); emit accountChanged(); }

// ---------------------------------------------------------------- looking up

const Local *Backend::local(const QString &path) const {
    for (const Local &l : locals)
        if (l.path == path)
            return &l;
    return nullptr;
}

Local *Backend::local(const QString &path) { return const_cast<Local *>(std::as_const(*this).local(path)); }

const Repo *Backend::repo(const QString &key) const {
    if (key.isEmpty())
        return nullptr;
    for (const Repo &r : github.repos)
        if (r.key() == key)
            return &r;
    return nullptr;
}

QList<const Local *> Backend::clonesOf(const QString &repoKey) const {
    QList<const Local *> clones;
    for (const Local &l : locals)
        if (l.repoKey == repoKey)
            clones << &l;
    const QString folder = store.folder();
    std::stable_sort(clones.begin(), clones.end(), [&](const Local *a, const Local *b) {
        auto rank = [&](const Local *l) { return (l->worktree ? 2 : 0) + (util::inside(l->path, folder) ? 0 : 1); };
        return rank(a) < rank(b);
    });
    return clones;
}

const Local *Backend::primary(const QString &repoKey) const {
    const auto clones = clonesOf(repoKey);
    return clones.isEmpty() ? nullptr : clones.first();
}

bool Backend::isProject(const Local &l) const {
    if (l.empty)
        return false;
    if (store.value(l.path, "added").toBool())
        return true;
    return (!l.repoKey.isEmpty() && primary(l.repoKey) == &l) || util::inside(l.path, store.folder());
}

QString Backend::nameOf(const Local &l) const {
    // A second clone goes by its folder, or there would be two with one name.
    const Repo *r = repo(l.repoKey);
    return r && primary(l.repoKey) == &l ? r->name : QFileInfo(l.path).fileName();
}

QString Backend::pictureKey(const Local &l) const { return l.path; }

QVariantMap Backend::picture(const QString &key) const { return pictureMap(pictures.info(key)); }

QString Backend::pathOf(const QString &wanted) const {
    const QString asPath = util::expand(wanted);
    for (const Local &l : locals)
        if (l.path == asPath)
            return l.path;
    for (const bool caseless : {false, true})
        for (const Local &l : locals)
            if (isProject(l) && nameOf(l).compare(wanted, caseless ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0)
                return l.path;
    for (const Local &l : locals)
        if (QFileInfo(l.path).fileName().compare(wanted, Qt::CaseInsensitive) == 0)
            return l.path;
    return {};
}

int Backend::behind(const Local &l) const {
    const git::Branch *branch = l.state.current();
    if (!branch)
        return 0;
    const Repo *r = repo(l.repoKey);
    if (r) {
        const RemoteState state = github.states.value(r->fullName.toLower());
        const QString there = state.heads.value(branch->name);
        if (state.valid && !there.isEmpty()) {
            if (there == branch->oid || unpushedCommits(l) > 0)
                return there == branch->oid ? 0 : branch->behind;
            return github.behind.value(r->fullName.toLower() + " " + branch->name + " " + branch->oid, -1);
        }
    }
    return branch->behind;
}

int Backend::unpushedBranches(const Local &l) const {
    const Repo *r = repo(l.repoKey);
    const RemoteState state = r ? github.states.value(r->fullName.toLower()) : RemoteState();
    int count = 0;
    for (const git::Branch &b : l.state.branches)
        // Pushed from somewhere else, or with a remote that can't be fetched.
        count += b.unpushed > 0 && !(state.valid && state.heads.value(b.name) == b.oid);
    return count;
}

int Backend::unpushedCommits(const Local &l) const {
    const Repo *r = repo(l.repoKey);
    const RemoteState state = r ? github.states.value(r->fullName.toLower()) : RemoteState();
    int count = 0;
    for (const git::Branch &b : l.state.branches)
        if (!(state.valid && state.heads.value(b.name) == b.oid))
            count += b.unpushed;
    return count;
}

QDateTime Backend::lastWorked(const Local &l) const {
    const QDateTime opened = QDateTime::fromSecsSinceEpoch(store.value(l.path, "worked").toInteger());
    const QDateTime commit = l.state.lastCommit();
    return commit.isValid() && commit > opened ? commit : opened;
}

void Backend::touch(const QString &path) { store.setValue(path, "worked", QDateTime::currentSecsSinceEpoch()); }

QString Backend::collectionOf(const Local &l) const {
    const QString chosen = store.value(l.path, "collection").toString();
    return chosen.isEmpty() ? l.info.collection : chosen;
}

Backend::Status Backend::statusOf(const Local &l) const {
    if (!l.git)
        return {tr("not in git"), 1, "init"};
    if (!l.state.valid)
        return {l.state.error.isEmpty() ? QString() : tr("git can't read it"), 2, {}};
    const git::Branch *branch = l.state.current();
    const Repo *r = repo(l.repoKey);
    const int branches = unpushedBranches(l), commits = unpushedCommits(l);
    if (!r && l.remotes.isEmpty() && l.inspected)
        return {l.state.head.isEmpty() ? tr("no commits yet") : tr("not on GitHub"), 1, "create"};
    if (r && branches > 1)
        return {tr("%Ln branches not pushed", "", branches), 1, "push"};
    if (r && commits > 0)
        return {tr("%Ln commits not pushed", "", commits), 1, "push"};
    if (l.state.uncommitted > 0)
        return {tr("%Ln uncommitted", "", l.state.uncommitted), 1, "review"};
    const int late = behind(l);
    if (late != 0)
        return {late > 0 ? tr("%Ln commits behind", "", late) : tr("behind GitHub"), 0, "pull"};
    const bool usual = !branch || !r || branch->name == r->defaultBranch || r->defaultBranch.isEmpty();
    const QString pushed = r ? tr("all pushed") : tr("no changes");
    return {usual ? pushed : branch->name + ", " + pushed, 0, {}};
}

Runner::Known Backend::knownRun(const Local &l, bool *approved) const {
    Runner::Known known;
    known.path = l.path;
    known.composeFile = l.info.composeFile;
    const QJsonObject saved = store.value(l.path, "run").toObject();
    const bool never = saved["kind"].toString() == "none"; // the user said it does not run
    if (approved)
        *approved = !saved.isEmpty() && !never;
    if (never)
        return known;
    if (!saved.isEmpty()) {
        known.kind = saved["kind"].toString();
        known.command = saved["command"].toString();
        known.unit = saved["unit"].toString();
        known.port = saved["port"].toInt();
        return known;
    }
    for (const detect::Run &run : l.info.runs) {
        if (run.kind == "desktop")
            continue;
        known.kind = run.kind;
        known.command = run.command;
        known.unit = run.unit;
        known.port = run.port;
        break;
    }
    return known;
}

bool Backend::opensDesktop(const Local &l) const {
    const QJsonObject saved = store.value(l.path, "run").toObject();
    return !l.info.desktop.isEmpty() && saved["kind"].toString() != "none" && !saved["typed"].toBool();
}

// ---------------------------------------------------------------- finding out

void Backend::scan(const QString &only) {
    if (m_demo || (m_scanning && only.isEmpty()))
        return;
    m_scanning = true;
    emit viewChanged();
    QStringList roots{only.isEmpty() ? util::home() : only};
    if (only.isEmpty()) {
        roots << store.folder();
        for (const QString &folder : store.list("scanFolders"))
            roots << util::expand(folder);
        // The parents of everything the user added by hand.
        for (const QString &path : store.projectPaths())
            if (store.value(path, "added").toBool())
                roots << path;
    }
    auto *watcher = new QFutureWatcher<QList<scanner::Found>>(this);
    connect(watcher, &QFutureWatcher<QList<scanner::Found>>::finished, this, [this, watcher, only] {
        watcher->deleteLater();
        m_scanning = false;
        setScanned(watcher->result(), only);
        inspectAll();
        watchFiles();
        if (local(m_openAfterScan))
            emit showPage("project", std::exchange(m_openAfterScan, QString()));
        emit viewChanged();
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [roots, cancel = m_cancel] { return scanner::scan(roots, cancel.get()); }));
}

void Backend::setScanned(const QList<scanner::Found> &newlyFound, const QString &under) {
    QList<scanner::Found> found = newlyFound;
    if (!under.isEmpty())
        for (const Local &l : std::as_const(locals)) // keep what is elsewhere
            if (l.git && !util::inside(l.path, under))
                found << scanner::Found{git::locate(l.path).value_or(git::Location{l.path, {}, {}, git::Location::Clone}), l.remotes, l.state.branch};
    const QString folder = store.folder();
    const auto result = matcher::match(github.repos, found, folder, github.renames,
                                       QString::fromUtf8(util::readFile(util::home() + "/.ssh/config", 256 * 1024)));
    // Only names under the user's own accounts can be renamed repositories of theirs.
    QStringList renamed;
    QSet<QString> owners{github.login.toLower()};
    for (const Repo &r : github.repos)
        owners.insert(r.owner.toLower());
    for (const QString &name : result.unknown)
        if (owners.contains(name.section('/', 0, 0).toLower()))
            renamed << name;
    if (!renamed.isEmpty() && !m_once)
        github.resolveRenames(renamed);

    QHash<int, QString> keyOf;
    for (auto it = result.clones.cbegin(); it != result.clones.cend(); ++it)
        for (const int i : it.value())
            if (!keyOf.contains(i) || it.key() < keyOf[i])
                keyOf.insert(i, it.key());
    QHash<QString, Local> before;
    for (const Local &l : std::as_const(locals))
        before.insert(l.path, l);

    QList<Local> now;
    QStringList repoPaths;
    for (const scanner::Found &f : found)
        repoPaths << f.location.path;
    for (int i = 0; i < found.size(); ++i) {
        const scanner::Found &f = found[i];
        // Somebody else's code inside one of the user's projects belongs to it.
        if (!keyOf.contains(i)) {
            const bool nested = std::any_of(repoPaths.begin(), repoPaths.end(), [&](const QString &other) {
                return other != f.location.path && util::inside(f.location.path, other);
            });
            if (nested || f.location.kind == git::Location::Submodule)
                continue;
        }
        Local l = before.value(f.location.path);
        l.path = f.location.path;
        l.git = true;
        l.empty = false;
        l.worktree = f.location.kind != git::Location::Clone;
        l.remotes = f.remotes;
        l.repoKey = keyOf.value(i);
        if (l.state.branch.isEmpty())
            l.state.branch = f.branch;
        now << l;
    }
    // Folders in ~/Vibe that aren't clones are projects too, unless they only
    // hold one, like app/src.
    for (const QFileInfo &info : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        const QString path = info.absoluteFilePath();
        const bool holdsClone = std::any_of(repoPaths.begin(), repoPaths.end(), [&](const QString &p) { return util::inside(p, path); });
        if (holdsClone || info.fileName().startsWith('.'))
            continue;
        Local l = before.value(path);
        l.path = path;
        l.git = false;
        l.repoKey.clear();
        l.remotes.clear();
        l.state = {};
        l.empty = QDir(path).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        now << l;
    }
    locals = now;
    m_scanned = true;
    requestPictures();
    scheduleRebuild();
}

void Backend::inspectAll() {
    QStringList paths;
    for (const Local &l : std::as_const(locals))
        paths << l.path;
    m_sinceInspect.restart();
    inspect(paths);
    QStringList names;
    for (const Local &l : std::as_const(locals))
        if (const Repo *r = repo(l.repoKey); r && !names.contains(r->fullName))
            names << r->fullName;
    github.fetchStates(names);
    checkSsh();
}

void Backend::inspect(const QStringList &paths) {
    if (m_demo)
        return;
    for (const QString &path : paths) {
        const Local *known = local(path);
        if (!known || m_inspecting.contains(path))
            continue;
        m_inspecting.insert(path);
        const Repo *r = repo(known->repoKey);
        struct Looked { git::State state; detect::Project info; QList<git::Remote> remotes; };
        auto *watcher = new QFutureWatcher<Looked>(this);
        connect(watcher, &QFutureWatcher<Looked>::finished, this, [this, watcher, path] {
            watcher->deleteLater();
            m_inspecting.remove(path);
            if (Local *l = local(path)) {
                const Looked looked = watcher->result();
                l->state = looked.state;
                l->info = looked.info;
                if (l->git)
                    l->remotes = looked.remotes;
                l->inspected = true;
            }
            m_commits.remove(path);
            if (m_inspecting.isEmpty())
                afterInspect();
            scheduleRebuild();
            if (path == m_current)
                loadProjectDetails();
        });
        watcher->setFuture(QtConcurrent::run(&m_pool, [path, isGit = known->git, language = r ? r->language : QString()] {
            Looked looked;
            if (isGit) {
                looked.state = git::inspect(path);
                if (const auto at = git::locate(path))
                    looked.remotes = git::remotes(at->commonDir);
            }
            looked.info = detect::inspect(path, language);
            return looked;
        }));
    }
}

void Backend::afterInspect() {
    QList<Runner::Known> known;
    for (const Local &l : std::as_const(locals))
        if (isProject(l))
            if (const Runner::Known run = knownRun(l); !run.kind.isEmpty())
                known << run;
    m_runner.setProjects(known);
    saveLocals();
}

void Backend::saveLocals() {
    if (m_demo)
        return;
    QJsonArray list;
    for (const Local &l : std::as_const(locals))
        list << l.toJson();
    util::writeJson(cacheFile(), {{"projects", list}});
}

// GitHub refuses an SSH remote when its key is gone from this computer. Asked
// once, because the answer is the same for every project.
void Backend::checkSsh() {
    if (m_sshChecked || m_demo)
        return;
    bool any = false;
    for (const Local &l : std::as_const(locals))
        for (const git::Remote &remote : l.remotes)
            if (const auto url = RemoteUrl::parse(remote.url); url && url->ssh && !l.repoKey.isEmpty() && url->github())
                any = true;
    if (!any)
        return;
    m_sshChecked = true;
    proc::start(this, {"ssh", {"-T", "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", "-o", "StrictHostKeyChecking=accept-new",
                               "-o", "UserKnownHostsFile=/dev/null", "-o", "LogLevel=ERROR", "git@github.com"}, {}, {}, 20000, {}},
                [this](const proc::Result &r) {
        const bool refused = r.err.contains("Permission denied");
        if (!refused && !r.err.contains("successfully authenticated")) {
            m_sshChecked = false; // offline: no answer
            return;
        }
        for (Local &l : locals) {
            l.sshBroken = false;
            for (const git::Remote &remote : std::as_const(l.remotes))
                if (const auto url = RemoteUrl::parse(remote.url); url && url->ssh && url->github() && !l.repoKey.isEmpty())
                    l.sshBroken = refused;
        }
        scheduleRebuild();
    });
}

void Backend::watchFiles() {
    if (m_demo)
        return;
    QStringList wanted;
    if (QFileInfo(store.folder()).isDir())
        wanted << store.folder();
    for (const Local &l : std::as_const(locals)) {
        if (!l.git || (!isProject(l) && l.repoKey.isEmpty()))
            continue;
        // Git replaces its files, so the folders are watched: index, HEAD and
        // the branches of each project.
        if (const auto at = git::locate(l.path)) {
            wanted << at->gitDir;
            if (QFileInfo(at->commonDir + "/refs/heads").isDir())
                wanted << at->commonDir + "/refs/heads";
        }
    }
    QStringList gone, fresh;
    for (const QString &path : m_watcher.directories())
        if (!wanted.contains(path))
            gone << path;
    for (const QString &path : std::as_const(wanted))
        if (!m_watcher.directories().contains(path))
            fresh << path;
    if (!gone.isEmpty())
        m_watcher.removePaths(gone);
    if (!fresh.isEmpty())
        m_watcher.addPaths(fresh);
}

void Backend::requestPictures() {
    if (m_demo || m_once)
        return;
    for (const Local &l : std::as_const(locals))
        if (!l.empty)
            pictures.request({l.path, l.path, {}, {}, {}});
    for (const Repo &r : std::as_const(github.repos))
        if (!primary(r.key()) && github.status == GitHub::Connected)
            pictures.request({r.key(), {}, r.fullName, r.readmePath, r.readmeOid});
}

void Backend::windowActive(bool active) {
    if (!active || m_demo || !m_started)
        return;
    // Files are edited without git noticing, so look again when the user is
    // back, not on a timer.
    if (!m_current.isEmpty())
        inspect({m_current});
    if (m_sinceInspect.elapsed() > 30000) {
        inspectAll();
        if (github.checked.secsTo(QDateTime::currentDateTime()) > 300)
            github.refresh();
    }
    scheduleRebuild(); // "5 min ago"
}

// ---------------------------------------------------------------- the lists

void Backend::rebuild() {
    m_rebuild.stop();
    if (const QStorageInfo disk(QFileInfo::exists(store.folder()) ? store.folder() : util::home()); disk.isValid())
        m_diskFree = m_demo ? QString("412 GB") : util::size(disk.bytesAvailable());
    rebuildRepos();
    rebuildProjects();
    rebuildRunning();
    rebuildContainers();
    rebuildBackups();
    rebuildProject();
    emit viewChanged();
}

void Backend::rebuildRepos() {
    QVariantList rows;
    int all = 0, here = 0, missing = 0;
    QStringList languages;
    const QString text = m_filter["text"].toString(), tab = m_filter["tab"].toString(), visibility = m_filter["visibility"].toString(),
                  language = m_filter["language"].toString(), sort = m_filter["sort"].toString();
    QList<const Repo *> list;
    for (const Repo &r : std::as_const(github.repos)) {
        if (!m_filter["others"].toBool() && r.owner.compare(github.login, Qt::CaseInsensitive) != 0)
            continue;
        if (!r.language.isEmpty() && !languages.contains(r.language))
            languages << r.language;
        if ((!m_filter["archived"].toBool() && r.archived) || (!m_filter["forks"].toBool() && r.fork))
            continue;
        if ((visibility == "public" && r.isPrivate) || (visibility == "private" && !r.isPrivate) || (!language.isEmpty() && r.language != language))
            continue;
        if (!text.isEmpty() && !r.name.contains(text, Qt::CaseInsensitive) && !r.description.contains(text, Qt::CaseInsensitive)
            && !(m_filter["others"].toBool() && r.owner.contains(text, Qt::CaseInsensitive)))
            continue;
        ++all;
        const bool cloned = primary(r.key());
        (cloned ? here : missing)++;
        if ((tab == "here" && !cloned) || (tab == "missing" && cloned))
            continue;
        list << &r;
    }
    std::stable_sort(list.begin(), list.end(), [&](const Repo *a, const Repo *b) {
        if (sort == "name")
            return a->name.compare(b->name, Qt::CaseInsensitive) < 0;
        if (sort == "size")
            return a->sizeKb > b->sizeKb;
        return a->pushed > b->pushed;
    });
    const QString folder = store.folder();
    for (const Repo *r : list) {
        const auto clones = clonesOf(r->key());
        const Cloner::Task task = cloner.tasks.value(r->fullName.toLower());
        const bool mine = r->owner.compare(github.login, Qt::CaseInsensitive) == 0;
        QVariantMap row{{"key", r->key()}, {"name", mine ? r->name : r->fullName}, {"fullName", r->fullName}, {"repoName", r->name},
                        {"description", r->description}, {"mine", mine}, {"isPrivate", r->isPrivate}, {"archived", r->archived}, {"fork", r->fork},
                        {"language", r->language}, {"pushed", util::ago(r->pushed)}, {"url", r->url}, {"cloneUrl", r->url + ".git"},
                        {"size", util::size(r->sizeKb * 1024)}, {"error", ""}, {"path", ""}, {"place", ""}, {"more", QStringList()},
                        {"percent", 0}, {"picture", picture(clones.isEmpty() ? r->key() : pictureKey(*clones.first()))}};
        if (!task.fullName.isEmpty()) {
            row["status"] = task.state == Cloner::Task::Failed ? "failed" : task.state == Cloner::Task::Queued ? "queued" : "cloning";
            row["percent"] = task.percent;
            row["error"] = task.error;
            row["place"] = util::tilde(QFileInfo(task.target).absolutePath());
        } else if (!clones.isEmpty()) {
            row["status"] = util::inside(clones.first()->path, folder) ? "vibe" : "elsewhere";
            row["path"] = clones.first()->path;
            row["place"] = util::tilde(clones.first()->path);
            QStringList more;
            for (qsizetype i = 1; i < clones.size(); ++i)
                more << util::tilde(clones[i]->path);
            row["more"] = more;
        } else {
            row["status"] = "missing";
        }
        rows << row;
    }
    m_repos.set(rows);
    languages.sort();
    m_languages = languages;
    m_counts["all"] = all;
    m_counts["here"] = here;
    m_counts["missing"] = missing;
    int mine = 0;
    for (const Repo &r : std::as_const(github.repos))
        mine += r.owner.compare(github.login, Qt::CaseInsensitive) == 0;
    m_counts["repos"] = mine;
}

QString Backend::deskText(const Local &l) const {
    const QJsonObject desk = store.value(l.path, "desk").toObject();
    QStringList parts;
    if (desk["app"].toBool(true) && canOpen(l))
        parts << tr("the app");
    if (desk["ai"].toBool(true) && !aiTool().isEmpty())
        parts << ai.name(aiTool());
    if (desk["terminal"].toBool(true))
        parts << tr("a terminal");
    if (desk["editor"].toBool(false))
        parts << tr("the editor");
    if (parts.isEmpty())
        return tr("Nothing is chosen for its desk yet");
    if (parts.size() == 1)
        return tr("Opens %1").arg(parts.first());
    return (Hyprland::available() || m_demo ? tr("Opens %1 the way you left them") : tr("Opens %1")).arg(QLocale().createSeparatedList(parts));
}

void Backend::rebuildProjects() {
    QList<const Local *> list;
    for (const Local &l : std::as_const(locals))
        if (isProject(l))
            list << &l;
    QHash<QString, int> perCollection;
    for (const Local *l : std::as_const(list))
        ++perCollection[collectionOf(*l)];
    m_counts["projects"] = list.size();

    // The suggested collections until the user changes them.
    QJsonArray saved = store.setting("collections").toArray();
    if (saved.isEmpty() && !store.setting("collectionsChosen").toBool())
        saved = {QJsonObject{{"id", "apps"}}, QJsonObject{{"id", "boards"}}, QJsonObject{{"id", "tools"}}};
    m_collections.clear();
    for (const QJsonValue &c : std::as_const(saved)) {
        const QString id = c["id"].toString();
        QString name = c["name"].toString();
        if (name.isEmpty())
            name = id == "apps" ? tr("Apps") : id == "boards" ? tr("Boards and devices") : id == "tools" ? tr("Tools") : id;
        m_collections << QVariantMap{{"id", id}, {"name", name}, {"count", perCollection.value(id)},
                                     {"icon", id == "apps" ? "app" : id == "boards" ? "chip" : id == "tools" ? "tool" : "folder"}};
    }

    std::stable_sort(list.begin(), list.end(), [this](const Local *a, const Local *b) { return lastWorked(*a) > lastWorked(*b); });
    auto row = [this](const Local &l) {
        const Repo *r = repo(l.repoKey);
        const Runner::State run = m_runner.state(l.path);
        const Runner::Known known = knownRun(l);
        const Status status = statusOf(l);
        QString what = l.info.type;
        if (run.state == "failed")
            what += (what.isEmpty() ? "" : ", ") + tr("crashed");
        else if (run.active())
            what += (what.isEmpty() ? "" : ", ") + tr("running");
        else if (known.kind == "compose")
            what += ", " + tr("stopped");
        return QVariantMap{{"key", l.path}, {"path", l.path}, {"name", nameOf(l)}, {"place", util::tilde(l.path)},
                           {"what", what}, {"note", status.text}, {"level", status.level}, {"action", status.action},
                           {"crashed", run.state == "failed"}, {"running", run.active()}, {"canOpen", canOpen(l)}, {"canRun", !known.kind.isEmpty()},
                           {"isPrivate", r && r->isPrivate}, {"collection", collectionOf(l)}, {"picture", picture(pictureKey(l))},
                           {"repo", r ? r->fullName : QString()}, {"inVibe", util::inside(l.path, store.folder())}};
    };
    m_hero.clear();
    if (!list.isEmpty()) {
        const Local &l = *list.first();
        m_hero = row(l);
        const Runner::State run = m_runner.state(l.path);
        m_hero["desk"] = deskText(l);
        m_hero["state"] = run.state;
        m_hero["stateText"] = run.state == "running" ? (run.port ? tr("Running on port %1").arg(run.port) : tr("Running"))
                              : run.state == "starting" ? tr("Starting") : run.state == "failed" ? tr("Crashed, exit code %1").arg(run.exitCode)
                              : knownRun(l).kind.isEmpty() ? QString() : tr("Not running");
    }

    // What needs a look, the most important first, and only a few.
    QVariantList attention;
    QSet<QString> seen;
    for (int pass = 0; pass < 4; ++pass)
        for (const Local *l : std::as_const(list)) {
            if (attention.size() >= 3)
                break;
            if (seen.contains(l->path))
                continue; // one line each: its own page has the rest
            const QString name = nameOf(*l);
            const Runner::State run = m_runner.state(l->path);
            const Status status = statusOf(*l);
            const auto add = [&](const QString &text, const QString &button, const QString &action, bool bad) {
                seen << l->path;
                attention << QVariantMap{{"key", action + l->path}, {"path", l->path}, {"text", text}, {"button", button}, {"action", action}, {"bad", bad}};
            };
            const int late = behind(*l);
            if (pass == 0 && run.state == "failed")
                add(tr("%1: crashed").arg(name), tr("Logs"), "logs", true);
            else if (pass == 1 && status.action == "push")
                add(name + ": " + status.text, tr("Push"), "push", false);
            else if (pass == 2 && l->git && !l->repoKey.isEmpty() && l->state.uncommitted > 0)
                add(name + ": " + tr("%Ln uncommitted changes", "", l->state.uncommitted), tr("Review"), "review", false);
            else if (pass == 3 && l->git && late != 0 && l->state.uncommitted == 0 && status.action == "pull")
                add(name + ": " + (late > 0 ? tr("%Ln new commits on GitHub", "", late) : tr("new commits on GitHub")), tr("Pull"), "pull", false);
        }
    m_attention.set(attention);

    if (m_projectSort == "name")
        std::stable_sort(list.begin(), list.end(), [this](const Local *a, const Local *b) { return nameOf(*a).compare(nameOf(*b), Qt::CaseInsensitive) < 0; });
    else if (m_projectSort == "status")
        std::stable_sort(list.begin(), list.end(), [this](const Local *a, const Local *b) {
            auto rank = [this](const Local *l) {
                const Runner::State run = m_runner.state(l->path);
                const Status s = statusOf(*l);
                return run.state == "failed" ? 0 : run.active() ? 1 : s.level > 0 ? 2 : !s.action.isEmpty() ? 3 : 4;
            };
            return rank(a) < rank(b);
        });
    QVariantList rows;
    for (const Local *l : std::as_const(list)) {
        // The one at the top isn't repeated, unless a collection is asked for.
        if (m_collection.isEmpty() ? (m_projectSort == "worked" && list.size() > 1 && l->path == m_hero["path"].toString()) : collectionOf(*l) != m_collection)
            continue;
        rows << row(*l);
    }
    m_projects.set(rows);
}

void Backend::rebuildRunning() {
    QVariantList rows;
    qint64 memory = 0;
    for (const Local &l : std::as_const(locals)) {
        if (!isProject(l))
            continue;
        const Runner::State run = m_runner.state(l.path);
        if (!run.active() && run.state != "failed")
            continue;
        const Runner::Known known = knownRun(l);
        QString what;
        if (run.kind == "compose")
            what = tr("Docker Compose, %Ln containers", "", run.containers);
        else if (run.kind == "system")
            what = run.enabled ? tr("System service, starts with the computer") : tr("System service");
        else if (run.kind == "user")
            what = run.enabled ? tr("Your service, starts with the computer") : tr("Your service");
        else
            what = known.command;
        memory += run.active() ? qMax<qint64>(0, run.memory) : 0;
        rows << QVariantMap{{"key", l.path}, {"path", l.path}, {"name", nameOf(l)}, {"what", what}, {"state", run.state}, {"kind", run.kind},
                            {"port", run.port ? QString::number(run.port) : QString()},
                            {"cpu", run.cpu >= 0 && run.active() ? QLocale().toString(run.cpu, 'f', 1) + "%" : QString()},
                            {"memory", run.memory >= 0 && run.active() ? util::size(run.memory) : QString()},
                            {"uptime", run.state == "failed" ? tr("Crashed, exit code %1").arg(run.exitCode)
                                       : run.since ? util::duration(QDateTime::currentSecsSinceEpoch() - run.since) : QString()},
                            {"canOpen", run.port > 0 || opensDesktop(l)}, {"picture", picture(pictureKey(l))}};
    }
    int active = 0;
    for (const QVariant &row : std::as_const(rows))
        active += row.toMap()["state"] != "failed";
    m_runningList.set(rows);
    m_counts["running"] = active;
    m_counts["runningMemory"] = memory > 0 ? util::size(memory) : QString();
}

QVariantMap Backend::containerRow(const Container &c) const {
    const qint64 up = c.started.isValid() ? c.started.secsTo(QDateTime::currentDateTime()) : 0;
    QString status;
    int level = 0;
    if (c.state == "running") {
        status = tr("Up %1").arg(util::duration(up));
        if (c.health == "healthy")
            status = tr("%1, healthy").arg(status);
        else if (c.health == "unhealthy") {
            status = tr("%1, not healthy").arg(status);
            level = 2;
        } else if (c.health == "starting") {
            status = tr("%1, starting").arg(status);
            level = 1;
        }
    } else if (c.state == "restarting") {
        status = tr("Restarting, exit code %1").arg(c.exitCode);
        level = 2;
    } else if (c.state == "paused") {
        status = tr("Paused");
        level = 1;
    } else if (c.state == "exited" && c.exitCode != 0 && c.exitCode != 137 && c.exitCode != 143) {
        status = tr("Stopped, exit code %1").arg(c.exitCode);
        level = 2;
    } else {
        status = tr("Stopped");
    }
    return {{"key", c.id}, {"id", c.id}, {"service", c.service}, {"image", c.image}, {"state", c.state}, {"status", status}, {"level", level},
            {"running", c.running()}, {"port", c.ports.isEmpty() ? QString() : ":" + c.ports.first()}, {"ports", c.ports.join(", ")},
            {"cpu", c.cpu >= 0 ? QLocale().toString(c.cpu, 'f', 1) + "%" : QString()}, {"memory", c.memory >= 0 ? util::size(c.memory) : QString()}};
}

void Backend::rebuildContainers() {
    QVariantList rows;
    QSet<QString> shown;
    auto header = [](QVariantMap row, const QString &group, const QString &title, const QString &path, bool compose) {
        row["group"] = group;
        row["groupTitle"] = title;
        row["path"] = path;
        row["compose"] = compose;
        return row;
    };
    for (const Local &l : std::as_const(locals)) {
        if (!isProject(l))
            continue;
        QSet<QString> services;
        QVariantList group;
        for (const Container &c : std::as_const(docker.containers)) {
            if (c.workingDir.isEmpty() || !util::inside(QDir::cleanPath(c.workingDir), l.path))
                continue;
            shown.insert(c.id);
            services.insert(c.service);
            group << header(containerRow(c), l.path, nameOf(l), l.path, !l.info.composeFile.isEmpty());
        }
        for (const detect::Service &s : l.info.services)
            if (!services.contains(s.name))
                group << header({{"key", l.path + "#" + s.name}, {"id", ""}, {"service", s.name}, {"image", s.image}, {"state", "none"},
                                 {"status", tr("Not started")}, {"level", 0}, {"running", false}, {"ports", s.ports.join(", ")},
                                 {"port", s.ports.isEmpty() ? QString() : ":" + s.ports.first()}, {"cpu", ""}, {"memory", ""}},
                                l.path, nameOf(l), l.path, true);
        rows += group;
    }
    for (const Container &c : std::as_const(docker.containers))
        if (!shown.contains(c.id))
            rows << header(containerRow(c), c.project.isEmpty() ? "other" : "compose:" + c.project,
                           c.project.isEmpty() ? tr("Other containers") : c.project, QString(), false);
    m_containerList.set(rows);
}

void Backend::rebuildBackups() {
    QVariantList risk, unconnected, safe;
    const QStringList hidden = store.list("hiddenBackups");
    QList<const Local *> list;
    for (const Local &l : std::as_const(locals))
        list << &l;
    std::stable_sort(list.begin(), list.end(), [this](const Local *a, const Local *b) { return lastWorked(*a) > lastWorked(*b); });
    for (const Local *l : std::as_const(list)) {
        if (l->empty || (!l->inspected && !m_demo && m_scanned && l->git && l->state.branches.isEmpty()))
            continue;
        const Repo *r = repo(l->repoKey);
        const int branches = unpushedBranches(*l), commits = unpushedCommits(*l);
        QVariantMap row{{"key", l->path}, {"path", l->path}, {"name", nameOf(*l)}, {"place", util::tilde(l->path)}, {"picture", picture(pictureKey(*l))},
                        {"text", ""}, {"extra", ""}, {"warn", true}, {"action", ""}, {"button", ""}, {"hidden", false}};
        if (r) {
            QStringList parts;
            if (branches > 1) {
                bool never = true;
                for (const git::Branch &b : l->state.branches)
                    never &= b.unpushed == 0 || b.upstream.isEmpty();
                parts << (never ? tr("%Ln branches were never pushed", "", branches) : tr("%Ln branches are not pushed", "", branches));
            } else if (commits > 0) {
                parts << tr("%Ln commits are not pushed", "", commits);
            }
            if (l->state.uncommitted > 0)
                parts << tr("%Ln uncommitted changes", "", l->state.uncommitted);
            if (l->state.stashes > 0)
                parts << tr("%Ln stashes, only on this computer", "", l->state.stashes);
            if (parts.isEmpty()) {
                row["text"] = r->pushed.isValid() ? tr("pushed %1").arg(util::ago(r->pushed)) : QString();
                safe << row;
                continue;
            }
            row["text"] = parts.takeFirst();
            row["extra"] = parts.join(", ");
            if (commits > 0) {
                row["action"] = "push";
                row["button"] = branches > 1 ? tr("Push %Ln branches", "", branches) : tr("Push");
            } else if (l->state.uncommitted > 0) {
                row["action"] = "review";
                row["button"] = tr("Review");
            } else {
                row["action"] = "terminal";
                row["button"] = tr("Open terminal");
            }
            if (hidden.contains(l->path) && commits == 0 && l->state.uncommitted == 0)
                continue; // only stashes, and the user has seen them
            risk << row;
            continue;
        }
        if (hidden.contains(l->path))
            continue;
        if (!l->git) {
            row["text"] = tr("Not in git yet");
            row["action"] = "init";
            row["button"] = tr("Set up git");
        } else if (l->remotes.isEmpty()) {
            row["text"] = l->state.head.isEmpty() && l->inspected ? tr("No commits yet") : tr("No GitHub repo yet");
            if (l->state.uncommitted > 0)
                row["extra"] = tr("%Ln uncommitted changes", "", l->state.uncommitted);
            row["action"] = l->state.head.isEmpty() && l->inspected ? "review" : "create";
            row["button"] = row["action"] == "review" ? tr("Review") : tr("Create private repo");
        } else {
            const bool changed = l->state.uncommitted > 0 || commits > 0;
            row["text"] = l->state.uncommitted > 0 ? tr("Cloned from someone else, %Ln uncommitted changes", "", l->state.uncommitted)
                          : commits > 0 ? tr("Cloned from someone else, %Ln commits of yours", "", commits) : tr("Cloned from someone else, no changes");
            row["warn"] = changed;
            row["action"] = "hide";
            row["button"] = tr("Hide");
        }
        unconnected << row;
    }
    m_atRisk.set(risk);
    m_unconnected.set(unconnected);
    m_safe.set(safe);
    m_counts["risk"] = risk.size();
    m_counts["hiddenBackups"] = hidden.size();
}

void Backend::rebuildProject() {
    const Local *l = local(m_current);
    if (!l) {
        if (!m_project.isEmpty()) {
            m_project.clear();
            emit projectChanged();
        }
        return;
    }
    const Repo *r = repo(l->repoKey);
    const RemoteState remote = r ? github.states.value(r->fullName.toLower()) : RemoteState();
    const Pictures::Info pic = pictures.info(pictureKey(*l));
    bool approved = false;
    const Runner::Known known = knownRun(*l, &approved);
    const Runner::State run = m_runner.state(l->path);

    QVariantMap p{{"path", l->path}, {"name", nameOf(*l)}, {"place", util::tilde(l->path)}, {"repo", r ? r->fullName : QString()},
                  {"isPrivate", r && r->isPrivate}, {"url", r ? r->url : QString()}, {"branch", l->state.branch}, {"git", l->git},
                  {"picture", pictureMap(pic)}, {"gallery", pic.gallery}, {"type", l->info.type}, {"composeFile", l->info.composeFile},
                  {"inVibe", util::inside(l->path, store.folder())}, {"collection", collectionOf(*l)},
                  {"notes", store.value(l->path, "notes").toString()}, {"canOpen", canOpen(*l)}};
    QStringList branches;
    for (const git::Branch &b : l->state.branches)
        branches << b.name;
    p["branches"] = branches;

    QVariantList commits;
    for (const git::Commit &c : m_commits.value(l->path))
        commits << QVariantMap{{"subject", c.subject}, {"when", util::ago(c.when, true)}, {"oid", c.oid}, {"author", c.author}};
    p["commits"] = commits;
    QVariantList threads;
    for (const AiThread &t : m_threads.value(l->path).mid(0, 4))
        threads << QVariantMap{{"title", t.title}, {"when", util::ago(t.updated, true)}, {"link", t.link}, {"status", t.status}};
    p["threads"] = threads;
    p["threadsLoading"] = m_threadsLoading.contains(l->path);

    QVariantList containers;
    for (const QVariant &row : m_containerList.items())
        if (row.toMap()["path"] == l->path)
            containers << row;
    p["containers"] = containers;

    // Desk
    const QJsonObject desk = store.value(l->path, "desk").toObject();
    QVariantList items;
    for (const QString &item : {QString("app"), QString("ai"), QString("terminal"), QString("editor")}) {
        const bool possible = item == "app" ? p["canOpen"].toBool() : item == "ai" ? !aiTool().isEmpty() : true;
        if (possible)
            items << QVariantMap{{"id", item}, {"on", desk[item].toBool(item != "editor")},
                                 {"name", item == "app" ? nameOf(*l) : item == "ai" ? ai.name(aiTool()) : item == "terminal" ? tr("Terminal") : tr("Editor")}};
    }
    p["desk"] = QVariantMap{{"items", items}, {"workspace", desk["workspace"].toInt()}, {"hyprland", Hyprland::available() || m_demo}};

    // Service
    const bool dockerStarts = known.kind != "compose" || docker.startsWithComputer;
    p["service"] = QVariantMap{
        {"kind", known.kind}, {"command", known.command}, {"approved", approved}, {"state", run.state}, {"port", run.port ? run.port : known.port},
        {"text", known.kind.isEmpty() ? QString() : run.state == "running" ? tr("Running") : run.state == "starting" ? tr("Starting")
                 : run.state == "failed" ? tr("Crashed, exit code %1").arg(run.exitCode) : tr("Stopped")},
        {"active", run.active()}, {"failed", run.state == "failed"}, {"enabled", run.enabled},
        // Containers follow Docker itself, through their own restart rule.
        {"canEnable", run.canEnable && known.kind != "compose" && dockerStarts}, {"busy", isBusy("run:" + l->path)}};

    // GitHub
    QVariantList lines;
    auto line = [&](const QString &text, int level, const QString &button = {}, const QString &action = {}) {
        lines << QVariantMap{{"text", text}, {"level", level}, {"button", button}, {"action", action}};
    };
    if (!l->git) {
        line(tr("Not in git yet"), 1, tr("Set up git"), "init");
    } else {
        if (l->sshBroken)
            line(tr("GitHub accepts no SSH key from this computer, so this project can't fetch or push. Its state comes from GitHub itself."), 1,
                 tr("Use HTTPS"), "https");
        if (l->state.uncommitted > 0)
            line(tr("%Ln uncommitted changes", "", l->state.uncommitted), 1, tr("Review"), "review");
        const int unpushed = unpushedCommits(*l), several = unpushedBranches(*l), late = behind(*l);
        if (!r && l->remotes.isEmpty())
            line(tr("No GitHub repo yet"), 1, tr("Create"), "create");
        else if (unpushed > 0)
            line(several > 1 ? tr("%Ln branches not pushed", "", several) : tr("%Ln commits not pushed", "", unpushed), 1, r ? tr("Push") : QString(), "push");
        else
            line(l->state.uncommitted > 0 ? tr("Everything committed is pushed") : tr("Everything is pushed"), 3);
        if (l->state.stashes > 0)
            line(tr("%Ln stashes, only on this computer", "", l->state.stashes), 1);
        if (late != 0)
            line(late > 0 ? tr("%Ln new commits on GitHub", "", late) : tr("New commits on GitHub"), 0, tr("Pull"), "pull");
        if (r && !remote.checks.isEmpty())
            line(remote.checks == "passed" ? tr("Checks on %1 passed").arg(r->defaultBranch) : remote.checks == "failed" ? tr("Checks on %1 failed").arg(r->defaultBranch)
                 : tr("Checks on %1 are running").arg(r->defaultBranch), remote.checks == "passed" ? 3 : remote.checks == "failed" ? 2 : 0,
                 remote.checks == "failed" ? tr("Open") : QString(), "actions");
        if (remote.pullRequests > 0)
            line(tr("%Ln open pull requests", "", remote.pullRequests), 0, tr("Open"), "pulls");
        if (remote.issues > 0)
            line(tr("%Ln open issues", "", remote.issues), 0, tr("Open"), "issues");
    }
    p["github"] = lines;
    QStringList commands;
    for (const QJsonValue &c : store.value(l->path, "commands").toArray())
        commands << c.toString();
    p["commands"] = commands;
    if (p != m_project) {
        m_project = p;
        emit projectChanged();
    }
}

QVariantMap Backend::account() const {
    const auto install = GitHub::installCommand();
    static const QHash<int, QString> names{{GitHub::Checking, "checking"}, {GitHub::Missing, "missing"}, {GitHub::SignedOut, "signedOut"}, {GitHub::Connected, "connected"}};
    QString initials;
    for (const QString &part : github.login.split('-', Qt::SkipEmptyParts))
        initials += part.left(1).toUpper();
    if (initials.size() > 2) // first and one more, as in "ada-the-coder" -> AT
        initials = initials.left(2);
    QString checked;
    if (github.refreshing)
        checked = tr("checking now");
    else if (github.checked.isValid())
        checked = tr("checked %1").arg(util::ago(github.checked));
    return {{"status", names[github.status]}, {"login", github.login}, {"initials", initials}, {"accounts", github.accounts}, {"version", github.version},
            {"offline", github.offline}, {"refreshing", github.refreshing}, {"error", github.error}, {"checked", checked},
            {"command", install.display}, {"download", install.download}, {"code", github.code},
            {"copied", !github.code.isEmpty() && qGuiApp && QGuiApplication::clipboard()->text() == github.code}, {"signingIn", github.signingIn}, {"signInError", github.signInError}};
}

QVariantMap Backend::dockerState() const {
    const QString name = docker.engine == "podman" ? "Podman" : "Docker";
    QString text;
    if (docker.known && !docker.engine.isEmpty())
        text = docker.busy ? tr("%1 is changing").arg(name) : docker.daemonUp ? tr("%1 is on").arg(name) : tr("%1 is off").arg(name);
    return {{"installed", !docker.engine.isEmpty()}, {"name", name}, {"up", docker.daemonUp}, {"known", docker.known}, {"busy", docker.busy},
            {"canControl", docker.canControl}, {"text", text}, {"error", docker.error}, {"compose", docker.compose()}};
}

QVariantList Backend::aiToolList() const {
    QVariantList list;
    for (const auto &tool : ai.tools)
        list << QVariantMap{{"id", tool.id}, {"name", tool.name}};
    return list;
}

QString Backend::aiTool() const { return ai.preferred(store.setting("aiTool").toString()); }

QVariantMap Backend::settings() const {
    QStringList folders;
    for (const QString &folder : store.list("scanFolders"))
        folders << util::tilde(util::expand(folder));
    return {{"folder", util::tilde(store.folder())}, {"scanFolders", folders}, {"editor", store.setting("editor").toString()},
            {"aiTool", aiTool()}, {"corners", store.setting("corners", "rounded").toString()},
            {"editorFound", Launcher::editorCommand({}).first}, {"hyprland", Hyprland::available()},
            {"undo", m_demo ? QString() : [] {
                const auto last = mover::lastMove();
                return last.valid() ? util::tilde(last.to) : QString();
            }()}};
}
