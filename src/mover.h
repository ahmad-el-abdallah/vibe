#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

#include "docker.h"

// Moves a project folder to another place. Nothing is ever overwritten, and a
// copy to another disk is compared with the original before that is removed.
// It all blocks, so it runs on a worker thread.
namespace mover {

struct Finding {
    enum Level { Good, Warning, Blocking } level;
    QString id;     // git, processes, containers, units, venv, t3, paths, worktrees
    QString title, detail;
};

struct Situation {
    QList<Container> containers;
    bool dockerKnown = false; // false: Docker is off, so its containers can't be asked
    bool dockerInstalled = false;
};

struct Process { qint64 pid; QString name; };
// Processes with this folder as their own, or a program or file of it open.
QList<Process> processesIn(const QString &folder);
QStringList containersUsing(const QString &folder, const Situation &situation, bool running);
// Services on this computer whose files name this folder.
QStringList unitsNaming(const QString &folder);
// Renames without ever replacing what is at the new name, even if it appears
// in the last moment. 0, or the error number.
int renameNew(const QString &from, const QString &to);

QList<Finding> check(const QString &from, const QString &to, const Situation &situation, const std::atomic<bool> *cancel = nullptr);

struct Record {
    QString from, to;
    bool link = false;
    qint64 when = 0;
    bool valid() const { return !from.isEmpty(); }
};

struct Outcome {
    bool ok = false;
    QString error;
};

using Progress = std::function<void(const QString &step)>;

// forceCopy lets tests take the way across disks on one disk.
Outcome move(const QString &from, const QString &to, bool leaveLink, const std::atomic<bool> *cancel = nullptr,
             const Progress &progress = {}, bool forceCopy = false);
// The last move that can still be taken back.
Record lastMove();
Outcome undo();

// Whether both folders hold the same files, down to their content.
bool sameTree(const QString &a, const QString &b, QString *difference = nullptr);

} // namespace mover
