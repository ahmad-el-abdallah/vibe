// Changing things: cloning, moving, committing and pushing, always between
// temp folders. `gh` is a script here, and GitHub is a bare repository.
#include "helpers.h"

#include <QSignalSpy>

#include "backend.h"
#include "backup.h"
#include "cloner.h"
#include "gitrepo.h"
#include "mover.h"
#include "runner.h"
#include "store.h"
#include "util.h"

namespace {
QStringList tree(const QString &folder) {
    QStringList list;
    for (QDirIterator it(folder, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext();)
        list << it.next().mid(folder.size());
    list.sort();
    return list;
}
} // namespace

class WorkingTests : public QObject {
    Q_OBJECT

private slots:
    void clonesThreeAtATime() {
        TestHome home;
        repository(home.path("remote"));
        QVERIFY(home.program("gh", "[ \"$1 $2\" = 'repo clone' ] || exit 1\necho x >> '" + home.path("calls").toUtf8() + "'\n"
                                   "while [ ! -e '" + home.path("go").toUtf8() + "' ]; do sleep 0.05; done\n"
                                   "echo 'Receiving objects:  50% (1/2)' >&2\ngit clone -q '" + home.path("remote").toUtf8() + "' \"$4\"\n"));
        Cloner cloner;
        QSignalSpy finished(&cloner, &Cloner::finished);
        for (const char *name : {"one", "two", "three", "four", "five"})
            QVERIFY(cloner.add(QString("me/%1").arg(name), home.path("Vibe/") + name));
        QVERIFY(!cloner.add("me/one", home.path("Vibe/one"))); // already on its way
        QTRY_COMPARE(read(home.path("calls")).count('x'), 3);
        QTest::qWait(200);
        QCOMPARE(read(home.path("calls")).count('x'), 3);
        write(home.path("go"), "");
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 5, 20000);
        QVERIFY(QFileInfo::exists(home.path("Vibe/five/README.md")));
        QVERIFY(tree(home.path("Vibe")).filter(".vibe-cloning").isEmpty());
        QCOMPARE(Cloner::percent("Receiving objects: 100% (9/9), done.\rResolving deltas:  50% (1/2)"), 93);
    }

    void aTakenNameIsNeverOverwritten() {
        TestHome home;
        home.program("gh", "exit 0\n");
        write(home.path("Vibe/thing/mine.txt"), "precious");
        QVERIFY(!Cloner::problem(home.path("Vibe/thing")).isEmpty());
        Cloner cloner;
        QVERIFY(!cloner.add("me/thing", home.path("Vibe/thing")));
        QCOMPARE(read(home.path("Vibe/thing/mine.txt")), QByteArray("precious"));
        QCOMPARE(Cloner::freeName(home.path("Vibe"), "thing"), QString("thing-2"));
        // A dangling link takes the name too.
        QVERIFY(QFile::link(home.path("nowhere"), home.path("Vibe/link")));
        QVERIFY(!Cloner::problem(home.path("Vibe/link")).isEmpty());
    }

    void aNameTakenWhileCloningIsLeftAlone() {
        TestHome home;
        home.program("gh", "mkdir -p \"$4/.git\"; mkdir -p '" + home.path("Vibe/late").toUtf8() + "'; echo mine > '" + home.path("Vibe/late/file").toUtf8() + "'\n");
        Cloner cloner;
        QVERIFY(cloner.add("me/late", home.path("Vibe/late")));
        QTRY_COMPARE(int(cloner.tasks["me/late"].state), int(Cloner::Task::Failed));
        QCOMPARE(tree(home.path("Vibe")), (QStringList{"/late", "/late/file"}));
    }

    void aCancelledCloneLeavesNothing() {
        TestHome home;
        home.program("gh", "mkdir -p \"$4/.git\"; touch '" + home.path("began").toUtf8() + "'; exec sleep 30\n");
        Cloner cloner;
        QVERIFY(cloner.add("me/big", home.path("Vibe/big")));
        QTRY_VERIFY(QFileInfo::exists(home.path("began")));
        cloner.cancel("me/big");
        QTRY_VERIFY(cloner.tasks.isEmpty());
        QVERIFY(tree(home.path("Vibe")).isEmpty());
    }

    void movesAndMovesBack_data() {
        QTest::addColumn<bool>("copy");
        QTest::newRow("same disk") << false;
        QTest::newRow("another disk") << true;
    }
    void movesAndMovesBack() {
        QFETCH(bool, copy);
        TestHome home;
        const QString from = home.path("Documents/app"), to = home.path("Vibe/app");
        repository(from, "https://github.com/me/app");
        write(from + "/half done.txt", "not committed");
        write(from + "/run.sh", "#!/bin/sh\n");
        QFile::setPermissions(from + "/run.sh", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QFile::link("run.sh", from + "/link");
        QDir().mkpath(from + "/empty");
        QDir().mkpath(home.path("Vibe"));
        const QStringList before = tree(from);

        const auto moved = mover::move(from, to, true, nullptr, {}, copy);
        QVERIFY2(moved.ok, qPrintable(moved.error));
        QCOMPARE(tree(to), before);
        QCOMPARE(read(to + "/half done.txt"), QByteArray("not committed"));
        QVERIFY(QFileInfo(to + "/run.sh").isExecutable());
        QCOMPARE(QFileInfo(from).symLinkTarget(), to); // old threads keep working
        QCOMPARE(git::inspect(from).uncommitted, git::inspect(to).uncommitted);

        QCOMPARE(mover::lastMove().to, to);
        const auto undone = mover::undo();
        QVERIFY2(undone.ok, qPrintable(undone.error));
        QVERIFY(!QFileInfo(from).isSymLink());
        QCOMPARE(tree(from), before);
        QVERIFY(!QFileInfo::exists(to));
        QVERIFY(!mover::lastMove().valid());
        QVERIFY(!mover::undo().ok);
    }

    void neverMovesOntoSomething() {
        TestHome home;
        write(home.path("a/file"), "a");
        write(home.path("Vibe/a/file"), "b");
        for (bool copy : {false, true}) {
            QVERIFY(!mover::move(home.path("a"), home.path("Vibe/a"), true, nullptr, {}, copy).ok);
            QCOMPARE(read(home.path("a/file")), QByteArray("a"));
            QCOMPARE(read(home.path("Vibe/a/file")), QByteArray("b"));
        }
        QVERIFY(!mover::move(home.path("a"), home.path("a/inside"), false).ok);
        // Undo refuses when the old place is taken by something new.
        QVERIFY(mover::move(home.path("a"), home.path("Vibe/moved"), false).ok);
        write(home.path("a/new"), "new");
        QVERIFY(!mover::undo().ok);
        QCOMPARE(read(home.path("a/new")), QByteArray("new"));
        QCOMPARE(read(home.path("Vibe/moved/file")), QByteArray("a"));
    }

    void aCancelledCopyKeepsTheOriginal() {
        TestHome home;
        for (int i = 0; i < 50; ++i)
            write(home.path(QString("a/%1").arg(i)), QByteArray(1000, 'x'));
        std::atomic<bool> cancel{true};
        QVERIFY(!mover::move(home.path("a"), home.path("Vibe/a"), true, &cancel, {}, true).ok);
        QCOMPARE(tree(home.path("a")).size(), 50);
        QVERIFY(!QFileInfo::exists(home.path("Vibe/a")));
    }

    void movingLooksForWhatUsesTheFolder() {
        TestHome home;
        repository(home.path("a"));
        write(home.path("a/config.ini"), ("data=" + home.path("a/data")).toUtf8());
        write(home.path("a/venv/pyvenv.cfg"), "home = /usr/bin");
        home.program("t3", "echo '[]'\n");
        QProcess busy;
        busy.setWorkingDirectory(home.path("a"));
        busy.start("sleep", {"30"});
        QVERIFY(busy.waitForStarted());
        Container container;
        container.service = "web";
        container.state = "running";
        container.mounts = QStringList{home.path("a/data")};
        mover::Situation situation;
        situation.containers = {container};
        situation.dockerKnown = true;
        QHash<QString, int> levels;
        for (const auto &finding : mover::check(home.path("a"), home.path("Vibe/a"), situation))
            levels.insert(finding.id, finding.level);
        busy.kill();
        busy.waitForFinished();
        QCOMPARE(levels.value("processes", -1), int(mover::Finding::Blocking));
        QCOMPARE(levels.value("containers", -1), int(mover::Finding::Blocking));
        QCOMPARE(levels.value("venv", -1), int(mover::Finding::Warning));
        QCOMPARE(levels.value("paths", -1), int(mover::Finding::Warning));
        QCOMPARE(levels.value("git", -1), int(mover::Finding::Good));
    }

    void findsWorkThatIsOnlyHere() {
        TestHome home;
        runGit(home.path(), {"init", "-q", "--bare", home.path("hub.git")});
        repository(home.path("a"), home.path("hub.git"));
        runGit(home.path("a"), {"push", "-q", "-u", "origin", "main"});
        runGit(home.path("a"), {"checkout", "-q", "-b", "idea"});
        runGit(home.path("a"), {"commit", "-q", "--allow-empty", "-m", "Second"});
        runGit(home.path("a"), {"checkout", "-q", "main"});
        write(home.path("a/README.md"), "stashed");
        runGit(home.path("a"), {"stash", "-q"});
        write(home.path("a/new file.txt"), "x");
        const auto state = git::inspect(home.path("a"));
        QVERIFY(state.valid);
        QCOMPARE(state.branch, QString("main"));
        QCOMPARE(state.uncommitted, 1);
        QCOMPARE(state.stashes, 1);
        QCOMPARE(state.unpushedBranches().size(), 1);
        QCOMPARE(state.unpushedBranches()[0].name, QString("idea"));
        QCOMPARE(state.unpushedCommits(), 1);
    }

    void commitsOnlyWhatWasChosenAndPushes() {
        TestHome home;
        runGit(home.path(), {"init", "-q", "--bare", home.path("hub.git")});
        const QString a = home.path("a");
        repository(a, home.path("hub.git"));
        runGit(a, {"push", "-q", "-u", "origin", "main"});
        write(a + "/README.md", "changed");
        write(a + "/wanted [1].txt", "new");
        write(a + "/not yet.txt", "later");
        QVERIFY(!backup::commit(a, {}, "x").ok);
        QVERIFY(!backup::commit(a, {"README.md"}, "  ").ok);
        const auto done = backup::commit(a, {"README.md", "wanted [1].txt"}, "Say more");
        QVERIFY2(done.ok, qPrintable(done.error));
        QCOMPARE(runGit(a, {"log", "-1", "--format=%s"}), QString("Say more"));
        QCOMPARE(git::changes(a).size(), 1);
        QCOMPARE(git::changes(a)[0].path, QString("not yet.txt"));
        const auto pushed = backup::push(a, {"main"}, {});
        QVERIFY2(pushed.ok, qPrintable(pushed.error));
        QCOMPARE(runGit(home.path("hub.git"), {"rev-parse", "main"}), runGit(a, {"rev-parse", "main"}));
    }

    void neverForcesAPush() {
        TestHome home;
        runGit(home.path(), {"init", "-q", "--bare", home.path("hub.git")});
        repository(home.path("a"), home.path("hub.git"));
        runGit(home.path("a"), {"push", "-q", "-u", "origin", "main"});
        runGit(home.path(), {"clone", "-q", home.path("hub.git"), home.path("b")});
        runGit(home.path("b"), {"commit", "-q", "--allow-empty", "-m", "Theirs"});
        runGit(home.path("b"), {"push", "-q"});
        const QString theirs = runGit(home.path("hub.git"), {"rev-parse", "main"});
        runGit(home.path("a"), {"commit", "-q", "--allow-empty", "-m", "Mine"});
        QVERIFY(!backup::push(home.path("a"), {"main"}, {}).ok);
        QCOMPARE(runGit(home.path("hub.git"), {"rev-parse", "main"}), theirs);
        // Both sides moved on, so pulling stops instead of merging.
        const QString mine = runGit(home.path("a"), {"rev-parse", "main"});
        const auto pulled = backup::pull(home.path("a"));
        QVERIFY(!pulled.ok && !pulled.error.isEmpty());
        QCOMPARE(runGit(home.path("a"), {"rev-parse", "main"}), mine);
    }

    void pullsForwardOnly() {
        TestHome home;
        runGit(home.path(), {"init", "-q", "--bare", home.path("hub.git")});
        repository(home.path("a"), home.path("hub.git"));
        runGit(home.path("a"), {"push", "-q", "-u", "origin", "main"});
        runGit(home.path(), {"clone", "-q", home.path("hub.git"), home.path("b")});
        runGit(home.path("a"), {"commit", "-q", "--allow-empty", "-m", "Next"});
        runGit(home.path("a"), {"push", "-q"});
        QVERIFY(backup::pull(home.path("b")).ok);
        QCOMPARE(runGit(home.path("b"), {"rev-parse", "HEAD"}), runGit(home.path("a"), {"rev-parse", "HEAD"}));
    }

    void looksForSecretsBeforeAPush() {
        TestHome home;
        runGit(home.path(), {"init", "-q", "--bare", home.path("hub.git")});
        const QString a = home.path("a"), token = "ghp_" + QString(36, 'c');
        repository(a, home.path("hub.git"));
        runGit(a, {"push", "-q", "-u", "origin", "main"});
        auto clean = backup::checkPush(a, {"main"});
        QVERIFY(clean.ran && clean.problems.isEmpty());

        write(a + "/config.py", ("KEY = \"" + token + "\"\n").toUtf8());
        write(a + "/.env", "A=1");
        write(a + "/web/node_modules/x/index.js", "1");
        write(a + "/web/node_modules/y/index.js", "1");
        const auto files = backup::checkFiles(a, {"config.py", ".env", "web/node_modules/x/index.js", "web/node_modules/y/index.js"});
        QVERIFY(files.ran);
        QCOMPARE(files.problems.size(), 3); // the folder only once
        for (const auto &problem : files.problems)
            QVERIFY(!problem.what.contains(token)); // never shown again

        // A key that was committed and deleted again still goes out.
        runGit(a, {"add", "config.py"});
        runGit(a, {"commit", "-q", "-m", "Oops"});
        runGit(a, {"rm", "-q", "config.py"});
        runGit(a, {"commit", "-q", "-m", "Gone"});
        const auto history = backup::checkPush(a, {"main"});
        QVERIFY(history.ran);
        QCOMPARE(history.problems.size(), 1);
        QCOMPARE(history.problems[0].file, QString("config.py"));

        QVERIFY(!backup::checkPush(home.path("nothing"), {"main"}).ran); // so nothing is called clean
    }

    void theUsersOwnRemoteGetsThePush() {
        TestHome home;
        repository(home.path("a"), "https://github.com/someone/app");
        runGit(home.path("a"), {"remote", "add", "plus", "git@github.com:me/app-plus.git"});
        QCOMPARE(backup::pushRemote(home.path("a"), "main", "me"), QString("plus"));
        QCOMPARE(backup::pushRemote(home.path("a"), "main", "nobody"), QString("origin"));
    }

    void aNewRepositoryIsPrivate() {
        TestHome home;
        home.program("gh", "printf '%s\\n' \"$@\" > '" + home.path("asked").toUtf8() + "'\n");
        const auto made = backup::create({home.path("Vibe"), "fresh", "web", "A try", false});
        QVERIFY2(made.ok, qPrintable(made.error));
        QCOMPARE(runGit(home.path("Vibe/fresh"), {"log", "--format=%s"}), QString("First commit"));
        QVERIFY(read(home.path("Vibe/fresh/.gitignore")).contains("node_modules/"));
        QVERIFY(read(home.path("Vibe/fresh/README.md")).startsWith("# fresh"));
        QVERIFY(!backup::create({home.path("Vibe"), "fresh", "web", {}, false}).ok);
        QVERIFY(!backup::create({home.path("Vibe"), "../out", "web", {}, false}).ok);
        backup::createRepo(home.path("Vibe/fresh"), "fresh");
        QVERIFY(read(home.path("asked")).split('\n').contains("--private"));
    }

    // The same, as the window asks for it.
    void aNewProjectIsMadeInTheVibeFolder() {
        TestHome home;
        home.program("gh", "exit 1\n");
        Backend backend;
        QSignalSpy created(&backend, &Backend::created), shown(&backend, &Backend::showPage);
        backend.newProject("fresh", "web", "A try", false);
        QVERIFY(created.wait(10000));
        QCOMPARE(created.first().first().toString(), home.path("Vibe/fresh"));
        QVERIFY(QFileInfo::exists(home.path("Vibe/fresh/.git")));
        QVERIFY(!QFileInfo::exists(home.path("Vibe/fresh/fresh")));
        QTRY_COMPARE(shown.size(), 1);
        QCOMPARE(shown.first(), QVariantList({"project", home.path("Vibe/fresh")}));
    }

    // Reviewing, committing, moving and moving back, all through what the window calls.
    void theWindowsActionsReallyHappen() {
        TestHome home;
        home.program("gh", "exit 1\n");
        const QString from = home.path("work/thing"), to = home.path("Vibe/thing");
        repository(from);
        write(from + "/yes.txt", "in");
        write(from + "/no.txt", "out");
        Backend backend;
        backend.lookOnce();
        backend.startReview(from);
        QTRY_COMPARE(backend.review()["selected"].toInt(), 2);
        backend.selectFile("no.txt", false);
        QTRY_COMPARE(backend.review()["check"].toString(), QString("clean"));
        backend.commit("Add yes", false);
        QTRY_VERIFY(backend.review().isEmpty());
        QCOMPARE(runGit(from, {"show", "--format=%s", "--name-only"}).split('\n', Qt::SkipEmptyParts), QStringList({"Add yes", "yes.txt"}));

        backend.setNotes(from, "Keep me");
        backend.prepareMove(from);
        QTRY_COMPARE_WITH_TIMEOUT(backend.moveState()["state"].toString(), QString("ready"), 20000);
        QCOMPARE(backend.moveState()["to"].toString(), to);
        backend.startMove(true);
        QTRY_VERIFY_WITH_TIMEOUT(backend.moveState().isEmpty(), 20000);
        QCOMPARE(QFileInfo(from).symLinkTarget(), to);
        QCOMPARE(read(to + "/no.txt"), QByteArray("out"));
        QCOMPARE(backend.store.value(to, "notes").toString(), QString("Keep me"));
        backend.undoMove();
        QTRY_COMPARE_WITH_TIMEOUT(backend.store.value(from, "notes").toString(), QString("Keep me"), 20000);
        QVERIFY(!QFileInfo(from).isSymLink() && !QFileInfo::exists(to));
        QCOMPARE(read(from + "/no.txt"), QByteArray("out"));
    }

    void aServiceRunsTheCommandInTheProject() {
        Runner::Known known;
        known.path = "/home/x/My \"odd\" 100% $project";
        known.kind = "command";
        known.command = "npm run dev";
        const QString unit = Runner::unitText(known, "/state/run.sh", "/usr/bin");
        QVERIFY(unit.contains("100%%")); // systemd reads % itself
        QVERIFY(!unit.contains("npm run dev") || unit.contains("Description"));
        QVERIFY(Runner::unitName(known.path).startsWith("vibe-") && !Runner::unitName(known.path).contains(' '));
        QVERIFY(Runner::unitName("/a/app") != Runner::unitName("/b/app"));
    }

    void keepsNotesOutsideTheProject() {
        TestHome home;
        QDir().mkpath(home.path("Vibe/a"));
        {
            Store store;
            QCOMPARE(store.folder(), home.path("Vibe"));
            store.setValue(home.path("Vibe/a"), "notes", "Remember");
        }
        Store again;
        QCOMPARE(again.value(home.path("Vibe/a"), "notes").toString(), QString("Remember"));
        again.moveProject(home.path("Vibe/a"), home.path("Vibe/b"));
        QCOMPARE(again.value(home.path("Vibe/b"), "notes").toString(), QString("Remember"));
        QVERIFY(tree(home.path("Vibe/a")).isEmpty());
        QVERIFY(!tree(home.path(".config/vibe")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(WorkingTests)
#include "working_tests.moc"
