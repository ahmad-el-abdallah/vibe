#pragma once

#include <QHash>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>

#include "docker.h"
#include "store.h"
#include "systemd.h"

// Starts and stops projects. A project keeps running when Vibe closes: it is a
// service of the user's own systemd, or a process of its own without systemd.
class Runner : public QObject {
    Q_OBJECT
public:
    struct State {
        QString state;  // running, starting, failed or stopped
        QString kind;   // as in detect::Run
        QString unit;
        qint64 since = 0;
        double cpu = -1;
        qint64 memory = -1;
        int port = 0, exitCode = 0, containers = 0;
        bool enabled = false;    // starts with the computer
        bool canEnable = false;
        bool active() const { return state == "running" || state == "starting"; }
    };

    Runner(Store *store, Docker *docker, Systemd *systemd, QObject *parent = nullptr);

    // Which projects to look after, and what is installed for each.
    struct Known { QString path, kind, unit, command, composeFile; int port = 0; };
    void setProjects(const QList<Known> &projects);
    void setKnown(const QList<Known> &projects) { m_projects = projects; } // without asking about them
    State state(const QString &path) const;

    void start(const Known &project, std::function<void(QString error)> done = {});
    void stop(const Known &project, std::function<void(QString error)> done = {});
    void restart(const Known &project, std::function<void(QString error)> done = {});
    void setEnabled(const Known &project, bool enabled, std::function<void(QString error)> done = {});

    // Stops what Vibe itself started for this project and takes its service
    // away again. Other services and containers are left alone.
    void forget(const QString &path, std::function<void(QString error)> done = {});

    void refresh(std::function<void()> done = {});
    void setLive(bool live);
    void setState(const QString &path, const State &state) { m_states.insert(path, state); } // demo mode
    // The arguments that follow this project's log, for LogModel.
    proc::Spec logSpec(const Known &project, int lines) const;

    static QString unitName(const QString &path);
    static QString unitText(const Known &project, const QString &script, const QString &pathVariable);
    static QString logFile(const QString &path);

signals:
    void changed();

private:
    bool ownUnit(const Known &project) const { return project.kind == "command"; }
    void systemctl(const QStringList &args, bool user, std::function<void(QString error)> done);
    QString writeUnit(const Known &project);
    void findPorts();
    void watchPid(const QString &path, qint64 pid);

    Store *m_store;
    Docker *m_docker;
    Systemd *m_systemd;
    QList<Known> m_projects;
    QHash<QString, State> m_states;
    QHash<QString, QPair<qint64, qint64>> m_cpu; // unit -> last reading (ns, at ms)
    bool m_portsWanted = false;
    QHash<QString, QSocketNotifier *> m_pids;    // without systemd
    QTimer m_debounce, m_sample;
};
