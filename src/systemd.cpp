#include "systemd.h"

#include <QDBusPendingCall>
#include <QDBusConnection>
#include <QDateTime>
#include <QFileInfo>

#include "proc.h"

Systemd::Systemd(QObject *parent) : QObject(parent) {
    const bool booted = QFileInfo::exists("/run/systemd/system") && !proc::find("systemctl").isEmpty();
    m_system = booted;
    m_user = booted && QFileInfo::exists(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/systemd/private");
}

void Systemd::watch() {
    const QString service = "org.freedesktop.systemd1", properties = "org.freedesktop.DBus.Properties";
    auto listen = [&](QDBusConnection bus, const char *slot) {
        bus.connect(service, QString(), properties, "PropertiesChanged", this, slot);
        // systemd only sends these signals to someone who asked for them.
        bus.asyncCall(QDBusMessage::createMethodCall(service, "/org/freedesktop/systemd1", service + ".Manager", "Subscribe"));
    };
    if (m_user)
        listen(QDBusConnection::sessionBus(), SLOT(userProperties(QString, QVariantMap, QStringList, QDBusMessage)));
    if (m_system)
        listen(QDBusConnection::systemBus(), SLOT(systemProperties(QString, QVariantMap, QStringList, QDBusMessage)));
}

QString Systemd::nameFromPath(const QString &path) {
    // /org/freedesktop/systemd1/unit/docker_2eservice
    const QByteArray last = path.section('/', -1).toLatin1();
    QByteArray name;
    for (qsizetype i = 0; i < last.size(); ++i) {
        if (last[i] == '_' && i + 2 < last.size()) {
            name += QByteArray::fromHex(last.mid(i + 1, 2));
            i += 2;
        } else {
            name += last[i];
        }
    }
    return QString::fromUtf8(name);
}

void Systemd::userProperties(const QString &interface, const QVariantMap &changed, const QStringList &, const QDBusMessage &message) {
    if (interface == "org.freedesktop.systemd1.Unit" && changed.contains("ActiveState"))
        emit unitChanged(nameFromPath(message.path()), true);
}

void Systemd::systemProperties(const QString &interface, const QVariantMap &changed, const QStringList &, const QDBusMessage &message) {
    if (interface == "org.freedesktop.systemd1.Unit" && changed.contains("ActiveState"))
        emit unitChanged(nameFromPath(message.path()), false);
}

QList<Systemd::Unit> Systemd::parseShow(const QByteArray &text, bool user) {
    QList<Unit> units;
    Unit unit;
    auto number = [](const QByteArray &value) {
        bool ok = false;
        const qulonglong n = value.toULongLong(&ok);
        return ok && n < qulonglong(1) << 62 ? qint64(n) : qint64(-1); // "[not set]" is the largest number
    };
    for (const QByteArray &line : text.split('\n') + QList<QByteArray>{""}) {
        if (line.isEmpty()) {
            if (!unit.name.isEmpty())
                units << unit;
            unit = Unit();
            continue;
        }
        const qsizetype at = line.indexOf('=');
        const QByteArray key = line.left(at), value = line.mid(at + 1);
        const QString string = QString::fromUtf8(value);
        unit.user = user;
        if (key == "Id") unit.name = string;
        else if (key == "LoadState") unit.exists = value == "loaded";
        else if (key == "ActiveState") unit.active = string;
        else if (key == "SubState") unit.sub = string;
        else if (key == "Result") unit.result = string;
        else if (key == "UnitFileState") unit.enabled = string;
        else if (key == "MemoryCurrent") unit.memory = number(value);
        else if (key == "CPUUsageNSec") unit.cpuNs = number(value);
        else if (key == "MainPID") unit.pid = value.toInt();
        else if (key == "ExecMainStatus") unit.exitCode = value.toInt();
        else if (key == "NRestarts") unit.restarts = value.toInt();
        else if (key == "ControlGroup") unit.controlGroup = string;
        else if (key == "ActiveEnterTimestampMonotonic") {
            // Monotonic, because the wall clock one is written in local words.
            const qint64 up = number(value);
            if (up > 0) {
                struct timespec now {};
                ::clock_gettime(CLOCK_MONOTONIC, &now);
                unit.since = QDateTime::currentSecsSinceEpoch() - (now.tv_sec - up / 1000000);
            }
        }
    }
    return units;
}

void Systemd::show(const QStringList &names, bool user, std::function<void(const QList<Unit> &)> done) {
    if (names.isEmpty() || !available(user)) {
        done({});
        return;
    }
    QStringList args = user ? QStringList{"--user"} : QStringList{};
    args << "show" << "--property=Id,LoadState,ActiveState,SubState,Result,UnitFileState,MemoryCurrent,CPUUsageNSec,MainPID,"
                      "ExecMainStatus,NRestarts,ControlGroup,ActiveEnterTimestampMonotonic" << "--" << names;
    proc::start(this, {"systemctl", args, {}, {}, 15000, {}},
                [done = std::move(done), user](const proc::Result &r) { done(parseShow(r.out, user)); });
}
