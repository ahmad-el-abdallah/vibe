#include "cli.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <unistd.h>

#include "backend.h"
#include "util.h"

namespace {

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

int fail(const QString &message) {
    out().flush();
    QTextStream(stderr) << "vibe: " << message << "\n";
    return 1;
}

void print(const QJsonValue &value) {
    out() << (value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject())).toJson();
    out().flush();
}

// gh is asked only when there is nothing remembered, so the commands are fast.
QString signIn(GitHub &gh, bool list) {
    QEventLoop loop;
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);
    QObject::connect(&gh, &GitHub::changed, &loop, [&] {
        if (gh.status == GitHub::Missing || gh.status == GitHub::SignedOut || (gh.status == GitHub::Connected && !gh.refreshing))
            loop.quit();
    });
    gh.check();
    if (gh.status == GitHub::Checking || gh.refreshing)
        loop.exec();
    if (gh.status == GitHub::Missing)
        return "The GitHub CLI (gh) is not installed. Run `vibe` to set it up.";
    if (gh.status == GitHub::SignedOut)
        return "Not signed in to GitHub. Run `vibe` or `gh auth login` to sign in.";
    if (list && gh.repos.isEmpty() && !gh.error.isEmpty())
        return gh.error;
    return {};
}

QByteArray download(QNetworkAccessManager &network, const QUrl &url, QUrl *finalUrl = nullptr) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(60000);
    QNetworkReply *reply = network.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    reply->deleteLater();
    if (finalUrl)
        *finalUrl = reply->url();
    return reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
}

} // namespace

QString Cli::help() {
    return "Vibe: your GitHub repositories and the projects on this computer\n\n"
           "  vibe                    open the window, or show the one already open\n"
           "  vibe open <project>     open the window on a project\n"
           "  vibe list [--json]      repositories and projects, and where they are\n"
           "  vibe clone <repo>       clone a repository into the Vibe folder\n"
           "  vibe start <project>    start a project (--yes accepts a new command)\n"
           "  vibe stop <project>     stop a project\n"
           "  vibe doctor [--json]    check that everything Vibe needs is here\n"
           "  vibe folder [DIR]       show or change where new clones go\n"
           "  vibe --demo             open the window with invented projects\n"
           "  vibe --version\n";
}

bool Cli::handles(const QStringList &args) {
    static const QStringList commands{"list", "clone", "start", "stop", "doctor", "install-gh", "folder", "help", "--help", "-h", "--version", "-v"};
    return args.size() > 1 && commands.contains(args[1]);
}

int Cli::run(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationName("vibe");
    app.setApplicationVersion(VIBE_VERSION);
    QStringList args = app.arguments().mid(1);
    const QString command = args.takeFirst();
    const bool json = args.removeAll("--json") > 0, yes = args.removeAll("--yes") > 0;
    if (command == "--version" || command == "-v") {
        out() << "vibe " << VIBE_VERSION << "\n";
        return 0;
    }
    if (command == "help" || command == "--help" || command == "-h") {
        out() << help();
        return 0;
    }
    if (command == "folder") {
        // The installer keeps the folder in step with what the user chose.
        Store store;
        if (args.size() > 1)
            return fail("folder takes one folder, for example: vibe folder ~/Vibe");
        if (!args.isEmpty()) {
            const QString chosen = QDir::cleanPath(QDir::current().absoluteFilePath(util::expand(args.first())));
            if (!util::inside(chosen, util::home()) || chosen == util::home())
                return fail("Choose a folder inside your home folder.");
            store.setSetting("folder", chosen == util::home() + "/Vibe" ? QJsonValue() : QJsonValue(util::tilde(chosen)));
        }
        out() << store.folder() << "\n";
        return 0;
    }
    const bool takesName = command == "clone" || command == "start" || command == "stop";
    if (args.size() != (takesName ? 1 : 0))
        return fail(takesName ? QString("%1 needs one name, for example: vibe %1 my-project").arg(command) : QString("%1 takes no names").arg(command));
    if (command == "list")
        return list(json);
    if (command == "clone")
        return clone(args.first());
    if (command == "start" || command == "stop")
        return startStop(args.first(), command == "start", yes);
    if (command == "install-gh")
        return installGh();
    return doctor(json);
}

int Cli::list(bool json) {
    Backend b;
    b.github.loadCache();
    // An hour-old list is asked for again; when that fails the old one will do.
    if (b.github.repos.isEmpty() || b.github.checked.secsTo(QDateTime::currentDateTime()) > 3600)
        if (const QString problem = signIn(b.github, true); !problem.isEmpty())
            QTextStream(stderr) << "vibe: " << problem << "\n";
    b.lookOnce();
    QJsonArray rows;
    auto localRow = [&](const Local &l) {
        QJsonArray notes;
        QJsonObject row{{"name", b.nameOf(l)}, {"path", l.path}, {"status", util::inside(l.path, b.store.folder()) ? "vibe" : "elsewhere"},
                        {"git", l.git}, {"branch", l.state.branch}, {"uncommitted", l.state.uncommitted}, {"unpushed", b.unpushedCommits(l)}};
        return row;
    };
    for (const Repo &r : std::as_const(b.github.repos)) {
        if (r.owner.compare(b.github.login, Qt::CaseInsensitive) != 0)
            continue;
        const auto clones = b.clonesOf(r.key());
        QJsonObject row = clones.isEmpty() ? QJsonObject{{"name", r.name}, {"status", "missing"}} : localRow(*clones.first());
        row["name"] = r.name;
        row["github"] = r.fullName;
        row["private"] = r.isPrivate;
        if (clones.size() > 1) {
            QJsonArray more;
            for (qsizetype i = 1; i < clones.size(); ++i)
                more << clones[i]->path;
            row["otherClones"] = more;
        }
        rows << row;
    }
    for (const Local &l : std::as_const(b.locals))
        if (l.repoKey.isEmpty() && b.isProject(l))
            rows << localRow(l);
    if (json) {
        print(rows);
        return 0;
    }
    qsizetype width = 4;
    for (const QJsonValue &row : std::as_const(rows))
        width = qMax(width, qMin<qsizetype>(40, row["name"].toString().size()));
    for (const QJsonValue &row : std::as_const(rows)) {
        QStringList notes;
        if (row["status"] == "elsewhere")
            notes << "already cloned";
        if (row["uncommitted"].toInt())
            notes << QString("%1 uncommitted").arg(row["uncommitted"].toInt());
        if (row["unpushed"].toInt())
            notes << QString("%1 not pushed").arg(row["unpushed"].toInt());
        out() << row["name"].toString().leftJustified(width) << "  "
              << (row["status"] == "missing" ? QString("not cloned") : util::tilde(row["path"].toString()))
              << (notes.isEmpty() ? QString() : "  (" + notes.join(", ") + ")") << "\n";
    }
    return 0;
}

int Cli::clone(const QString &wanted) {
    Backend b;
    b.github.loadCache();
    if (const QString problem = signIn(b.github, !wanted.contains('/')); !problem.isEmpty())
        return fail(problem);
    QString fullName = wanted;
    if (const auto url = RemoteUrl::parse(wanted); url && url->github())
        fullName = url->fullName();
    if (!fullName.contains('/')) {
        for (const Repo &r : std::as_const(b.github.repos))
            if (r.name.compare(wanted, Qt::CaseInsensitive) == 0 && (!fullName.contains('/') || r.owner.compare(b.github.login, Qt::CaseInsensitive) == 0))
                fullName = r.fullName;
        if (!fullName.contains('/'))
            return fail(QString("There is no repository named %1 in your account. Use owner/name for someone else's.").arg(wanted));
    }
    b.lookOnce();
    for (const Repo &r : std::as_const(b.github.repos))
        if (r.fullName.compare(fullName, Qt::CaseInsensitive) == 0)
            if (const Local *l = b.primary(r.key())) {
                out() << "Already cloned at " << util::tilde(l->path) << "\n";
                return 0;
            }
    const QString target = b.store.folder() + "/" + fullName.section('/', 1);
    if (const QString problem = Cloner::problem(target); !problem.isEmpty())
        return fail(problem);
    const bool terminal = ::isatty(STDOUT_FILENO);
    QEventLoop loop;
    int code = 1;
    const QString key = fullName.toLower();
    QObject::connect(&b.cloner, &Cloner::changed, &loop, [&] {
        const auto task = b.cloner.tasks.value(key);
        if (task.fullName.isEmpty())
            return;
        if (task.state == Cloner::Task::Failed) {
            out() << (terminal ? "\n" : "");
            fail(task.error);
            loop.quit();
        } else if (terminal) {
            out() << QString("\rCloning %1 %2%").arg(fullName).arg(task.percent);
            out().flush();
        }
    });
    QObject::connect(&b.cloner, &Cloner::finished, &loop, [&](const QString &, const QString &where) {
        out() << (terminal ? "\r\033[K" : "") << "Cloned into " << util::tilde(where) << "\n";
        code = 0;
        loop.quit();
    });
    if (!b.cloner.add(fullName, target))
        return fail("The clone could not start.");
    loop.exec();
    return code;
}

int Cli::startStop(const QString &name, bool start, bool yes) {
    Backend b;
    b.lookOnce();
    const QString path = b.pathOf(name);
    if (path.isEmpty())
        return fail(QString("There is no project named %1 here. `vibe list` shows them all.").arg(name));
    const Local &l = *b.local(path);
    bool approved = false;
    const Runner::Known known = b.knownRun(l, &approved);
    if (known.kind.isEmpty())
        return fail(QString("Vibe does not know how to run %1 yet. Open it in Vibe and choose a command.").arg(b.nameOf(l)));
    if (start && !approved && !yes) {
        if (!::isatty(STDIN_FILENO))
            return fail(QString("%1 would run: %2\nAdd --yes to allow it.").arg(b.nameOf(l), known.command));
        out() << b.nameOf(l) << " would run this in " << util::tilde(path) << ":\n\n  " << known.command << "\n\nRun it from now on? [y/N] ";
        out().flush();
        if (!QTextStream(stdin).readLine().trimmed().startsWith('y', Qt::CaseInsensitive))
            return fail("Nothing was started.");
    }
    if (start && !approved)
        b.store.setValue(path, "run", QJsonObject{{"kind", known.kind}, {"command", known.command}, {"unit", known.unit}, {"port", known.port}});

    QEventLoop loop;
    if (known.kind == "compose") {
        QObject::connect(&b.docker, &Docker::changed, &loop, [&] { if (b.docker.known) loop.quit(); });
        b.docker.check(false);
        if (!b.docker.known) {
            QTimer::singleShot(10000, &loop, &QEventLoop::quit);
            loop.exec();
        }
        if (!b.docker.daemonUp)
            return fail("Docker is off. Start it with: sudo systemctl start docker");
    }
    QString error;
    bool finished = false;
    auto done = [&](const QString &problem) {
        error = problem;
        finished = true;
        loop.quit();
    };
    b.m_runner.setKnown({known});
    if (start)
        b.m_runner.start(known, done);
    else
        b.m_runner.stop(known, done);
    if (!finished)
        loop.exec();
    if (!error.isEmpty())
        return fail(error);
    out() << b.nameOf(l) << (start ? " started" : " stopped") << "\n";
    return 0;
}

int Cli::doctor(bool json) {
    struct Item { QString id, name, state, detail; }; // ok, warning, failed
    QList<Item> items;
    auto add = [&](const QString &id, const QString &name, const QString &state, const QString &detail) { items << Item{id, name, state, detail}; };
    Store store;
    GitHub gh;
    signIn(gh, false);
    auto version = [](const QString &program, const QStringList &args) {
        return QString::fromUtf8(proc::run({program, args, {}, {}, 8000, {}}).out).section('\n', 0, 0).trimmed();
    };
    add("vibe", "Vibe", "ok", QString("%1, Qt %2").arg(VIBE_VERSION, qVersion()));
    const bool git = !proc::find("git").isEmpty();
    add("git", "Git", git ? "ok" : "failed", git ? version("git", {"--version"}).section(' ', -1) : "not installed");
    add("gh", "GitHub CLI", gh.status == GitHub::Missing ? "failed" : "ok",
        gh.status == GitHub::Missing ? "not installed: " + (GitHub::installCommand().download ? QString("run `vibe install-gh`") : GitHub::installCommand().display) : version("gh", {"--version"}).section(' ', 2, 2));
    add("account", "GitHub account", gh.status == GitHub::Connected ? "ok" : "failed",
        gh.status == GitHub::Connected ? "connected as " + gh.login + (gh.offline ? ", offline now" : "") : "not signed in: open Vibe or run `gh auth login`");
    const QFileInfo folder(store.folder());
    add("folder", "Vibe folder", folder.isDir() && folder.isWritable() ? "ok" : "warning",
        util::tilde(store.folder()) + (folder.isDir() ? folder.isWritable() ? "" : ", can't be written to" : ", made with the first clone"));
    const bool docker = !proc::find("docker").isEmpty(), podman = !proc::find("podman").isEmpty();
    add("containers", "Containers", "ok", docker ? "Docker" : podman ? "Podman" : "neither Docker nor Podman, only needed for projects that use them");
    Systemd systemd;
    add("services", "Services", systemd.available(true) ? "ok" : "warning",
        systemd.available(true) ? "systemd" : "no systemd for this user, so projects can't start with the computer");
    Launcher launcher;
    AiTools ai(&launcher);
    ai.detect();
    QStringList tools;
    for (const auto &tool : std::as_const(ai.tools))
        tools << tool.name;
    add("ai", "AI tools", "ok", tools.isEmpty() ? "none, so the AI buttons are hidden" : tools.join(", "));
    add("terminal", "Terminal", Launcher::hasTerminal() ? "ok" : "warning", Launcher::hasTerminal() ? Launcher::terminalCommand({}, {}).first() : "none found");
    const QString editor = Launcher::editorCommand(store.setting("editor").toString()).first;
    add("editor", "Editor", editor.isEmpty() ? "warning" : "ok", editor.isEmpty() ? "none found, choose one in Settings" : editor);
    const bool onPath = qEnvironmentVariable("PATH").split(':').contains(util::home() + "/.local/bin");
    if (QCoreApplication::applicationDirPath() == util::home() + "/.local/bin")
        add("path", "PATH", onPath ? "ok" : "warning", onPath ? "~/.local/bin is on it" : "~/.local/bin is missing, so `vibe` is only found with its full path");

    bool failed = false;
    if (json) {
        QJsonArray rows;
        for (const Item &item : std::as_const(items)) {
            rows << QJsonObject{{"id", item.id}, {"name", item.name}, {"state", item.state}, {"detail", item.detail}};
            failed |= item.state == "failed";
        }
        print(QJsonObject{{"ok", !failed}, {"checks", rows}});
        return failed;
    }
    for (const Item &item : std::as_const(items)) {
        out() << (item.state == "ok" ? "ok       " : item.state == "warning" ? "look     " : "missing  ") << item.name.leftJustified(16) << item.detail << "\n";
        failed |= item.state == "failed";
    }
    return failed;
}

// For a distribution without a package: GitHub's own release, checked against
// its published checksum, for this user only.
int Cli::installGh() {
    const QString cpu = QSysInfo::currentCpuArchitecture();
    const QString arch = cpu == "x86_64" ? "amd64" : cpu == "arm64" ? "arm64" : cpu.startsWith("arm") ? "armv6" : cpu == "i386" ? "386" : QString();
    if (arch.isEmpty())
        return fail("There is no official GitHub CLI for this processor (" + cpu + ").");
    QNetworkAccessManager network;
    out() << "Finding the newest GitHub CLI\n";
    out().flush();
    QUrl newest;
    download(network, QUrl("https://github.com/cli/cli/releases/latest"), &newest);
    const QString tag = newest.path().section('/', -1);
    if (!tag.startsWith('v') || !newest.path().startsWith("/cli/cli/releases/tag/"))
        return fail("GitHub can't be reached. Check your internet connection and try again.");
    const QString version = tag.mid(1), base = QString("https://github.com/cli/cli/releases/download/%1/").arg(tag);
    const QString file = QString("gh_%1_linux_%2.tar.gz").arg(version, arch);
    out() << "Downloading " << file << "\n";
    out().flush();
    const QByteArray archive = download(network, QUrl(base + file)), sums = download(network, QUrl(base + QString("gh_%1_checksums.txt").arg(version)));
    if (archive.isEmpty() || sums.isEmpty())
        return fail("The download failed. Check your internet connection and try again.");
    const QByteArray sum = QCryptographicHash::hash(archive, QCryptographicHash::Sha256).toHex();
    bool verified = false;
    for (const QByteArray &line : sums.split('\n'))
        verified |= line.simplified() == sum + " " + file.toUtf8();
    if (!verified)
        return fail("The download does not match its checksum, so it was not installed.");
    QTemporaryDir temporary;
    if (!temporary.isValid() || !util::writeFile(temporary.filePath("gh.tar.gz"), archive))
        return fail("There is no room for temporary files.");
    if (const auto r = proc::run({"tar", {"-xzf", "gh.tar.gz", "--no-same-owner"}, temporary.path(), {}, 60000, {}}); !r.ok())
        return fail("The download could not be unpacked: " + r.error());
    const QString from = temporary.path() + "/" + file.chopped(7) + "/bin/gh", bin = util::home() + "/.local/bin", to = bin + "/gh";
    if (QFileInfo::exists(to))
        return fail(util::tilde(to) + " already exists, so it was left as it is.");
    QDir().mkpath(bin);
    if (!QFile::copy(from, to + ".new") || !QFile::setPermissions(to + ".new", QFileDevice::Permissions(0x7755)) || !QFile::rename(to + ".new", to))
        return fail("The program could not be written to " + util::tilde(bin) + ".");
    out() << "GitHub CLI " << version << " is installed in ~/.local/bin. Vibe goes on by itself.\n";
    return 0;
}
