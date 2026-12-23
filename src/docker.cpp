#include "docker.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

Docker::Docker(Systemd *systemd, QObject *parent) : QObject(parent), m_systemd(systemd) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(250);
    connect(&m_debounce, &QTimer::timeout, this, &Docker::refresh);
    connect(systemd, &Systemd::unitChanged, this, [this](const QString &name, bool user) {
        if (name == "docker.service" && !user)
            check(m_listen);
    });
}

void Docker::check(bool listen) {
    m_listen = listen;
    engine = !proc::find("docker").isEmpty() ? "docker" : !proc::find("podman").isEmpty() ? "podman" : QString();
    if (engine.isEmpty()) {
        known = true;
        daemonUp = false;
        emit changed();
        return;
    }
    if (m_compose.isEmpty()) {
        const QString own = engine == "docker" ? "docker-compose" : "podman-compose";
        for (const char *folder : {"/usr/lib/docker/cli-plugins", "/usr/libexec/docker/cli-plugins", "/usr/local/lib/docker/cli-plugins",
                                      "/usr/share/libexec/docker/cli-plugins"})
            if (QFileInfo::exists(QString(folder) + "/docker-compose"))
                m_compose = QStringList{engine, "compose"};
        if (QFileInfo::exists(qEnvironmentVariable("HOME") + "/.docker/cli-plugins/docker-compose"))
            m_compose = QStringList{engine, "compose"};
        if (m_compose.isEmpty() && !proc::find(own).isEmpty())
            m_compose = QStringList{own};
    }
    auto settle = [this](bool up) {
        const bool before = daemonUp;
        daemonUp = up;
        known = true;
        busy = false;
        if (!up) {
            containers.clear();
            if (m_events)
                m_events->cancel();
            emit changed();
            return;
        }
        if (!before || !m_events)
            this->listen();
        refresh();
    };
    // Asking a stopped Docker anything can start it through its socket, so its
    // service is looked at first.
    if (engine == "docker" && m_systemd->available(false)) {
        m_systemd->show({"docker.service"}, false, [this, settle](const QList<Systemd::Unit> &units) {
            const bool service = !units.isEmpty() && units.first().exists;
            canControl = service;
            startsWithComputer = service && units.first().enabled == "enabled";
            if (service && !units.first().running()) {
                error = units.first().failed() ? tr("Docker stopped with an error") : QString();
                settle(false);
                return;
            }
            error.clear();
            proc::start(this, {"docker", {"version", "--format", "{{.Server.Version}}"}, {}, {}, 15000, {}}, [this, settle](const proc::Result &r) {
                if (!r.ok() && r.err.contains("permission denied"))
                    error = tr("You are not allowed to use Docker. Add yourself to the docker group, then sign in again.");
                settle(r.ok());
            });
        });
        return;
    }
    canControl = engine == "docker" && !proc::find("rc-service").isEmpty() && !proc::find("pkexec").isEmpty();
    proc::start(this, {engine, {engine == "docker" ? "version" : "info", "--format", "{{.}}"}, {}, {}, 15000, {}},
                [settle](const proc::Result &r) { settle(r.ok()); });
}

void Docker::setDaemon(bool on) {
    busy = true;
    error.clear();
    emit changed();
    // systemctl asks for the password through the desktop's polkit window.
    proc::Spec spec = m_systemd->available(false)
        ? proc::Spec{"systemctl", on ? QStringList{"start", "docker.service"} : QStringList{"stop", "docker.service", "docker.socket"}, {}, {}, 180000, {}}
        : proc::Spec{"pkexec", {"rc-service", "docker", on ? "start" : "stop"}, {}, {}, 180000, {}};
    proc::start(this, spec, [this, on](const proc::Result &r) {
        busy = false;
        if (!r.ok()) {
            const bool refused = r.err.contains("dismissed") || r.err.contains("authorized") || r.err.contains("authentication") || r.err.contains("Access denied");
            emit failed(refused ? tr("Docker was left as it is: permission was not given.")
                        : on ? tr("Docker could not start. See `systemctl status docker` for the reason.") : tr("Docker could not be stopped."));
        }
        check(m_listen);
    });
}

void Docker::listen() {
    if (!m_listen || m_events)
        return;
    auto *job = new proc::Job({engine, {"events", "--filter", "type=container", "--format", "{{.Action}}"}, {}, {}, 0, {}}, this);
    job->collect = false;
    m_events = job;
    connect(job, &proc::Job::output, this, [this](const QByteArray &lines) {
        // Health checks run inside containers every few seconds; they change nothing here.
        for (const QByteArray &line : lines.split('\n'))
            if (!line.isEmpty() && !line.startsWith("exec_") && !line.startsWith("top") && !m_debounce.isActive())
                m_debounce.start();
    });
    connect(job, &proc::Job::done, this, [this] { m_events = nullptr; });
    job->start();
}

QList<Container> Docker::parseInspect(const QByteArray &json) {
    QList<Container> found;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        const QJsonObject o = value.toObject(), state = o["State"].toObject(), config = o["Config"].toObject();
        const QJsonObject labels = config["Labels"].toObject();
        Container c;
        c.id = o["Id"].toString();
        c.name = o["Name"].toString();
        if (c.name.startsWith('/'))
            c.name.remove(0, 1);
        c.image = config["Image"].toString().isEmpty() ? o["ImageName"].toString() : config["Image"].toString();
        c.project = labels["com.docker.compose.project"].toString(labels["io.podman.compose.project"].toString());
        c.service = labels["com.docker.compose.service"].toString(c.name);
        c.workingDir = labels["com.docker.compose.project.working_dir"].toString();
        c.state = state["Status"].toString();
        c.health = state["Health"].toObject()["Status"].toString();
        if (c.health == "none")
            c.health.clear();
        c.exitCode = state["ExitCode"].toInt();
        c.restarts = o["RestartCount"].toInt();
        c.started = QDateTime::fromString(state["StartedAt"].toString(), Qt::ISODateWithMs);
        const QJsonObject ports = o["NetworkSettings"].toObject()["Ports"].toObject();
        for (auto it = ports.begin(); it != ports.end(); ++it)
            for (const QJsonValue &binding : it.value().toArray())
                if (const QString port = binding["HostPort"].toString(); !port.isEmpty() && !c.ports.contains(port))
                    c.ports << port;
        for (const QJsonValue &mount : o["Mounts"].toArray())
            if (mount["Type"].toString() == "bind")
                c.mounts << mount["Source"].toString();
        found << c;
    }
    std::sort(found.begin(), found.end(), [](const Container &a, const Container &b) {
        return a.project == b.project ? a.service < b.service : a.project < b.project;
    });
    return found;
}

void Docker::refresh() {
    if (!daemonUp) {
        emit changed();
        return;
    }
    if (m_refreshing) {
        m_again = true;
        return;
    }
    m_refreshing = true;
    auto finish = [this](const QList<Container> &list) {
        QHash<QString, Container> before;
        for (const Container &c : containers)
            before.insert(c.id, c);
        containers = list;
        for (Container &c : containers)
            if (before.contains(c.id) && c.running()) {
                c.cpu = before[c.id].cpu;
                c.memory = before[c.id].memory;
            }
        m_refreshing = false;
        emit changed();
        if (m_again) {
            m_again = false;
            refresh();
        }
    };
    proc::start(this, {engine, {"ps", "-aq", "--no-trunc"}, {}, {}, 20000, {}}, [this, finish](const proc::Result &r) {
        const QStringList ids = r.text().split('\n', Qt::SkipEmptyParts);
        if (!r.ok() || ids.isEmpty()) {
            finish({});
            return;
        }
        proc::start(this, {engine, QStringList{"container", "inspect"} + ids, {}, {}, 20000, {}},
                    [finish](const proc::Result &r) { finish(parseInspect(r.out)); });
    });
}

qint64 Docker::parseSize(const QString &text) {
    static const QRegularExpression pattern("^\\s*([0-9.]+)\\s*([kKMGT]?i?B)");
    const auto m = pattern.match(text);
    if (!m.hasMatch())
        return -1;
    const QString unit = m.captured(2);
    const double base = unit.contains('i') ? 1024 : 1000;
    const int power = unit.startsWith('k', Qt::CaseInsensitive) ? 1 : unit.startsWith('M') ? 2 : unit.startsWith('G') ? 3 : unit.startsWith('T') ? 4 : 0;
    return qint64(m.captured(1).toDouble() * std::pow(base, power));
}

void Docker::setLive(bool live) {
    if (live == m_live)
        return;
    m_live = live;
    if (live)
        sample();
    else if (m_stats)
        m_stats->cancel();
}

void Docker::sample() {
    if (!m_live || m_stats)
        return;
    const bool any = std::any_of(containers.begin(), containers.end(), [](const Container &c) { return c.state == "running"; });
    if (!daemonUp || !any) {
        QTimer::singleShot(3000, this, &Docker::sample);
        return;
    }
    // One reading takes Docker about two seconds, which paces this by itself.
    m_stats = proc::start(this, {engine, {"stats", "--no-stream", "--no-trunc", "--format", "{{.ID}}|{{.CPUPerc}}|{{.MemUsage}}"}, {}, {}, 20000, {}},
                          [this](const proc::Result &r) {
        m_stats = nullptr;
        if (!m_live)
            return;
        for (const QString &line : r.text().split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = line.split('|');
            for (Container &c : containers)
                if (f.size() == 3 && c.id.startsWith(f[0])) {
                    c.cpu = f[1].chopped(1).toDouble();
                    c.memory = parseSize(f[2]);
                }
        }
        emit changed();
        QTimer::singleShot(1500, this, &Docker::sample);
    });
}

QStringList Docker::composeArguments(const QString &action) {
    if (action == "start")
        return {"up", "-d"};
    if (action == "rebuild")
        return {"up", "-d", "--build"};
    if (action == "stop")
        return {"stop"};
    if (action == "restart")
        return {"restart"};
    return {};
}

void Docker::composeAction(const QString &action, const QString &folder, const QString &file, std::function<void(const proc::Result &)> done) {
    const QStringList arguments = composeArguments(action);
    if (m_compose.isEmpty() || arguments.isEmpty()) {
        emit failed(tr("Docker Compose is not installed."));
        if (done)
            done({});
        return;
    }
    QStringList args = m_compose.mid(1);
    if (!file.isEmpty())
        args << "-f" << file;
    args << arguments;
    // Images may have to be downloaded or built first.
    proc::start(this, {m_compose.first(), args, folder, {}, 0, {}}, [this, done](const proc::Result &r) {
        if (!r.ok())
            emit failed(tr("Docker Compose: %1").arg(r.error()));
        refresh();
        if (done)
            done(r);
    });
}

void Docker::containerAction(const QString &action, const QString &id, std::function<void(const proc::Result &)> done) {
    if (!QStringList{"start", "stop", "restart"}.contains(action))
        return;
    proc::start(this, {engine, {action, id}, {}, {}, 120000, {}}, [this, done](const proc::Result &r) {
        if (!r.ok())
            emit failed(r.error());
        refresh();
        if (done)
            done(r);
    });
}
