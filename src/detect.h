#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// Works out from a project's files what it is and how it is run. It only reads
// files: nothing in a cloned project is trusted enough to run before the user
// has seen the command.
namespace detect {

struct Service {
    QString name, image;
    QStringList ports; // published on this computer
};

struct Run {
    // compose: containers. command: a line for the shell. system, user: a
    // systemd service that is installed. desktop: an app in the menu.
    QString kind;
    QString command; // what is shown, and run for kind "command"
    QString unit;    // for system and user
    QString desktop; // the installed .desktop file, to open the app
    int port = 0;
    bool valid() const { return !kind.isEmpty(); }
};

struct Project {
    QString type;       // "KiCad board"
    QString collection; // apps, boards or tools
    QString composeFile;
    QList<Service> services;
    QList<Run> runs;    // the best guess first
    QString desktop;    // an installed .desktop file of this project
};

Project inspect(const QString &path, const QString &language = {});

// The services of a compose file, without needing Docker to read it.
QList<Service> parseCompose(const QString &yaml);
// The host's port in "8080:80", "127.0.0.1:5432:5432/tcp" or "80".
QString hostPort(const QString &mapping);

} // namespace detect
