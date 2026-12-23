#include "proc.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>
#include <csignal>
#include <unistd.h>

#include "util.h"

namespace proc {

namespace {
QString tr(const char *text) { return QCoreApplication::translate("proc", text); }

struct Hidden { QByteArray value; bool wasSet; };
QMap<QByteArray, Hidden> &hidden() {
    static QMap<QByteArray, Hidden> variables;
    return variables;
}

// Its own process group, so stopping a tool also stops what it started.
void ownGroup(QProcess &process) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    process.setChildProcessModifier([] { ::setpgid(0, 0); });
#endif
}

void stopGroup(QProcess &process, int signal) {
    if (const qint64 pid = process.processId(); pid > 0)
        ::kill(-pid, signal);
}
} // namespace

QString Result::error() const {
    if (!started)
        return tr("The program could not be started");
    if (cancelled)
        return tr("Cancelled");
    if (timedOut)
        return tr("It took too long and was stopped");
    const QByteArray &source = err.trimmed().isEmpty() ? out : err;
    const QStringList lines = QString::fromUtf8(source).trimmed().split('\n', Qt::SkipEmptyParts);
    for (const QString &line : lines)
        if (line.startsWith("fatal:") || line.startsWith("error:") || line.startsWith("ERROR:"))
            return line.section(':', 1).trimmed();
    return lines.isEmpty() ? QString() : lines.last().trimmed();
}

void hideFromChildren(const char *variable, const QByteArray &previous, bool wasSet) {
    hidden().insert(variable, {previous, wasSet});
}

QProcessEnvironment launchEnvironment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (auto it = hidden().cbegin(); it != hidden().cend(); ++it) {
        if (it->wasSet)
            env.insert(QString::fromUtf8(it.key()), QString::fromUtf8(it->value));
        else
            env.remove(QString::fromUtf8(it.key()));
    }
    // One activation token opens one window; a stale one confuses the next.
    env.remove("XDG_ACTIVATION_TOKEN");
    env.remove("DESKTOP_STARTUP_ID");
    const QString local = util::home() + "/.local/bin";
    const QString path = env.value("PATH", "/usr/local/bin:/usr/bin:/bin");
    if (!path.split(':').contains(local))
        env.insert("PATH", path + ":" + local);
    return env;
}

QProcessEnvironment childEnvironment() {
    QProcessEnvironment env = launchEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    env.insert("NO_COLOR", "1");
    env.insert("GIT_TERMINAL_PROMPT", "0");
    env.insert("GIT_OPTIONAL_LOCKS", "0"); // reading a repository never writes to it
    env.insert("GH_PROMPT_DISABLED", "1");
    env.insert("GH_NO_UPDATE_NOTIFIER", "1");
    env.remove("GH_DEBUG");
    if (!env.contains("GIT_SSH_COMMAND"))
        env.insert("GIT_SSH_COMMAND", "ssh -o BatchMode=yes -o ConnectTimeout=10");
    return env;
}

QString find(const QString &program) {
    if (program.contains('/'))
        return QFileInfo(program).isExecutable() ? program : QString();
    const QString found = QStandardPaths::findExecutable(program);
    return found.isEmpty() ? QStandardPaths::findExecutable(program, {util::home() + "/.local/bin"}) : found;
}

Result run(const Spec &spec, const std::atomic<bool> *cancel) {
    Result result;
    const QString program = find(spec.program);
    if (program.isEmpty())
        return result;
    QProcess process;
    ownGroup(process);
    QProcessEnvironment env = childEnvironment();
    for (auto it = spec.env.cbegin(); it != spec.env.cend(); ++it)
        env.insert(it.key(), it.value());
    process.setProcessEnvironment(env);
    if (!spec.cwd.isEmpty())
        process.setWorkingDirectory(spec.cwd);
    process.start(program, spec.args);
    if (!process.waitForStarted(10000))
        return result;
    result.started = true;
    if (!spec.input.isEmpty())
        process.write(spec.input);
    process.closeWriteChannel();
    const QDeadlineTimer deadline = spec.timeoutMs > 0 ? QDeadlineTimer(spec.timeoutMs) : QDeadlineTimer(QDeadlineTimer::Forever);
    while (!process.waitForFinished(cancel ? 100 : 1000)) {
        if (process.state() == QProcess::NotRunning)
            break;
        result.cancelled = cancel && cancel->load();
        result.timedOut = !result.cancelled && deadline.hasExpired();
        if (result.cancelled || result.timedOut) {
            stopGroup(process, SIGTERM);
            if (!process.waitForFinished(3000)) {
                stopGroup(process, SIGKILL);
                process.waitForFinished(3000);
            }
            break;
        }
    }
    result.out = process.readAllStandardOutput();
    result.err = process.readAllStandardError();
    result.code = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    return result;
}

Job::Job(const Spec &spec, QObject *parent) : QObject(parent), m_spec(spec) {
    ownGroup(m_process);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QByteArray chunk = m_process.readAllStandardOutput();
        if (collect)
            m_result.out += chunk;
        emit output(chunk);
    });
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        const QByteArray chunk = m_process.readAllStandardError();
        if (collect)
            m_result.err += chunk;
        emit errorOutput(chunk);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish();
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_result.code = status == QProcess::NormalExit ? code : -1;
        finish();
    });
}

Job::~Job() {
    // The window is closing: stop readers such as `docker events` with it.
    m_process.disconnect();
    if (running()) {
        stopGroup(m_process, SIGTERM);
        if (!m_process.waitForFinished(500)) {
            stopGroup(m_process, SIGKILL);
            m_process.waitForFinished(500);
        }
    }
}

void Job::start() {
    const QString program = find(m_spec.program);
    if (program.isEmpty()) {
        QTimer::singleShot(0, this, &Job::finish);
        return;
    }
    QProcessEnvironment env = childEnvironment();
    for (auto it = m_spec.env.cbegin(); it != m_spec.env.cend(); ++it)
        env.insert(it.key(), it.value());
    m_process.setProcessEnvironment(env);
    if (!m_spec.cwd.isEmpty())
        m_process.setWorkingDirectory(m_spec.cwd);
    connect(&m_process, &QProcess::started, this, [this] {
        m_result.started = true;
        if (!m_spec.input.isEmpty())
            m_process.write(m_spec.input);
        m_process.closeWriteChannel();
    });
    if (m_spec.timeoutMs > 0)
        QTimer::singleShot(m_spec.timeoutMs, this, [this] {
            if (running()) {
                m_result.timedOut = true;
                stopGroup(m_process, SIGTERM);
                QTimer::singleShot(3000, this, [this] { stopGroup(m_process, SIGKILL); });
            }
        });
    m_process.start(program, m_spec.args);
}

void Job::cancel() {
    if (!running())
        return;
    m_result.cancelled = true;
    stopGroup(m_process, SIGTERM);
    QTimer::singleShot(3000, this, [this] { stopGroup(m_process, SIGKILL); });
}

void Job::finish() {
    if (m_finished)
        return;
    m_finished = true;
    emit done(m_result);
    deleteLater();
}

Job *start(QObject *context, const Spec &spec, std::function<void(const Result &)> done) {
    auto *job = new Job(spec, context);
    QObject::connect(job, &Job::done, context, [done = std::move(done)](const Result &result) { done(result); });
    job->start();
    return job;
}

bool launch(const QString &program, const QStringList &args, const QString &cwd) {
    const QString path = find(program);
    if (path.isEmpty())
        return false;
    QProcess process;
    process.setProcessEnvironment(launchEnvironment());
    process.setProgram(path);
    process.setArguments(args);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    if (!cwd.isEmpty())
        process.setWorkingDirectory(cwd);
    return process.startDetached();
}

} // namespace proc
