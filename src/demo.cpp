#include "demo.h"

#include "util.h"

namespace {

struct Example {
    const char *name, *description, *language;
    bool isPrivate;
    int pushedMinutes;      // ago
    const char *where;      // vibe, elsewhere, missing, cloning
    const char *type, *collection;
    bool picture;
};

const Example examples[] = {
    {"harbor", "Photo library that runs on your own server", "Python", true, 24, "vibe", "Docker", "apps", true},
    {"recipe-box", "Family recipes with a shopping list, works offline", "TypeScript", false, 95, "vibe", "Web app", "apps", true},
    {"lumen-desk", "Firmware for a desk lamp that follows the daylight", "C++", true, 190, "vibe", "ESP32 firmware", "boards", true},
    {"kettle", "Command line timer that knows your calendar", "Go", false, 260, "vibe", "Command line tool", "tools", true},
    {"tidewatch", "Tide clock for a small e-paper display", "Rust", false, 300, "vibe", "Rust app", "boards", true},
    {"trail-notes", "Offline hiking notes with maps and photos", "Kotlin", true, 480, "vibe", "Android app", "apps", true},
    {"macropad-rev-b", "Twelve-key macro pad with a rotary knob (KiCad)", "Python", true, 1500, "vibe", "KiCad board", "boards", true},
    {"sprout", "Plant monitor: soil, light and a gentle reminder", "Python", false, 2900, "vibe", "Docker", "boards", true},
    {"paperboy", "Quiet RSS reader for the desktop", "C++", false, 4400, "vibe", "Desktop app", "apps", true},
    {"beacon-board", "Bluetooth beacon the size of a coin", "C", true, 8800, "vibe", "KiCad board", "boards", true},
    {"dotfiles", "Shell, editor and window manager settings", "Shell", false, 10200, "elsewhere", "Shell scripts", "tools", false},
    {"old-portfolio", "The website before this one", "HTML", false, 700000, "missing", "", "", false},
    {"voice-memo", "Records, transcribes and files voice memos", "Swift", true, 61000, "missing", "", "", false},
    {"mapmaker", "Turns a GPX file into a printable map", "JavaScript", false, 72000, "cloning", "", "", false},
};

const char owner[] = "vibe-demo";

QString oid(int seed) { return QString("%1").arg(seed * 7919 + 104729, 40, 16, QChar('0')); }

QDateTime minutesAgo(int minutes) { return QDateTime::currentDateTime().addSecs(-60 * qint64(minutes)); }

} // namespace

void Demo::fill(Backend &b, int repositories, const QString &page) {
    GitHub &gh = b.github;
    gh.status = GitHub::Connected;
    gh.login = owner;
    gh.accounts = {owner};
    gh.version = "2.106.0";
    gh.checked = QDateTime::currentDateTime();
    if (page.startsWith("setup")) { // the first run, waiting for an answer
        gh.status = page == "setup:install" ? GitHub::Missing : GitHub::SignedOut;
        gh.signingIn = page == "setup:code";
        gh.code = gh.signingIn ? "WXYZ-1234" : "";
    }
    gh.repos.clear();
    b.locals.clear();
    b.ai.tools = {{"t3", "T3 Code"}, {"claude", "Claude Code"}};
    b.docker.engine = "docker";
    b.docker.known = b.docker.daemonUp = b.docker.canControl = true;
    const QString folder = b.store.folder();

    int index = 0;
    for (const Example &e : examples) {
        if (repositories >= 0 && index >= repositories)
            break;
        ++index;
        Repo r;
        r.name = e.name;
        r.owner = owner;
        r.fullName = QString("%1/%2").arg(owner, e.name);
        r.id = r.fullName;
        r.description = e.description;
        r.language = e.language;
        r.isPrivate = e.isPrivate;
        r.archived = r.name == "old-portfolio";
        r.pushed = minutesAgo(e.pushedMinutes);
        r.url = "https://github.com/" + r.fullName;
        r.defaultBranch = "main";
        r.sizeKb = 900 + index * 2300;
        gh.repos << r;
        const QString where = e.where, resource = e.picture ? QString(":/demo/%1.svg").arg(e.name) : QString();
        if (where == "missing" || where == "cloning") {
            b.pictures.addBuiltin(r.key(), {});
            if (where == "cloning") {
                Cloner::Task task;
                task.fullName = r.fullName;
                task.target = folder + "/" + r.name;
                task.state = Cloner::Task::Running;
                task.percent = 62;
                b.cloner.tasks.insert(r.fullName.toLower(), task);
            }
            continue;
        }
        Local l;
        l.path = where == "vibe" ? folder + "/" + r.name : util::home() + "/projects/" + r.name;
        l.repoKey = r.key();
        l.git = l.inspected = true;
        l.remotes = {{"origin", r.url + ".git"}};
        l.state.valid = true;
        l.state.branch = r.name == "macropad-rev-b" ? "rev-b" : "main";
        l.state.head = oid(index);
        git::Branch main;
        main.name = l.state.branch;
        main.oid = oid(index);
        main.upstream = "origin/" + main.name;
        main.committed = r.pushed;
        l.state.branches << main;
        l.info.type = e.type;
        l.info.collection = e.collection;
        if (r.name == "harbor") {
            l.state.uncommitted = 3;
            l.info.composeFile = "compose.yaml";
            l.info.services = {{"web", "nginx:alpine", {"8080"}}, {"api", "harbor-api", {"8000"}}, {"database", "postgres:16", {"5432"}},
                               {"cache", "redis:7", {"6379"}}, {"thumbnails", "harbor-api", {}}, {"scheduler", "harbor-api", {}}};
            l.info.runs = {{"compose", "docker compose up -d", {}, {}, 8080}};
        } else if (r.name == "kettle") {
            for (const char *name : {"calendar-sync", "quiet-hours"}) {
                git::Branch extra;
                extra.name = name;
                extra.oid = oid(200 + int(l.state.branches.size()));
                extra.unpushed = 2;
                extra.committed = r.pushed;
                l.state.branches << extra;
            }
            l.info.runs = {{"command", "go run .", {}, {}, 0}};
        } else if (r.name == "recipe-box") {
            l.info.runs = {{"command", "npm run dev", {}, {}, 5173}};
        } else if (r.name == "sprout") {
            l.state.branches.first().behind = 4;
            l.info.composeFile = "docker-compose.yml";
            l.info.services = {{"web", "sprout-web", {"8090"}}, {"sensors", "sprout-sensors", {}}};
            l.info.runs = {{"compose", "docker compose up -d", {}, {}, 8090}};
        } else if (r.name == "paperboy") {
            l.info.runs = {{"command", "make run", {}, {}, 0}};
        }
        b.locals << l;
        QStringList gallery;
        if (r.name == "harbor")
            gallery = {":/demo/harbor-library.svg", ":/demo/harbor-map.svg", ":/demo/harbor-people.svg"};
        b.pictures.addBuiltin(l.path, resource, gallery);
        gh.states.insert(r.fullName.toLower(), {{{l.state.branch, r.name == "sprout" ? oid(999) : oid(index)}}, "passed", r.name == "recipe-box" ? 1 : 0,
                                                r.name == "recipe-box" ? 3 : 0, true});
        if (r.name == "sprout")
            gh.behind.insert(r.fullName.toLower() + " main " + oid(index), 4);
    }
    static const char *const languages[] = {"Python", "C++", "TypeScript", "Go", "Rust", ""};
    for (; repositories >= 0 && index < repositories; ++index) {
        Repo r;
        r.name = index % 37 == 0 ? QString("a-very-long-repository-name-that-goes-on-and-on-until-it-no-longer-fits-in-the-row-%1").arg(index) : QString("example-%1").arg(index);
        r.owner = owner;
        r.fullName = r.owner + "/" + r.name;
        r.description = index % 3 ? "An invented repository for testing long lists" : "";
        r.language = languages[index % 6];
        r.isPrivate = index % 4 == 0;
        r.pushed = minutesAgo(index * 700);
        r.url = "https://github.com/" + r.fullName;
        r.defaultBranch = "main";
        r.sizeKb = index * 100;
        gh.repos << r;
        if (index % 2 == 0) {
            Local l;
            l.path = folder + "/" + r.name;
            l.repoKey = r.key();
            l.git = l.inspected = l.state.valid = true;
            l.state.branch = "main";
            git::Branch main;
            main.name = "main";
            main.oid = oid(index);
            main.committed = r.pushed;
            l.state.branches << main;
            l.info.type = "Python app";
            l.info.collection = "apps";
            b.locals << l;
            gh.states.insert(r.fullName.toLower(), {{{"main", oid(index)}}, "", 0, 0, true});
        }
        b.pictures.addBuiltin(index % 2 ? r.key() : folder + "/" + r.name, {});
    }

    const QString harbor = folder + "/harbor", recipes = folder + "/recipe-box";
    if (b.local(harbor)) {
        // Not on GitHub: one that has no repository, one that is somebody else's.
        Local plain;
        plain.path = util::home() + "/Documents/tax-helper";
        plain.git = plain.inspected = plain.state.valid = true;
        plain.state.branch = "main";
        plain.state.head = oid(70);
        b.locals << plain;
        Local other = plain;
        other.path = util::home() + "/Documents/font-tools";
        other.remotes = {{"origin", "https://github.com/example/font-tools.git"}};
        b.locals << other;
        b.pictures.addBuiltin(plain.path, {});
        b.pictures.addBuiltin(other.path, {});

        const auto started = QDateTime::currentDateTime().addSecs(-12 * 60 - 5);
        int n = 0;
        for (const detect::Service &s : b.local(harbor)->info.services) {
            Container c;
            c.id = QString("demo%1").arg(++n);
            c.name = "harbor-" + s.name + "-1";
            c.service = s.name;
            c.project = "harbor";
            c.workingDir = harbor;
            c.image = s.image;
            c.state = s.name == "thumbnails" ? "restarting" : "running";
            c.exitCode = s.name == "thumbnails" ? 1 : 0;
            c.health = s.name == "api" || s.name == "database" || s.name == "cache" ? "healthy" : "";
            c.ports = s.ports;
            c.started = started;
            c.cpu = .3 + n * .2;
            c.memory = 120000000 + n * 61000000;
            b.docker.containers << c;
        }
    }
    QList<Runner::Known> known;
    for (const Local &l : std::as_const(b.locals))
        if (const Runner::Known run = b.knownRun(l); !run.kind.isEmpty())
            known << run;
    b.m_runner.setKnown(known);
    if (b.local(recipes)) {
        Runner::State run;
        run.state = "running";
        run.kind = "command";
        run.since = QDateTime::currentSecsSinceEpoch() - 3 * 3600 - 60;
        run.cpu = .3;
        run.memory = 74000000;
        run.port = 5173;
        run.canEnable = true;
        b.m_runner.setState(recipes, run);
        b.store.setValue(recipes, "run", QJsonObject{{"kind", "command"}, {"command", "npm run dev"}, {"port", 5173}});
        b.store.setValue(harbor, "run", QJsonObject{{"kind", "compose"}, {"command", "docker compose up -d"}, {"port", 8080}});
        b.store.setValue(harbor, "worked", QDateTime::currentSecsSinceEpoch() - 300);
        b.store.setValue(recipes, "worked", QDateTime::currentSecsSinceEpoch() - 60);
        b.store.setValue(harbor, "commands", QJsonArray{"./scripts/import-photos.sh", "docker compose up -d --build"});
        b.store.setValue(harbor, "notes", "Check the thumbnail worker after the next rebuild");
        b.store.setValue(harbor, "desk", QJsonObject{{"workspace", 3}});
        auto commit = [](const char *subject, int minutes) { return git::Commit{oid(minutes), subject, "Demo", minutesAgo(minutes)}; };
        b.m_commits[harbor] = {commit("Import photos in batches, so a big folder does not block", 24), commit("README: show the icon first", 26),
                               commit("Describe how thumbnails are made", 4300), commit("Limit the number of thumbnail workers", 4420)};
        b.m_commits[recipes] = {commit("Keep the shopping list when offline", 95), commit("Sort ingredients by aisle", 1700)};
        auto thread = [](const QString &path, const char *title, int minutes, const char *status) {
            return AiThread{oid(minutes), title, "https://app.t3.codes/", path, status, "", minutesAgo(minutes)};
        };
        b.m_threads[harbor] = {thread(harbor, "Move the import to a background job", 60, "working"), thread(harbor, "Limit thumbnail memory", 4400, ""),
                               thread(harbor, "Search photos by place", 5900, ""), thread(harbor, "People page filters", 9100, "")};
        b.m_threads[recipes] = {thread(recipes, "Offline shopping list", 130, "waiting"), thread(recipes, "Scale recipes for guests", 3100, "")};
    }
    b.m_scanned = true;
    b.rebuild();
    b.rebuildThreads();
    emit b.accountChanged();
}

void Backend::demoLogs(const QString &path) {
    m_logs.clear();
    if (!path.endsWith("/harbor")) {
        m_logs.append({{"09:12:03", "recipe-box", "VITE ready in 412 ms", 0}, {"09:12:03", "recipe-box", "Local: http://localhost:5173/", 0},
                       {"09:14:40", "recipe-box", "hmr update /src/lib/ShoppingList.svelte", 0}});
        return;
    }
    QList<LogModel::Line> lines{{"21:41:02", "api", "Application startup complete", 0},
                                {"21:41:05", "web", "GET /library 200", 0},
                                {"21:41:06", "database", "database system is ready to accept connections", 0}};
    for (const char *second : {"07", "14", "21"}) {
        const QString at = QString("21:41:%1").arg(second);
        lines << LogModel::Line{at, "thumbnails", "Starting worker, 2 at a time", 0}
              << LogModel::Line{at, "thumbnails", "Connecting to redis://cache:6379/0", 0}
              << LogModel::Line{at, "thumbnails", "ImportError: the queue needs redis 6.1.0 or newer, found 5.0.8", 2}
              << LogModel::Line{at, "thumbnails", "Worker exited with code 1", 0};
    }
    m_logs.append(lines);
}

void Backend::demoReview(const QString &path) {
    m_review = {{"path", path}, {"name", nameOf(*local(path))}, {"branch", "main"}, {"loading", false}, {"canPush", true}, {"message", ""}, {"suggestion", ""},
                {"check", "clean"}, {"problems", QVariantList()}, {"selected", 3},
                {"files", QVariantList{QVariantMap{{"path", "api/requirements.txt"}, {"kind", "changed"}, {"on", true}},
                                       QVariantMap{{"path", "docs/thumbnails.md"}, {"kind", "changed"}, {"on", true}},
                                       QVariantMap{{"path", "docs/upgrade-notes.md"}, {"kind", "new"}, {"on", true}}}}};
    demoDiff("api/requirements.txt");
}

void Backend::demoDiff(const QString &file) {
    m_review["file"] = file;
    m_review["diff"] = file.endsWith("requirements.txt") ? "  fastapi==0.115.0\n- redis==5.0.8\n+ redis>=6.1.0,<7.0.0\n  pillow==11.0.0\n  sqlalchemy==2.0.36"
                       : file.endsWith("notes.md") ? "+ # Upgrade notes\n+\n+ Redis 6.1 or newer is needed from now on."
                       : "- Thumbnails are made by one worker.\n+ Thumbnails are made by two workers.";
    emit reviewChanged();
}

void Backend::demoRemoval() {
    auto row = [](const char *id, const QString &title, const QString &detail, int level) { return QVariantMap{{"id", id}, {"title", title}, {"detail", detail}, {"level", level}}; };
    m_removal["state"] = "ready";
    if (!m_removal["path"].toString().isEmpty())
        m_removal["findings"] = QVariantList{row("uncommitted", "2 uncommitted changes", "They are only in this folder.", 1),
                                             row("ignored", "1 file with settings that git ignores", ".env", 1),
                                             row("service", "It is running now", "Vibe stops it first.", 1)};
    emit removalChanged();
}

void Backend::demoMove() {
    auto row = [](const char *id, const QString &title, const QString &detail, int level) { return QVariantMap{{"id", id}, {"title", title}, {"detail", detail}, {"level", level}}; };
    m_move["state"] = "ready";
    m_move["findings"] = QVariantList{row("git", "2 uncommitted changes and 3 local branches", "Moved exactly as they are", 0),
                                      row("containers", "No Docker containers use this folder", "", 0),
                                      row("t3", "T3 Code project with 5 threads", "T3 Code remembers the old path. The link below keeps it working.", 1),
                                      row("paths", "2 files mention the old path", "install.sh, zsh/aliases.zsh", 1)};
    emit moveChanged();
}
