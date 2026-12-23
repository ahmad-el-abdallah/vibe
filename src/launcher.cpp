#include "launcher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRect>
#include <QSet>
#include <QUrl>

#include "util.h"

QStringList Launcher::terminalCommand(const QString &cwd, const QStringList &command) {
    // How each terminal takes a program to run. Terminals that hand the window
    // to a process already running need the folder said as well.
    struct Terminal { const char *program; QStringList before; const char *folder; };
    static const QList<Terminal> known{
        {"xdg-terminal-exec", {}, nullptr},
        {"gnome-terminal", {"--"}, "--working-directory="},
        {"ptyxis", {"--"}, "--working-directory="},
        {"kgx", {"--"}, "--working-directory="},
        {"konsole", {"-e"}, "--workdir="},
        {"xfce4-terminal", {"-x"}, "--working-directory="},
        {"mate-terminal", {"-x"}, "--working-directory="},
        {"tilix", {"-e"}, "--working-directory="},
        {"foot", {}, nullptr},
        {"kitty", {}, nullptr},
        {"alacritty", {"-e"}, nullptr},
        {"ghostty", {"-e"}, nullptr},
        {"wezterm", {"start", "--"}, nullptr},
        {"lxterminal", {"-e"}, "--working-directory="},
        {"x-terminal-emulator", {"-e"}, nullptr},
        {"xterm", {"-e"}, nullptr},
    };
    for (const Terminal &terminal : known) {
        if (proc::find(terminal.program).isEmpty())
            continue;
        QStringList args{terminal.program};
        if (terminal.folder && !cwd.isEmpty()) {
            const QString option = QString(terminal.folder);
            if (QString(terminal.program) == "konsole")
                args << "--workdir" << cwd;
            else
                args << option + cwd;
        }
        if (!command.isEmpty())
            args += terminal.before + command;
        return args;
    }
    return {};
}

bool Launcher::terminal(const QString &cwd, const QStringList &command) {
    QStringList line = terminalCommand(cwd, command);
    if (line.isEmpty())
        return false;
    const QString program = line.takeFirst();
    return proc::launch(program, line, cwd);
}

bool Launcher::terminalShell(const QString &cwd, const QString &line) {
    const QString shell = qEnvironmentVariable("SHELL", "/bin/sh");
    // The line is an argument of its own, so it is run exactly as shown.
    return terminal(cwd, {"/bin/sh", "-c",
        "printf '$ %s\\n' \"$1\"; \"$2\" -c \"$1\"; code=$?; echo; "
        "[ $code -eq 0 ] || printf 'It ended with code %s. ' \"$code\"; printf 'Press Enter to close. '; read -r _",
        "vibe", line, shell});
}

QPair<QString, bool> Launcher::editorCommand(const QString &chosen) {
    static const QSet<QString> inTerminal{"vi", "vim", "nvim", "nano", "micro", "helix", "hx", "emacs-nox", "kak", "joe"};
    auto pair = [](const QString &command) {
        const QString program = command.section(' ', 0, 0);
        return QPair<QString, bool>{command, inTerminal.contains(QFileInfo(program).fileName())};
    };
    if (!chosen.isEmpty() && !proc::find(chosen.section(' ', 0, 0)).isEmpty())
        return pair(chosen);
    // Omarchy's own chooser knows which editor the user picked there.
    if (!proc::find("omarchy-launch-editor").isEmpty())
        return {"omarchy-launch-editor", false};
    for (const char *variable : {"VISUAL", "EDITOR"})
        if (const QString value = qEnvironmentVariable(variable); !value.isEmpty() && !proc::find(value.section(' ', 0, 0)).isEmpty())
            return pair(value);
    for (const char *program : {"code", "codium", "zed", "zeditor", "cursor", "subl", "kate", "gnome-text-editor", "nvim", "vim", "nano"})
        if (!proc::find(program).isEmpty())
            return pair(program);
    return {};
}

bool Launcher::editor(const QString &path, const QString &chosen) {
    const auto [command, inTerminal] = editorCommand(chosen);
    if (command.isEmpty())
        return false;
    QStringList line = QProcess::splitCommand(command) << path;
    if (inTerminal)
        return terminal(path, line);
    const QString program = line.takeFirst();
    return proc::launch(program, line, path);
}

bool Launcher::files(const QString &path) { return url(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)); }

bool Launcher::url(const QString &address) {
    const QString scheme = QUrl(address).scheme();
    if (scheme != "https" && scheme != "http" && scheme != "file")
        return false;
    return proc::launch("xdg-open", {address});
}

bool Launcher::desktopFile(const QString &file) {
    if (!proc::find("gio").isEmpty())
        return proc::launch("gio", {"launch", file});
    return proc::launch("gtk-launch", {QFileInfo(file).completeBaseName()});
}

bool Hyprland::available() {
    return !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") && !proc::find("hyprctl").isEmpty();
}

// Hyprland's newer versions take a Lua expression, the older ones refuse it and
// take words. Asking is surer than guessing from the user's settings.
void Hyprland::dispatch(const QString &lua, const QStringList &words, std::function<void()> done) {
    auto finished = [done = std::move(done)] { if (done) done(); };
    proc::start(qApp, {"hyprctl", {"dispatch", lua}, {}, {}, 3000, {}}, [words, finished](const proc::Result &r) {
        if (r.ok() && r.out.trimmed() == "ok")
            finished();
        else
            proc::start(qApp, {"hyprctl", QStringList{"dispatch"} + words, {}, {}, 3000, {}}, [finished](const proc::Result &) { finished(); });
    });
}

void Hyprland::focusWorkspace(int workspace, std::function<void()> done) {
    dispatch(QString("hl.dsp.focus({workspace=\"%1\"})").arg(workspace), {"workspace", QString::number(workspace)}, std::move(done));
}

void Hyprland::windows(std::function<void(QList<Window>)> done) {
    proc::start(this, {"hyprctl", {"-j", "clients"}, {}, {}, 3000, {}}, [done = std::move(done)](const proc::Result &r) {
        QList<Window> found;
        for (const QJsonValue &value : QJsonDocument::fromJson(r.out).array()) {
            const QJsonArray at = value["at"].toArray(), size = value["size"].toArray();
            found << Window{value["address"].toString(), value["class"].toString(), value["workspace"]["id"].toInt(),
                            QRect(at[0].toInt(), at[1].toInt(), size[0].toInt(), size[1].toInt())};
        }
        done(found);
    });
}

int Hyprland::freeWorkspace(const QList<Window> &windows, int preferred, int current) {
    QSet<int> used;
    for (const Window &window : windows)
        used.insert(window.workspace);
    if (preferred > 0 && !used.contains(preferred))
        return preferred;
    for (int n = 1; n <= 10; ++n)
        if (!used.contains(n))
            return n;
    return current > 0 ? current : 1;
}

void Hyprland::focus(int workspace) { focusWorkspace(workspace); }

void Hyprland::focusWindow(const QString &cls) {
    dispatch(QString("hl.dsp.focus({window=\"class:%1\"})").arg(cls), {"focuswindow", "class:" + cls});
}

void Hyprland::open(int workspace, const QList<std::function<bool()>> &steps, std::function<void(QStringList)> done) {
    m_steps = steps;
    m_done = std::move(done);
    m_opened.clear();
    m_waiting = false;
    delete m_events;
    m_events = new QLocalSocket(this);
    m_timeout.disconnect();
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(12000);
    connect(&m_timeout, &QTimer::timeout, this, &Hyprland::step); // that one opened no window: go on
    connect(m_events, &QLocalSocket::readyRead, this, [this] {
        while (m_events && m_events->canReadLine()) {
            const QString line = QString::fromUtf8(m_events->readLine()).trimmed();
            if (line.startsWith("openwindow>>") && m_waiting) {
                m_opened << "0x" + line.mid(12).section(',', 0, 0);
                m_waiting = false;
                QTimer::singleShot(150, this, &Hyprland::step);
            }
        }
    });
    m_events->connectToServer(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE")
                              + "/.socket2.sock", QIODevice::ReadOnly);
    focusWorkspace(workspace, [self = QPointer(this)] { if (self) self->step(); });
}

void Hyprland::step() {
    m_timeout.stop();
    m_waiting = false;
    while (!m_steps.isEmpty()) {
        const auto next = m_steps.takeFirst();
        m_waiting = true;
        if (next()) {
            m_timeout.start();
            return;
        }
        m_waiting = false;
    }
    delete m_events;
    if (m_done)
        std::exchange(m_done, nullptr)(m_opened);
}
