#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QString>
#include <QTemporaryDir>
#include <QtTest>

// What the tests share. Everything they make lives in temp folders: VIBE_HOME
// stands in for the user's home, so no real project or setting is ever read
// or written.

inline bool write(const QString &path, const QByteArray &contents) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

inline QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A program for a test's own PATH.
inline bool script(const QString &path, const QByteArray &body) {
    return write(path, "#!/bin/bash\n" + body) && QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

// Runs git with a made-up person and no settings from this computer.
inline QString runGit(const QString &folder, const QStringList &args, bool *ok = nullptr) {
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start("git", args);
    process.waitForFinished(20000);
    const bool good = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (ok)
        *ok = good;
    else if (!good)
        qWarning("git %s: %s", qPrintable(args.join(' ')), process.readAllStandardError().constData());
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}

inline void repository(const QString &folder, const QString &remote = {}, const QString &remoteName = "origin") {
    QDir().mkpath(folder);
    runGit(folder, {"init", "-q", "-b", "main"});
    write(folder + "/README.md", "# A test\n");
    runGit(folder, {"add", "."});
    runGit(folder, {"commit", "-q", "-m", "First"});
    if (!remote.isEmpty())
        runGit(folder, {"remote", "add", remoteName, remote});
}

// A home of its own for one test, with an empty `bin` first on PATH.
class TestHome {
public:
    TestHome() : m_path(qgetenv("PATH")) {
        qputenv("VIBE_HOME", m_dir.path().toUtf8());
        write(m_dir.path() + "/gitconfig", "[user]\nname = Test\nemail = test@example.invalid\n[init]\ndefaultBranch = main\n[protocol \"file\"]\nallow = always\n");
        qputenv("GIT_CONFIG_GLOBAL", (m_dir.path() + "/gitconfig").toUtf8());
        qputenv("GIT_CONFIG_NOSYSTEM", "1");
        QDir().mkpath(m_dir.path() + "/bin");
        qputenv("PATH", (m_dir.path() + "/bin:").toUtf8() + m_path);
    }
    ~TestHome() {
        qputenv("PATH", m_path);
        qunsetenv("VIBE_HOME");
    }
    QString path(const QString &inside = {}) const { return inside.isEmpty() ? QFileInfo(m_dir.path()).canonicalFilePath() : QFileInfo(m_dir.path()).canonicalFilePath() + "/" + inside; }
    bool program(const QString &name, const QByteArray &body) { return script(path("bin/" + name), body); }

private:
    QTemporaryDir m_dir;
    QByteArray m_path;
};
