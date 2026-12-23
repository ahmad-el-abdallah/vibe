#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <atomic>

#include "gitrepo.h"

// Finds the git repositories on this computer by walking folders, without
// running git and without following links.
namespace scanner {

struct Found {
    git::Location location;
    QList<git::Remote> remotes;
    QString branch;
};

// Folders never worth walking into: caches, dependencies, tools' own files.
bool skipped(const QString &name, const QString &path);

QList<Found> scan(const QStringList &roots, const std::atomic<bool> *cancel = nullptr);

} // namespace scanner
