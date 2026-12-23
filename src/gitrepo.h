#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

#include "remoteurl.h"

// What Vibe knows about a git repository on this computer. Finding one and its
// remotes only reads files; its state comes from git itself, on a worker thread.
namespace git {

struct Remote {
    QString name;
    QString url; // may hold a password: parse it, never show it
};

struct Location {
    enum Kind { Clone, Worktree, Submodule, Bare };
    QString path;      // the folder a person works in
    QString gitDir;    // its own .git
    QString commonDir; // where config and branches are: the main clone's for a worktree
    Kind kind = Clone;
};

// A folder's repository, following `.git` files of worktrees and submodules.
std::optional<Location> locate(const QString &folder);
QList<Remote> remotes(const QString &commonDir);
QString headBranch(const QString &gitDir); // empty when detached

struct Branch {
    QString name, oid, upstream; // upstream as origin/main, empty when it has none
    QString remote;              // where it pushes to
    QString subject;
    QDateTime committed;
    int ahead = 0, behind = 0;   // against upstream, as last fetched
    int unpushed = 0;            // commits no remote has
    bool gone = false;           // its upstream was deleted
};

struct Commit {
    QString oid, subject, author;
    QDateTime when;
};

struct State {
    bool valid = false;
    QString error;
    QString branch;      // empty when detached
    QString head;        // the commit checked out, empty in a new repository
    int uncommitted = 0; // changed, staged and new files
    int stashes = 0;
    QList<Branch> branches;
    QStringList remoteBranches; // origin/main, ...

    QList<Branch> unpushedBranches() const;
    const Branch *current() const;
    int unpushedCommits() const;
    QDateTime lastCommit() const;
};

State inspect(const QString &path);
QList<Commit> log(const QString &path, int count);

struct Change {
    QString path, oldPath;
    enum Kind { Changed, New, Deleted, Renamed, Conflict } kind = Changed;
};
QList<Change> changes(const QString &path);
// One file's changes against the last commit, shortened when very long.
QString diff(const QString &path, const Change &change);

// Arguments that let git ask gh for the sign-in, only for github.com.
QStringList credentialArgs();

} // namespace git
