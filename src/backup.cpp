#include "backup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "github.h"
#include "proc.h"
#include "redact.h"
#include "util.h"

namespace backup {

namespace {

constexpr qint64 tooLarge = 100LL * 1000 * 1000; // GitHub refuses larger files

QString tr(const char *text) { return QCoreApplication::translate("backup", text); }

proc::Result git(const QString &path, const QStringList &args, const QByteArray &input = {}, int timeout = 120000) {
    // File names are names here, never patterns.
    return proc::run({"git", QStringList{"-C", path, "-c", "core.fsmonitor=false", "-c", "core.quotePath=false"} + args, {}, input, timeout,
                      {{"GIT_LITERAL_PATHSPECS", "1"}, {"GIT_OPTIONAL_LOCKS", "1"}}});
}

QByteArray nulList(const QStringList &files) {
    QByteArray list;
    for (const QString &file : files)
        list += file.toUtf8() + '\0';
    return list;
}

// gitleaks where it is installed: it knows far more kinds of keys. An empty
// result with ran false means it could not do it and ours looks instead.
Check gitleaks(const QByteArray &text, const QString &file) {
    Check check;
    if (proc::find("gitleaks").isEmpty())
        return check;
    QTemporaryDir dir;
    const QString report = dir.filePath("report.json");
    const auto r = proc::run({"gitleaks", {"stdin", "--no-banner", "--redact", "--exit-code", "9", "--report-format", "json", "--report-path", report},
                              dir.path(), text, 120000, {}});
    if (!r.started || (r.code != 0 && r.code != 9))
        return check;
    check.ran = true;
    check.tool = "gitleaks";
    for (const QJsonValue &leak : QJsonDocument::fromJson(util::readFile(report)).array())
        check.problems << Problem{Problem::Secret, file, leak["Description"].toString(), leak["StartLine"].toInt()};
    return check;
}

void lookAtText(const QString &file, const QByteArray &content, Check *check) {
    if (content.left(8000).contains('\0'))
        return; // not text
    const Check external = gitleaks(content, file);
    if (external.ran) {
        check->tool = external.tool;
        check->problems += external.problems;
        return;
    }
    for (const auto &finding : redact::find(QString::fromUtf8(content)))
        check->problems << Problem{Problem::Secret, file, finding.what, finding.line};
}

void lookAtName(const QString &file, qint64 size, Check *check) {
    if (const QString folder = redact::unwantedFolder(file); !folder.isEmpty()) {
        // One line for the folder, not one for each of its thousands of files.
        for (const Problem &problem : check->problems)
            if (problem.kind == Problem::Unwanted && problem.what == folder)
                return;
        check->problems << Problem{Problem::Unwanted, file.left(file.indexOf(folder) + folder.size()), folder, 0};
        return;
    }
    if (redact::secretFile(file))
        check->problems << Problem{Problem::SecretFile, file, {}, 0};
    if (size > tooLarge)
        check->problems << Problem{Problem::TooLarge, file, util::size(size), 0};
}

QString plainError(const proc::Result &r) {
    const QString text = QString::fromUtf8(r.err);
    if (GitHub::looksOffline(text) || text.contains("Could not resolve host", Qt::CaseInsensitive))
        return tr("GitHub can't be reached. Check your internet connection and try again.");
    if (text.contains("non-fast-forward") || text.contains("fetch first"))
        return tr("GitHub has commits that are not on this computer. Pull first, then push again.");
    if (text.contains("Permission denied (publickey)"))
        return tr("GitHub did not accept the SSH key this project uses. The key may be gone from this computer.");
    if (text.contains("Authentication failed") || text.contains("could not read Username"))
        return tr("GitHub did not accept the sign-in. Sign in again.");
    if (text.contains("Please tell me who you are") || text.contains("unable to auto-detect email"))
        return tr("Git does not know your name yet. Set it with: git config --global user.name and user.email");
    if (text.contains("GH013") || text.contains("push protection", Qt::CaseInsensitive))
        return tr("GitHub refused the push because it found a password or key in it.");
    return r.error();
}

} // namespace

Check checkFiles(const QString &path, const QStringList &files) {
    Check check;
    check.tool = "built-in";
    for (const QString &file : files) {
        const QFileInfo info(path + "/" + file);
        if (info.isSymLink() || !info.isFile())
            continue; // deleted, or a link whose target isn't committed
        lookAtName(file, info.size(), &check);
        if (info.size() <= 5 * 1024 * 1024 && redact::unwantedFolder(file).isEmpty())
            lookAtText(file, util::readFile(info.filePath()), &check);
    }
    check.ran = true;
    return check;
}

Check checkPush(const QString &path, const QStringList &branches) {
    Check check;
    check.tool = "built-in";
    QStringList range;
    for (const QString &branch : branches)
        range << "refs/heads/" + branch;
    range << "--not" << "--remotes";

    // Every new file version, by size and name.
    const auto objects = git(path, QStringList{"rev-list", "--objects"} + range);
    if (!objects.ok())
        return check;
    const auto sizes = git(path, {"cat-file", "--batch-check=%(objecttype) %(objectsize) %(rest)"}, objects.out);
    for (const QByteArray &line : sizes.out.split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() >= 3 && f[0] == "blob")
            lookAtName(QString::fromUtf8(line.mid(f[0].size() + f[1].size() + 2)), f[1].toLongLong(), &check);
    }
    // And every line that was ever added, also one deleted again later.
    const auto log = git(path, QStringList{"log", "-p", "--no-ext-diff", "--no-textconv", "--no-color", "--format=", "--unified=0"} + range, {}, 300000);
    if (!log.ok())
        return check;
    QHash<QString, QByteArray> added;
    QStringList order;
    QString file;
    for (const QByteArray &line : log.out.split('\n')) {
        if (line.startsWith("+++ ")) {
            file = QString::fromUtf8(line.mid(line.startsWith("+++ b/") ? 6 : 4));
            if (!added.contains(file))
                order << file;
        } else if (line.startsWith('+')) {
            added[file] += line.mid(1) + '\n';
        }
    }
    for (const QString &name : order)
        if (redact::unwantedFolder(name).isEmpty())
            lookAtText(name, added[name], &check);
    // The line numbers are those of the added lines, which nobody can look up.
    for (Problem &problem : check.problems)
        problem.line = 0;
    check.ran = true;
    return check;
}

Outcome commit(const QString &path, const QStringList &files, const QString &message) {
    if (files.isEmpty())
        return {false, tr("No files are selected.")};
    if (message.trimmed().isEmpty())
        return {false, tr("Write a short message that says what changed.")};
    // New files have to be known to git before `commit --only` takes them.
    // Nothing is added when this fails, and nothing else is ever touched.
    QStringList present;
    for (const QString &file : files)
        if (const QFileInfo info(path + "/" + file); info.exists() || info.isSymLink())
            present << file;
    if (!present.isEmpty()) {
        const auto add = git(path, {"add", "--intent-to-add", "--pathspec-from-file=-", "--pathspec-file-nul"}, nulList(present));
        if (!add.ok())
            return {false, plainError(add)};
    }
    QTemporaryDir dir;
    const QString text = dir.filePath("message");
    if (!util::writeFile(text, message.trimmed().toUtf8() + "\n"))
        return {false, tr("There is no space for a temporary file.")};
    const auto r = git(path, {"commit", "--only", "--file", text, "--pathspec-from-file=-", "--pathspec-file-nul"}, nulList(files), 600000);
    return {r.ok(), r.ok() ? QString() : plainError(r)};
}

QString pushRemote(const QString &path, const QString &branch, const QString &login) {
    const auto at = git::locate(path);
    if (!at)
        return {};
    const QList<git::Remote> remotes = git::remotes(at->commonDir);
    auto mine = [&](const git::Remote &remote) {
        const auto url = RemoteUrl::parse(remote.url);
        return url && url->github() && !login.isEmpty() && url->owner.compare(login, Qt::CaseInsensitive) == 0;
    };
    const QString own = git(path, {"for-each-ref", "--format=%(push:remotename)", "refs/heads/" + branch}).text();
    // `origin` is someone else's project in a fork's clone. Their repository
    // would refuse the push, so the user's own remote wins.
    for (const git::Remote &remote : remotes)
        if (remote.name == own && mine(remote))
            return own;
    for (const git::Remote &remote : remotes)
        if (mine(remote))
            return remote.name;
    if (!own.isEmpty())
        return own;
    for (const git::Remote &remote : remotes)
        if (remote.name == "origin")
            return remote.name;
    return remotes.isEmpty() ? QString() : remotes.first().name;
}

Outcome push(const QString &path, const QStringList &branches, const QString &login) {
    QMap<QString, QStringList> byRemote;
    for (const QString &branch : branches) {
        const QString remote = pushRemote(path, branch, login);
        if (remote.isEmpty())
            return {false, tr("This project has no GitHub repository yet.")};
        byRemote[remote] << "refs/heads/" + branch + ":refs/heads/" + branch;
    }
    for (auto it = byRemote.cbegin(); it != byRemote.cend(); ++it) {
        // --atomic: either every branch arrives or none does.
        const auto r = git(path, git::credentialArgs() + QStringList{"push", "--porcelain", "--set-upstream", "--atomic", "--", it.key()} + it.value(), {}, 1800000);
        if (!r.ok())
            return {false, plainError(r)};
    }
    return {true, {}};
}

Outcome pull(const QString &path) {
    const auto r = git(path, git::credentialArgs() + QStringList{"pull", "--ff-only"}, {}, 900000);
    if (r.ok())
        return {true, {}};
    const QString text = QString::fromUtf8(r.err);
    if (text.contains("Not possible to fast-forward") || text.contains("diverging") || text.contains("divergent"))
        return {false, tr("This branch and GitHub both have new commits. Join them yourself in a terminal: Vibe never merges for you.")};
    if (text.contains("would be overwritten"))
        return {false, tr("Your uncommitted changes touch the same files. Commit them first, then pull.")};
    return {false, plainError(r)};
}

Outcome init(const QString &path) {
    const auto r = git(path, {"init", "--initial-branch=main"});
    return {r.ok(), r.ok() ? QString() : plainError(r)};
}

Outcome createRepo(const QString &path, const QString &name, bool isPrivate) {
    if (!git::locate(path))
        if (const Outcome made = init(path); !made.ok)
            return made;
    // Only an empty remote and a push of the current branch: files that aren't
    // committed stay on this computer.
    const bool committed = git(path, {"rev-parse", "--verify", "-q", "HEAD"}).ok();
    QStringList args{"repo", "create", name, isPrivate ? "--private" : "--public", "--source", path};
    const auto at = git::locate(path);
    bool origin = false;
    for (const git::Remote &remote : git::remotes(at->commonDir))
        origin |= remote.name == "origin";
    const QString remote = origin ? "github" : "origin";
    args << "--remote" << remote;
    const auto r = proc::run({"gh", args, path, {}, 120000, {}});
    if (!r.ok())
        return {false, r.err.contains("already exists") ? tr("You already have a repository with this name on GitHub.") : plainError(r)};
    if (!committed)
        return {true, {}};
    const QString branch = git::headBranch(at->gitDir);
    const auto pushed = git(path, git::credentialArgs() + QStringList{"push", "--set-upstream", "--", remote, "refs/heads/" + branch + ":refs/heads/" + branch}, {}, 1800000);
    return {pushed.ok(), pushed.ok() ? QString() : tr("The repository was made, but the push failed: %1").arg(plainError(pushed))};
}

QString gitignoreFor(const QString &type) {
    const QString common = "# Passwords and keys stay on this computer\n.env\n.env.*\n!.env.example\n*.pem\n*.key\n\n# Editors and systems\n.idea/\n.vscode/\n*.swp\n.DS_Store\n";
    if (type == "web")
        return common + "\n# Node\nnode_modules/\ndist/\nbuild/\n*.log\n";
    if (type == "python")
        return common + "\n# Python\n__pycache__/\n*.pyc\nvenv/\n.venv/\ndist/\n*.egg-info/\n.pytest_cache/\n";
    if (type == "firmware")
        return common + "\n# Firmware\n.pio/\nbuild/\nmanaged_components/\nsdkconfig.old\n";
    if (type == "board")
        return common + "\n# KiCad\n*-backups/\n*.kicad_prl\nfp-info-cache\n_autosave-*\n";
    if (type == "desktop")
        return common + "\n# Builds\nbuild/\nbuild-*/\n*.o\n*.user\n";
    return common;
}

Outcome create(const NewProject &project) {
    const QString path = project.folder + "/" + project.name;
    if (!util::validFolderName(project.name))
        return {false, tr("This name can't be used for a folder.")};
    if (QFileInfo::exists(path) || QFileInfo(path).isSymLink())
        return {false, tr("%1 already exists. Choose another name.").arg(util::tilde(path))};
    if (!QDir().mkpath(project.folder) || !QDir(project.folder).mkdir(project.name))
        return {false, tr("The folder %1 could not be made.").arg(util::tilde(path))};
    const QString about = project.description.trimmed();
    if (!util::writeFile(path + "/README.md", ("# " + project.name + "\n" + (about.isEmpty() ? QString() : "\n" + about + "\n")).toUtf8())
        || !util::writeFile(path + "/.gitignore", gitignoreFor(project.type).toUtf8()))
        return {false, tr("The files in %1 could not be written.").arg(util::tilde(path))};
    if (const Outcome made = init(path); !made.ok)
        return made;
    if (const Outcome first = commit(path, {"README.md", ".gitignore"}, "First commit"); !first.ok)
        return {false, tr("The project is there, but the first commit failed: %1").arg(first.error)};
    if (project.github)
        if (const Outcome repo = createRepo(path, project.name); !repo.ok)
            return {false, tr("The project is there, but not on GitHub yet: %1").arg(repo.error)};
    return {true, {}};
}

} // namespace backup
