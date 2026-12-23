#include "cloner.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include "util.h"

QString Cloner::problem(const QString &target) {
    const QFileInfo info(target);
    if (!util::validFolderName(info.fileName()))
        return tr("This name can't be used for a folder.");
    if (info.exists() || info.isSymLink())
        return tr("%1 already exists. Vibe never overwrites a folder.").arg(util::tilde(target));
    return {};
}

QString Cloner::freeName(const QString &folder, const QString &name) {
    QString candidate = name;
    for (int i = 2; QFileInfo(folder + "/" + candidate).exists() || QFileInfo(folder + "/" + candidate).isSymLink(); ++i)
        candidate = name + "-" + QString::number(i);
    return candidate;
}

bool Cloner::add(const QString &fullName, const QString &target) {
    const QString key = fullName.toLower();
    if (tasks.contains(key) && tasks[key].state != Task::Failed)
        return false;
    for (const Task &task : tasks)
        if (task.target == target && task.state != Task::Failed)
            return false;
    if (!problem(target).isEmpty())
        return false;
    Task task;
    task.fullName = fullName;
    task.target = target;
    tasks.insert(key, task);
    m_order.removeAll(key);
    m_order << key;
    next();
    emit changed();
    return true;
}

int Cloner::percent(const QByteArray &line) {
    // Receiving is nearly all of it; the last two steps are short.
    static const QRegularExpression pattern("(Receiving objects|Resolving deltas|Updating files):\\s+(\\d+)%");
    int best = -1;
    for (auto it = pattern.globalMatch(QString::fromUtf8(line)); it.hasNext();) {
        const auto m = it.next();
        const int value = m.captured(2).toInt();
        best = m.captured(1).startsWith("Rec") ? value * 90 / 100 : m.captured(1).startsWith("Res") ? 90 + value * 6 / 100 : 96 + value * 4 / 100;
    }
    return best;
}

void Cloner::next() {
    int running = 0;
    for (const Task &task : tasks)
        running += task.state == Task::Running;
    for (const QString &key : m_order) {
        if (running >= parallel)
            return;
        Task &task = tasks[key];
        if (task.state != Task::Queued || task.job)
            continue;
        ++running;
        task.state = Task::Running;
        const QFileInfo target(task.target);
        QDir().mkpath(target.absolutePath());
        task.part = target.absolutePath() + "/.vibe-cloning-" + target.fileName();
        QDir(task.part).removeRecursively(); // a leftover of ours after a crash
        auto *job = new proc::Job({"gh", {"repo", "clone", task.fullName, task.part, "--", "--progress"}, {}, {}, 0, {}}, this);
        task.job = job;
        connect(job, &proc::Job::errorOutput, this, [this, key](const QByteArray &chunk) {
            if (const int value = percent(chunk); value >= 0 && tasks.contains(key) && value != tasks[key].percent) {
                tasks[key].percent = value;
                emit changed();
            }
        });
        connect(job, &proc::Job::done, this, [this, key](const proc::Result &r) {
            if (!tasks.contains(key))
                return;
            Task &task = tasks[key];
            const QString target = task.target, name = task.fullName;
            QString error;
            if (r.ok()) {
                // The name may have been taken in the meantime. QDir::rename
                // never replaces a folder.
                error = problem(target);
                if (error.isEmpty() && !QDir().rename(task.part, target))
                    error = tr("The folder %1 could not be made.").arg(util::tilde(target));
            } else if (!r.cancelled) {
                const QString text = QString::fromUtf8(r.err);
                error = text.contains("No space left") ? tr("The disk is full.")
                        : text.contains("Could not resolve host") || text.contains("error connecting") ? tr("GitHub can't be reached. Check your internet connection and try again.")
                        : r.error();
            }
            if (!r.ok() || !error.isEmpty())
                QDir(task.part).removeRecursively();
            if (!error.isEmpty()) {
                task.state = Task::Failed;
                task.error = error;
                task.job = nullptr;
            } else {
                tasks.remove(key);
                m_order.removeAll(key);
            }
            next();
            if (r.ok() && error.isEmpty())
                emit finished(name, target);
            emit changed();
        });
        job->start();
    }
}

void Cloner::cancel(const QString &fullName) {
    const QString key = fullName.toLower();
    if (!tasks.contains(key))
        return;
    if (tasks[key].job) {
        tasks[key].job->cancel();
        return;
    }
    dismiss(fullName);
}

void Cloner::dismiss(const QString &fullName) {
    const QString key = fullName.toLower();
    if (tasks.contains(key) && tasks[key].state != Task::Running) {
        tasks.remove(key);
        m_order.removeAll(key);
        emit changed();
    }
}
