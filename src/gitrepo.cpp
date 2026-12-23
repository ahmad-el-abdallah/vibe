#include "gitrepo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "proc.h"
#include "util.h"

namespace git {

namespace {

QString resolve(const QString &base, const QString &path) {
    return QDir::cleanPath(QDir::isAbsolutePath(path) ? path : base + "/" + path);
}

bool looksLikeGitDir(const QString &path) {
    return QFileInfo::exists(path + "/HEAD")
           && (QFileInfo(path + "/objects").isDir() || QFileInfo::exists(path + "/commondir"));
}

QStringList withPath(const QString &path, QStringList args) {
    // A cloned repository can't run its own fsmonitor program through us.
    return QStringList{"-C", path, "-c", "core.fsmonitor=false", "-c", "core.quotePath=false"} + args;
}

proc::Result run(const QString &path, const QStringList &args, int timeout = 60000) {
    return proc::run({"git", withPath(path, args), {}, {}, timeout, {}});
}

// One value of a git config line: quotes, escapes and comments as git reads them.
QString configValue(const QString &raw) {
    QString out;
    bool quoted = false;
    for (qsizetype i = 0; i < raw.size(); ++i) {
        const QChar c = raw[i];
        if (c == '\\' && i + 1 < raw.size()) {
            const QChar next = raw[++i];
            out += next == 'n' ? QChar('\n') : next == 't' ? QChar('\t') : next;
        } else if (c == '"') {
            quoted = !quoted;
        } else if ((c == '#' || c == ';') && !quoted) {
            break;
        } else {
            out += c;
        }
    }
    return out.trimmed();
}

} // namespace

std::optional<Location> locate(const QString &folder) {
    Location at;
    at.path = QDir::cleanPath(folder);
    const QFileInfo dot(at.path + "/.git");
    if (dot.isDir()) {
        at.gitDir = at.commonDir = dot.absoluteFilePath();
        if (!looksLikeGitDir(at.gitDir))
            return std::nullopt;
        return at;
    }
    if (!dot.isFile())
        return std::nullopt;
    // `gitdir: <path>`: a linked worktree, a submodule, or --separate-git-dir.
    const QString text = QString::fromUtf8(util::readFile(dot.absoluteFilePath(), 4096)).trimmed();
    if (!text.startsWith("gitdir:"))
        return std::nullopt;
    at.gitDir = resolve(at.path, text.mid(7).trimmed());
    if (!looksLikeGitDir(at.gitDir))
        return std::nullopt;
    const QString common = QString::fromUtf8(util::readFile(at.gitDir + "/commondir", 4096)).trimmed();
    at.commonDir = common.isEmpty() ? at.gitDir : resolve(at.gitDir, common);
    at.kind = !common.isEmpty() ? Location::Worktree
              : at.gitDir.contains("/modules/") ? Location::Submodule : Location::Clone;
    return at;
}

QList<Remote> remotes(const QString &commonDir) {
    QList<Remote> found;
    QString section;
    const QStringList lines = QString::fromUtf8(util::readFile(commonDir + "/config", 1024 * 1024)).split('\n');
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) {
            section.clear();
            const qsizetype open = line.indexOf('"'), close = line.lastIndexOf('"');
            if (line.startsWith("[remote", Qt::CaseInsensitive) && open > 0 && close > open)
                section = line.mid(open + 1, close - open - 1);
        } else if (!section.isEmpty() && line.section('=', 0, 0).trimmed().compare("url", Qt::CaseInsensitive) == 0) {
            const QString url = configValue(line.section('=', 1));
            if (!url.isEmpty())
                found << Remote{section, url};
        }
    }
    return found;
}

QString headBranch(const QString &gitDir) {
    const QString head = QString::fromUtf8(util::readFile(gitDir + "/HEAD", 4096)).trimmed();
    return head.startsWith("ref: refs/heads/") ? head.mid(16) : QString();
}

QList<Branch> State::unpushedBranches() const {
    QList<Branch> out;
    for (const Branch &b : branches)
        if (b.unpushed > 0)
            out << b;
    return out;
}

const Branch *State::current() const {
    for (const Branch &b : branches)
        if (b.name == branch)
            return &b;
    return nullptr;
}

int State::unpushedCommits() const {
    int count = 0;
    for (const Branch &b : branches)
        count += b.unpushed;
    return count;
}

QDateTime State::lastCommit() const {
    QDateTime last;
    for (const Branch &b : branches)
        if (!last.isValid() || b.committed > last)
            last = b.committed;
    return last;
}

State inspect(const QString &path) {
    State state;
    const auto status = run(path, {"status", "--porcelain=v2", "--branch", "-z", "--untracked-files=normal"});
    if (!status.ok()) {
        state.error = status.error();
        return state;
    }
    const QList<QByteArray> entries = status.out.split('\0');
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const QByteArray &line = entries[i];
        if (line.startsWith("# branch.oid "))
            state.head = line.mid(13) == "(initial)" ? QString() : QString::fromUtf8(line.mid(13));
        else if (line.startsWith("# branch.head "))
            state.branch = line.mid(14) == "(detached)" ? QString() : QString::fromUtf8(line.mid(14));
        else if (line.startsWith("1 ") || line.startsWith("u ") || line.startsWith("? "))
            ++state.uncommitted;
        else if (line.startsWith("2 ")) {
            ++state.uncommitted;
            ++i; // a rename's old name follows as its own entry
        }
    }

    const auto refs = run(path, {"for-each-ref",
        "--format=%(refname)%00%(objectname)%00%(upstream:short)%00%(upstream:track,nobracket)%00%(committerdate:unix)%00"
        "%(contents:subject)%00%(push:remotename)", "refs/heads", "refs/remotes"});
    bool anyRemote = false;
    for (const QByteArray &line : refs.out.split('\n')) {
        const QList<QByteArray> f = line.split('\0');
        if (f.size() < 7)
            continue;
        const QString ref = QString::fromUtf8(f[0]);
        if (ref.startsWith("refs/remotes/")) {
            anyRemote = true;
            if (!ref.endsWith("/HEAD"))
                state.remoteBranches << ref.mid(13);
            continue;
        }
        Branch b;
        b.name = ref.mid(11);
        b.oid = QString::fromUtf8(f[1]);
        b.upstream = QString::fromUtf8(f[2]);
        const QString track = QString::fromUtf8(f[3]);
        b.gone = track == "gone";
        for (const QString &part : track.split(", ")) {
            if (part.startsWith("ahead "))
                b.ahead = part.mid(6).toInt();
            else if (part.startsWith("behind "))
                b.behind = part.mid(7).toInt();
        }
        b.committed = QDateTime::fromSecsSinceEpoch(f[4].toLongLong());
        b.subject = QString::fromUtf8(f[5]);
        b.remote = QString::fromUtf8(f[6]);
        state.branches << b;
    }
    // A commit is safe once any remote has it, whatever branch it is on there.
    for (Branch &b : state.branches) {
        if (!b.upstream.isEmpty() && !b.gone && b.ahead == 0)
            continue;
        QStringList args{"rev-list", "--count", "refs/heads/" + b.name};
        if (anyRemote)
            args << "--not" << "--remotes";
        b.unpushed = run(path, args).text().toInt();
    }
    state.stashes = run(path, {"rev-list", "--walk-reflogs", "--count", "refs/stash", "--"}).text().toInt();
    state.valid = true;
    return state;
}

QList<Commit> log(const QString &path, int count) {
    QList<Commit> commits;
    const auto result = run(path, {"log", "-n", QString::number(count), "--no-show-signature", "--format=%H%x00%s%x00%an%x00%ct", "HEAD", "--"});
    for (const QByteArray &line : result.out.split('\n')) {
        const QList<QByteArray> f = line.split('\0');
        if (f.size() == 4)
            commits << Commit{QString::fromUtf8(f[0]), QString::fromUtf8(f[1]), QString::fromUtf8(f[2]),
                              QDateTime::fromSecsSinceEpoch(f[3].toLongLong())};
    }
    return commits;
}

QList<Change> changes(const QString &path) {
    QList<Change> found;
    // Every new file by name, so each can be looked at and left out.
    const auto status = run(path, {"status", "--porcelain=v2", "-z", "--untracked-files=all"});
    const QList<QByteArray> entries = status.out.split('\0');
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const QByteArray &line = entries[i];
        Change change;
        if (line.startsWith("? ")) {
            change.kind = Change::New;
            change.path = QString::fromUtf8(line.mid(2));
        } else if (line.startsWith("1 ") || line.startsWith("2 ") || line.startsWith("u ")) {
            const int fields = line[0] == '1' ? 8 : line[0] == '2' ? 9 : 10;
            qsizetype at = 0;
            for (int f = 0; f < fields; ++f)
                at = line.indexOf(' ', at) + 1;
            change.path = QString::fromUtf8(line.mid(at));
            const QByteArray xy = line.mid(2, 2);
            change.kind = line[0] == 'u' ? Change::Conflict : line[0] == '2' ? Change::Renamed
                          : xy.contains('D') ? Change::Deleted : xy[0] == 'A' ? Change::New : Change::Changed;
            if (line[0] == '2' && i + 1 < entries.size())
                change.oldPath = QString::fromUtf8(entries[++i]);
        } else {
            continue;
        }
        found << change;
    }
    return found;
}

QString diff(const QString &path, const Change &change) {
    constexpr int limit = 200 * 1024;
    // No external diff or text conversion programs from the repository's config.
    QStringList args{"diff", "--no-ext-diff", "--no-textconv", "--no-color"};
    if (change.kind == Change::New)
        args << "--no-index" << "--" << "/dev/null" << change.path;
    else if (run(path, {"rev-parse", "--verify", "-q", "HEAD"}).ok())
        args << "HEAD" << "--" << change.path;
    else
        args << "--cached" << "--" << change.path;
    QString text = QString::fromUtf8(run(path, args).out.left(limit));
    // Everything before the first @@ repeats the file name.
    if (const qsizetype hunk = text.indexOf("\n@@"); hunk >= 0)
        text = text.mid(hunk + 1);
    return text;
}

QStringList credentialArgs() {
    return {"-c", "credential.https://github.com.helper=", "-c",
            "credential.https://github.com.helper=!gh auth git-credential"};
}

} // namespace git
