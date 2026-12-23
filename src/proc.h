#pragma once

#include <QMap>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <functional>

// Runs other programs: always an executable and a list of arguments, never a
// shell line, so a repository's name or path can't become a command.
namespace proc {

struct Spec {
    QString program;
    QStringList args;
    QString cwd;
    QByteArray input;
    int timeoutMs = 60000;             // 0 waits forever
    QMap<QString, QString> env;        // on top of childEnvironment()
};

struct Result {
    int code = -1;
    bool started = false;
    bool timedOut = false;
    bool cancelled = false;
    QByteArray out, err;
    bool ok() const { return started && !timedOut && !cancelled && code == 0; }
    QString text() const { return QString::fromUtf8(out).trimmed(); }
    // What went wrong, in the program's own last line.
    QString error() const;
};

// The environment for tools Vibe reads from: no prompts, English output, and
// without the variables Vibe set for its own window.
QProcessEnvironment childEnvironment();
// The environment the user's own programs are started with.
QProcessEnvironment launchEnvironment();
// main() changed this variable for Vibe's window only; children get the old value.
void hideFromChildren(const char *variable, const QByteArray &previous, bool wasSet);

// Finds a program on PATH, also in ~/.local/bin, where the installer puts gh.
QString find(const QString &program);

// Blocks: for worker threads and the command line only, never the window.
Result run(const Spec &spec, const std::atomic<bool> *cancel = nullptr);

// Asynchronous, on the calling thread. Deletes itself after done.
class Job : public QObject {
    Q_OBJECT
public:
    explicit Job(const Spec &spec, QObject *parent = nullptr);
    ~Job() override;
    void start();
    void cancel();
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    qint64 pid() const { return m_process.processId(); }

    // Keep the output for done; a long-running reader turns this off.
    bool collect = true;

signals:
    void output(const QByteArray &chunk);
    void errorOutput(const QByteArray &chunk);
    void done(const proc::Result &result);

private:
    void finish();
    Spec m_spec;
    QProcess m_process;
    Result m_result;
    bool m_finished = false;
};

Job *start(QObject *context, const Spec &spec, std::function<void(const Result &)> done);

// Starts a program that outlives Vibe.
bool launch(const QString &program, const QStringList &args, const QString &cwd = {});

} // namespace proc
