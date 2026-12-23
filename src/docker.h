#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include "proc.h"
#include "systemd.h"

struct Container {
    QString id, name, service, project, workingDir, image, state, health;
    QStringList ports; // on this computer
    QDateTime started;
    int exitCode = 0, restarts = 0;
    QStringList mounts; // folders of this computer it uses
    double cpu = -1;
    qint64 memory = -1;
    bool running() const { return state == "running" || state == "restarting" || state == "paused"; }
};

// Docker, or Podman where there is no Docker. Its `events` stream says when
// something changed; nothing is asked on a timer except the live numbers while
// a page shows them. There is no way to remove a volume from here.
class Docker : public QObject {
    Q_OBJECT
public:
    explicit Docker(Systemd *systemd, QObject *parent = nullptr);

    QString engine;       // docker, podman or empty
    bool daemonUp = false;
    bool startsWithComputer = false;
    bool canControl = false; // the daemon is a service Vibe can start and stop
    bool busy = false;
    bool known = false;
    QString error;
    QList<Container> containers;

    bool compose() const { return !m_compose.isEmpty(); }
    void check(bool listen = true);
    void setDaemon(bool on);
    void refresh();
    // Live CPU and memory, only while a page that shows them is open.
    void setLive(bool live);

    // up, stop, restart, rebuild. Never `down -v`.
    void composeAction(const QString &action, const QString &folder, const QString &file,
                       std::function<void(const proc::Result &)> done = {});
    void containerAction(const QString &action, const QString &id, std::function<void(const proc::Result &)> done = {});
    QStringList composeCommand() const { return m_compose; }

    static QList<Container> parseInspect(const QByteArray &json);
    static qint64 parseSize(const QString &text);
    static QStringList composeArguments(const QString &action);

signals:
    void changed();
    void failed(const QString &message);

private:
    void listen();
    void sample();
    Systemd *m_systemd;
    QStringList m_compose; // docker compose, docker-compose or podman compose
    QPointer<proc::Job> m_events, m_stats;
    QTimer m_debounce;
    bool m_live = false, m_listen = false, m_refreshing = false, m_again = false;
    QByteArray m_statsBuffer;
};
