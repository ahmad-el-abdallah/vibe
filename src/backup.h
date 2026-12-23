#pragma once

#include <QString>
#include <QStringList>
#include <atomic>

#include "gitrepo.h"

// Gets work off this computer: commits and pushes, after looking for things
// that must not leave it. Everything here blocks, so it runs on a worker
// thread. Nothing here can force a push, reset, clean or stash.
namespace backup {

struct Problem {
    enum Kind { Secret, SecretFile, TooLarge, Unwanted } kind;
    QString file;
    QString what;
    int line = 0;
};

struct Check {
    bool ran = false; // only then may anything be called clean
    QString tool;     // gitleaks, or built-in
    QList<Problem> problems;
};

// Which of a folder's files a commit would add, checked as they are now.
Check checkFiles(const QString &path, const QStringList &files);
// What a push would send that no remote has yet, through its whole history.
Check checkPush(const QString &path, const QStringList &branches);

struct Outcome {
    bool ok = false;
    QString error;
};

// Commits exactly these files, leaving anything else as it is, also when
// other files are already staged.
Outcome commit(const QString &path, const QStringList &files, const QString &message);
// The remote that belongs to this GitHub account, else the branch's own.
QString pushRemote(const QString &path, const QString &branch, const QString &login);
Outcome push(const QString &path, const QStringList &branches, const QString &login);
// Fast-forward only: it stops instead of merging.
Outcome pull(const QString &path);

// A new GitHub repository for a folder that has none, always private here.
Outcome createRepo(const QString &path, const QString &name, bool isPrivate = true);
// `git init`, for a folder without git.
Outcome init(const QString &path);

struct NewProject {
    QString folder, name, type, description;
    bool github = false;
};
Outcome create(const NewProject &project);
QString gitignoreFor(const QString &type);

} // namespace backup
