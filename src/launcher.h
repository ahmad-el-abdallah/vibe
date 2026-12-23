#pragma once

#include <QRect>
#include <QObject>
#include <QPointer>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>
#include <functional>

#include "proc.h"

// Opens things in the user's own programs: terminal, editor, file manager,
// browser. Fakes replace it in tests.
class Launcher : public QObject {
    Q_OBJECT
public:
    explicit Launcher(QObject *parent = nullptr) : QObject(parent) {}

    // A terminal in a folder, running a program with its arguments.
    virtual bool terminal(const QString &cwd, const QStringList &command = {});
    // The same, for a command line the user wrote or has seen; the terminal
    // stays open at the end so the output can be read.
    virtual bool terminalShell(const QString &cwd, const QString &line);
    virtual bool editor(const QString &path, const QString &chosen = {});
    virtual bool files(const QString &path);
    virtual bool url(const QString &url);
    virtual bool desktopFile(const QString &file);

    static bool hasTerminal() { return !terminalCommand({}, {}).isEmpty(); }
    static QStringList terminalCommand(const QString &cwd, const QStringList &command);
    // {program, needs a terminal}
    static QPair<QString, bool> editorCommand(const QString &chosen);
};

// Places a project's windows on a Hyprland workspace of their own.
class Hyprland : public QObject {
    Q_OBJECT
public:
    explicit Hyprland(QObject *parent = nullptr) : QObject(parent) {}
    static bool available();

    struct Window { QString address, cls; int workspace = 0; QRect rect; };
    void windows(std::function<void(QList<Window>)> done);
    // The workspace that was used before if it is free, else the first empty one.
    static int freeWorkspace(const QList<Window> &windows, int preferred, int current);

    // Goes to the workspace, then runs the steps one after another, each once
    // the window of the one before is open, so every one gets its place.
    void open(int workspace, const QList<std::function<bool()>> &steps, std::function<void(QStringList addresses)> done);
    void focus(int workspace);
    // Brings Vibe's own window to the front when the compositor would not.
    static void focusWindow(const QString &cls);

private:
    static void dispatch(const QString &lua, const QStringList &words, std::function<void()> done = {});
    static void focusWorkspace(int workspace, std::function<void()> done = {});
    void step();
    QPointer<QLocalSocket> m_events;
    QList<std::function<bool()>> m_steps;
    std::function<void(QStringList)> m_done;
    QStringList m_opened;
    QTimer m_timeout;
    bool m_waiting = false;
};
