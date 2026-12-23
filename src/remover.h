#pragma once

#include <QList>
#include <QString>

#include "mover.h"

// Takes a project off this computer: always into the desktop's trash, never
// for good. It all blocks, so it runs on a worker thread.
namespace remover {

struct Situation {
    mover::Situation docker;
    QString vibeFolder;       // may never go itself, nor a folder around it
    QStringList projects;     // the other projects on this computer
    bool ownService = false;  // Vibe started it, and will stop it
};

// What would be missed. Blocking means: not while this is so.
QList<mover::Finding> check(const QString &path, const Situation &situation);

struct Outcome {
    bool ok = false;
    QString error;
    QString trashed; // where it is now
};
Outcome trash(const QString &path);
// Puts it back, unless something else has its place now.
Outcome restore(const QString &trashed, const QString &path);

// Takes out the remotes that lead to this repository, for a copy that stays
// after GitHub's is gone. Otherwise it would count as safely pushed.
// It may be known there by older names, too.
void disconnect(const QString &path, const QStringList &fullNames);

} // namespace remover
