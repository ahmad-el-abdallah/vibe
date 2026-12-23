#include "aitools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

void AiTools::detect() {
    tools.clear();
    const QList<Tool> known{{"t3", "T3 Code"}, {"claude", "Claude Code"}, {"codex", "Codex"}, {"opencode", "OpenCode"}};
    for (const Tool &tool : known)
        if (!proc::find(tool.id).isEmpty() && (tool.id == "t3" || Launcher::hasTerminal()))
            tools << tool;
}

bool AiTools::has(const QString &id) const {
    return std::any_of(tools.begin(), tools.end(), [&](const Tool &tool) { return tool.id == id; });
}

QString AiTools::name(const QString &id) const {
    for (const Tool &tool : tools)
        if (tool.id == id)
            return tool.name;
    return {};
}

QString AiTools::preferred(const QString &chosen) const {
    return has(chosen) ? chosen : tools.isEmpty() ? QString() : tools.first().id;
}

QStringList AiTools::terminalArguments(const QString &tool, const QString &text) {
    // A message that starts with a dash would be read as an option.
    const QString message = text.startsWith('-') ? " " + text : text;
    if (message.isEmpty())
        return {tool};
    if (tool == "opencode")
        return {tool, "--prompt", message};
    return {tool, message};
}

bool AiTools::open(const QString &tool, const QString &path) {
    if (tool == "t3")
        return proc::launch("t3", {"app", path}, path);
    return m_launcher->terminal(path, terminalArguments(tool, {}));
}

void AiTools::ask(const QString &tool, const QString &path, const QString &message, const QString &worktreeBase,
                  std::function<void(QString, QString)> done) {
    if (tool == "t3") {
        startThread(path, message, worktreeBase, true, std::move(done));
        return;
    }
    done(m_launcher->terminal(path, terminalArguments(tool, message)) ? QString() : tr("No terminal could be opened."), {});
}

void AiTools::startThread(const QString &path, const QString &message, const QString &worktreeBase, bool mayAdd,
                          std::function<void(QString, QString)> done) {
    // The message goes through stdin, so it may be long and start with anything.
    QStringList args{"thread", "start", path, "-", "--json"};
    if (!worktreeBase.isEmpty())
        args << "--worktree" << worktreeBase;
    proc::start(this, {"t3", args, path, message.toUtf8(), 60000, {}}, [=, this](const proc::Result &r) {
        if (r.ok()) {
            const QJsonObject o = QJsonDocument::fromJson(r.out).object();
            done({}, o["link"].toString());
            return;
        }
        const QString reason = QString::fromUtf8(r.err + r.out);
        if (mayAdd && reason.contains("project", Qt::CaseInsensitive) && !reason.contains("server", Qt::CaseInsensitive)) {
            // T3 Code doesn't know this folder yet.
            proc::start(this, {"t3", {"project", "add", path}, path, {}, 30000, {}}, [=, this](const proc::Result &added) {
                if (added.ok())
                    startThread(path, message, worktreeBase, false, done);
                else
                    done(tr("T3 Code: %1").arg(added.error()), {});
            });
            return;
        }
        done(tr("T3 Code: %1").arg(r.error()), {});
    });
}

QList<AiThread> AiTools::parseThreads(const QByteArray &json, const QString &path) {
    QList<AiThread> found;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        if (!value["parentThreadId"].toString().isEmpty())
            continue; // an agent's own helpers
        AiThread thread;
        thread.id = value["threadId"].toString();
        thread.title = value["title"].toString();
        thread.link = value["link"].toString();
        thread.status = value["waitingForInput"].toBool() ? QString("waiting") : value["status"].toString();
        thread.model = value["model"].toString();
        thread.updated = QDateTime::fromString(value["updatedAt"].toString(), Qt::ISODateWithMs);
        thread.project = path;
        if (!thread.id.isEmpty())
            found << thread;
    }
    std::sort(found.begin(), found.end(), [](const AiThread &a, const AiThread &b) { return a.updated > b.updated; });
    return found;
}

void AiTools::threads(const QString &path, std::function<void(QList<AiThread>)> done) {
    if (!has("t3")) {
        done({});
        return;
    }
    proc::start(this, {"t3", {"thread", "list", "--project", path, "--json"}, path, {}, 30000, {}},
                [path, done = std::move(done)](const proc::Result &r) { done(r.ok() ? parseThreads(r.out, path) : QList<AiThread>()); });
}
