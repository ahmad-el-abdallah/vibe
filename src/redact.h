#pragma once

#include <QString>
#include <QStringList>

// Finds passwords and keys in text: to hide them before a log goes to an AI
// tool, and to stop them before a push.
namespace redact {

struct Finding {
    QString what; // "GitHub token"
    int line = 0; // from 1
};

QString hide(const QString &text);
QList<Finding> find(const QString &text);
// Files that usually hold secrets, whatever is in them: .env, id_rsa, *.pem.
bool secretFile(const QString &path);
// Folders that don't belong in a repository: node_modules, venv, ...
QString unwantedFolder(const QString &path);

} // namespace redact
