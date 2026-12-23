#pragma once

#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <functional>

// Talks to systemd: the user's own manager for projects Vibe starts, and the
// computer's for Docker and installed services. Changes arrive as D-Bus
// signals, so nothing here polls.
class Systemd : public QObject {
    Q_OBJECT
public:
    struct Unit {
        QString name;
        bool user = false, exists = false;
        QString active, sub, result, enabled; // running/exited, success/exit-code, enabled/disabled/static
        qint64 since = 0;       // seconds since 1970
        qint64 memory = -1;     // bytes
        qint64 cpuNs = -1;
        int pid = 0, exitCode = 0, restarts = 0;
        QString controlGroup;
        bool running() const { return active == "active" || active == "reloading" || active == "activating"; }
        bool failed() const { return active == "failed"; }
    };

    explicit Systemd(QObject *parent = nullptr);
    bool available(bool user) const { return user ? m_user : m_system; }

    // Starts listening. Without it (the command line) only show() is used.
    void watch();
    void show(const QStringList &names, bool user, std::function<void(const QList<Unit> &)> done);
    static QList<Unit> parseShow(const QByteArray &text, bool user);
    static QString nameFromPath(const QString &objectPath);

signals:
    void unitChanged(const QString &name, bool user);

private slots:
    void userProperties(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message);
    void systemProperties(const QString &interface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &message);

private:
    bool m_user = false, m_system = false;
};
