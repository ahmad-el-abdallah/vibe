#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <functional>

#include "launcher.h"

struct AiThread {
    QString id, title, link, project, status, model;
    QDateTime updated;
};

// The AI tools that are installed. T3 Code comes first; the others run in a
// terminal inside the project.
class AiTools : public QObject {
    Q_OBJECT
public:
    explicit AiTools(Launcher *launcher, QObject *parent = nullptr) : QObject(parent), m_launcher(launcher) {}

    struct Tool { QString id, name; };
    QList<Tool> tools;
    void detect();
    bool has(const QString &id) const;
    QString name(const QString &id) const;
    // The user's choice if it is installed, else the first one found.
    QString preferred(const QString &chosen) const;

    // Opens the tool in the project, with nothing asked yet.
    bool open(const QString &tool, const QString &path);
    // Starts work on a message. done gets an error, or the new thread's link.
    void ask(const QString &tool, const QString &path, const QString &message, const QString &worktreeBase,
             std::function<void(QString error, QString link)> done);
    void threads(const QString &path, std::function<void(QList<AiThread>)> done);
    static QList<AiThread> parseThreads(const QByteArray &json, const QString &path);
    static QStringList terminalArguments(const QString &tool, const QString &message);

private:
    void startThread(const QString &path, const QString &message, const QString &worktreeBase, bool mayAdd,
                     std::function<void(QString, QString)> done);
    Launcher *m_launcher;
};
