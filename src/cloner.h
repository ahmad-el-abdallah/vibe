#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>

#include "proc.h"

// Clones repositories with gh, at most three at a time. A clone is made under
// a hidden name and only then put in its place, so a cancelled one leaves
// nothing behind and an existing folder is never touched.
class Cloner : public QObject {
    Q_OBJECT
public:
    struct Task {
        QString fullName, target;
        enum State { Queued, Running, Failed } state = Queued;
        int percent = 0;
        QString error;
        QString part;
        QPointer<proc::Job> job;
    };
    explicit Cloner(QObject *parent = nullptr) : QObject(parent) {}
    static constexpr int parallel = 3;

    QHash<QString, Task> tasks; // by lowercased full name
    // Empty when it can start, else why not.
    static QString problem(const QString &target);
    static QString freeName(const QString &folder, const QString &name);
    bool add(const QString &fullName, const QString &target);
    void cancel(const QString &fullName);
    void dismiss(const QString &fullName);
    // The whole clone's progress in one line of git's output, or -1.
    static int percent(const QByteArray &line);

signals:
    void changed();
    void finished(const QString &fullName, const QString &target);

private:
    void next();
    QStringList m_order;
};
