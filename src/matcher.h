#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include "github.h"
#include "scanner.h"

// Pairs the repositories on GitHub with the clones on this computer.
namespace matcher {

struct Result {
    // Repository key -> its clones, the best one first: in the Vibe folder,
    // then full clones, then worktrees and submodules.
    QHash<QString, QList<int>> clones;
    // Clones that belong to none of the repositories.
    QList<int> others;
    // owner/name on GitHub that some clone points to but the list doesn't
    // have: maybe a repository that was renamed since.
    QStringList unknown;
};

Result match(const QList<Repo> &repos, const QList<scanner::Found> &found, const QString &vibeFolder,
             const QHash<QString, QString> &renames = {}, const QString &sshConfig = {});

} // namespace matcher
