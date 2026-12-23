#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <memory>

#include "aitools.h"
#include "backup.h"
#include "cloner.h"
#include "detect.h"
#include "docker.h"
#include "github.h"
#include "launcher.h"
#include "matcher.h"
#include "models.h"
#include "mover.h"
#include "pictures.h"
#include "runner.h"
#include "scanner.h"
#include "store.h"

// A project folder on this computer, as last looked at.
struct Local {
    QString path;
    QString repoKey;          // its repository on GitHub, if it is one of the user's
    bool git = false, empty = false, worktree = false;
    QList<git::Remote> remotes;
    git::State state;
    detect::Project info;
    bool inspected = false;   // state and info are real, not remembered
    bool sshBroken = false;   // GitHub accepts no SSH key from this computer

    QJsonObject toJson() const;
    static Local fromJson(const QJsonObject &object);
};

// Everything the window shows and does. The data comes from the classes it
// holds; this turns it into rows and words, and QML only draws them.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool demo READ isDemo CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QVariantMap account READ account NOTIFY accountChanged)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap dockerState READ dockerState NOTIFY viewChanged)
    Q_PROPERTY(QString diskFree READ diskFree NOTIFY viewChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY viewChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY viewChanged)
    Q_PROPERTY(QVariantList aiTools READ aiToolList NOTIFY viewChanged)
    Q_PROPERTY(QString aiTool READ aiTool NOTIFY viewChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY viewChanged)
    Q_PROPERTY(QStringList repoLanguages READ repoLanguages NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap repoFilter READ repoFilter NOTIFY viewChanged)
    Q_PROPERTY(QString projectSort READ projectSort NOTIFY viewChanged)
    Q_PROPERTY(QString collection READ collection NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap hero READ hero NOTIFY viewChanged)
    Q_PROPERTY(QVariantMap project READ project NOTIFY projectChanged)
    Q_PROPERTY(QVariantMap review READ review NOTIFY reviewChanged)
    Q_PROPERTY(QVariantMap move READ moveState NOTIFY moveChanged)
    Q_PROPERTY(QVariantMap removal READ removal NOTIFY removalChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY viewChanged)
    Q_PROPERTY(QString logPath READ logPath NOTIFY logChanged)
    Q_PROPERTY(QVariantList busy READ busyList NOTIFY busyChanged)
    Q_PROPERTY(ListModel *repos READ repos CONSTANT)
    Q_PROPERTY(ListModel *projects READ projects CONSTANT)
    Q_PROPERTY(ListModel *attention READ attention CONSTANT)
    Q_PROPERTY(ListModel *running READ running CONSTANT)
    Q_PROPERTY(ListModel *containers READ containers CONSTANT)
    Q_PROPERTY(ListModel *threads READ threads CONSTANT)
    Q_PROPERTY(ListModel *atRisk READ atRisk CONSTANT)
    Q_PROPERTY(ListModel *unconnected READ unconnected CONSTANT)
    Q_PROPERTY(ListModel *safe READ safe CONSTANT)
    Q_PROPERTY(ListModel *results READ results CONSTANT)
    Q_PROPERTY(LogModel *logs READ logs CONSTANT)

public:
    explicit Backend(bool demo = false, QObject *parent = nullptr, Launcher *launcher = nullptr);
    ~Backend() override;

    // Shows what is remembered, then looks for what is new.
    void loadCache();
    void start();

    bool isDemo() const { return m_demo; }
    QString version() const { return QStringLiteral(VIBE_VERSION); }
    QVariantMap account() const;
    QVariantMap counts() const { return m_counts; }
    QVariantMap dockerState() const;
    QString diskFree() const { return m_diskFree; }
    bool scanning() const { return m_scanning; }
    bool ready() const { return m_scanned; }
    QVariantList aiToolList() const;
    QString aiTool() const;
    QVariantList collections() const { return m_collections; }
    QStringList repoLanguages() const { return m_languages; }
    QVariantMap repoFilter() const { return m_filter; }
    QString projectSort() const { return m_projectSort; }
    QString collection() const { return m_collection; }
    QVariantMap hero() const { return m_hero; }
    QVariantMap project() const { return m_project; }
    QVariantMap review() const { return m_review; }
    QVariantMap moveState() const { return m_move; }
    QVariantMap removal() const { return m_removal; }
    QVariantMap settings() const;
    QString logPath() const { return m_logPath; }
    QVariantList busyList() const { return m_busy; }
    ListModel *repos() { return &m_repos; }
    ListModel *projects() { return &m_projects; }
    ListModel *attention() { return &m_attention; }
    ListModel *running() { return &m_runningList; }
    ListModel *containers() { return &m_containerList; }
    ListModel *threads() { return &m_threadList; }
    ListModel *atRisk() { return &m_atRisk; }
    ListModel *unconnected() { return &m_unconnected; }
    ListModel *safe() { return &m_safe; }
    ListModel *results() { return &m_results; }
    LogModel *logs() { return &m_logs; }

    // GitHub and first run
    Q_INVOKABLE void installGh();
    Q_INVOKABLE void checkGh();
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void openSignInPage();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void switchAccount(const QString &account);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setRepoFilter(const QString &key, const QVariant &value);
    // Empty when it began; "exists" when the name is taken.
    Q_INVOKABLE QString clone(const QString &fullName, const QString &folderName = {}, const QString &parent = {});
    Q_INVOKABLE QString freeFolderName(const QString &name) const;
    Q_INVOKABLE void cancelClone(const QString &fullName);
    Q_INVOKABLE QVariantMap missing() const; // how many, how large, how much room
    Q_INVOKABLE void cloneAllMissing();

    // Projects
    Q_INVOKABLE void openProject(const QString &path);
    Q_INVOKABLE void closeProject();
    Q_INVOKABLE void setProjectSort(const QString &sort);
    Q_INVOKABLE void showCollection(const QString &id);
    Q_INVOKABLE void openApp(const QString &path);
    Q_INVOKABLE void openAi(const QString &path, const QString &tool = {});
    Q_INVOKABLE void openEditor(const QString &path);
    Q_INVOKABLE void openTerminal(const QString &path);
    Q_INVOKABLE void openFiles(const QString &path);
    Q_INVOKABLE void openOnGitHub(const QString &fullName, const QString &page = {});
    Q_INVOKABLE void openUrl(const QString &url);
    Q_INVOKABLE void copyLogs();
    Q_INVOKABLE void copy(const QString &text, const QString &what = {});
    Q_INVOKABLE void startWorking(const QString &path);
    Q_INVOKABLE void setDeskItem(const QString &path, const QString &item, bool on);
    Q_INVOKABLE void startProject(const QString &path);
    Q_INVOKABLE void stopProject(const QString &path);
    Q_INVOKABLE void restartProject(const QString &path);
    Q_INVOKABLE void stopAll();
    Q_INVOKABLE void askRun(const QString &path, const QString &then = {});
    // The answer to runQuestion: what the user agreed to run.
    Q_INVOKABLE void confirmRun(const QString &path, const QString &kind, const QString &command, int port, const QString &then);
    Q_INVOKABLE void setStartsWithComputer(const QString &path, bool on);
    Q_INVOKABLE void addCommand(const QString &path, const QString &command);
    Q_INVOKABLE void removeCommand(const QString &path, int index);
    Q_INVOKABLE void runCommand(const QString &path, int index);
    Q_INVOKABLE void setNotes(const QString &path, const QString &notes);
    Q_INVOKABLE void pull(const QString &path);
    Q_INVOKABLE void useHttps(const QString &path);
    Q_INVOKABLE void addToProjects(const QString &path);

    // Collections
    Q_INVOKABLE void addCollection(const QString &name);
    Q_INVOKABLE void renameCollection(const QString &id, const QString &name);
    Q_INVOKABLE void removeCollection(const QString &id);
    Q_INVOKABLE void moveCollection(const QString &id, int by);
    Q_INVOKABLE void putInCollection(const QString &path, const QString &id);

    // AI
    Q_INVOKABLE void setAiTool(const QString &tool);
    Q_INVOKABLE void ask(const QString &path, const QString &tool, const QString &message, const QString &branch, bool worktree);
    Q_INVOKABLE void loadThreads();
    Q_INVOKABLE QString errorQuestion() const; // the log around the last error, without secrets

    // Running, containers, logs
    Q_INVOKABLE void setLive(bool live);
    void setSeen(bool seen); // whether the window is on screen at all
    Q_INVOKABLE void setDocker(bool on);
    Q_INVOKABLE void composeAction(const QString &path, const QString &action);
    Q_INVOKABLE void containerAction(const QString &id, const QString &action);
    Q_INVOKABLE void showLogs(const QString &path, const QString &service = {});
    Q_INVOKABLE void showContainerLogs(const QString &id);
    Q_INVOKABLE void stopLogs();

    // Backups
    Q_INVOKABLE void startReview(const QString &path);
    Q_INVOKABLE void closeReview();
    Q_INVOKABLE void showDiff(const QString &file);
    Q_INVOKABLE void selectFile(const QString &file, bool on);
    Q_INVOKABLE void selectAllFiles(bool on);
    Q_INVOKABLE void commit(const QString &message, bool push, bool anyway = false);
    Q_INVOKABLE void push(const QString &path, bool anyway = false);
    Q_INVOKABLE void createRepo(const QString &path, const QString &name, bool anyway = false);
    Q_INVOKABLE void initGit(const QString &path);
    Q_INVOKABLE void hideFromBackups(const QString &path, bool hide = true);
    Q_INVOKABLE void checkBackups();

    // New project and moving
    Q_INVOKABLE void newProject(const QString &name, const QString &type, const QString &description, bool github);
    Q_INVOKABLE void prepareMove(const QString &path);
    Q_INVOKABLE void startMove(bool leaveLink);
    Q_INVOKABLE void cancelMove();
    Q_INVOKABLE void undoMove();
    Q_INVOKABLE void stopForMove();

    // Deleting: the folder goes to the trash, the repository on GitHub for good.
    Q_INVOKABLE void prepareRemoval(const QString &path, const QString &fullName = {});
    Q_INVOKABLE void startRemoval(bool folder, bool gitHub, const QString &typedName);
    Q_INVOKABLE void cancelRemoval();
    Q_INVOKABLE void stopForRemoval();
    Q_INVOKABLE void allowRemoval(); // asks GitHub for the permission, in a terminal
    Q_INVOKABLE void undoRemoval(const QString &path);

    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void runResult(int row);
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void windowActive(bool active);
    Q_INVOKABLE QVariantMap picture(const QString &key) const;
    Q_INVOKABLE void retranslate();

    // What would be cut off if Vibe closed now; empty when nothing would.
    Q_INVOKABLE QString unfinished() const;

    // For the command line: finds and reads everything once, and waits for it.
    void lookOnce();

    // Another `vibe` was started: come to the front, maybe with a project.
    void raise(const QString &path);

    Store store{};
    GitHub github;
    Systemd systemd;
    Docker docker;
    Pictures pictures;
    AiTools ai;
    Hyprland hyprland;
    Cloner cloner;
    QList<Local> locals;
    void rebuild();
    void setScanned(const QList<scanner::Found> &found, const QString &under = {});
    QString pathOf(const QString &nameOrPath) const;

signals:
    void accountChanged();
    void viewChanged();
    void projectChanged();
    void reviewChanged();
    void moveChanged();
    void removalChanged();
    void removed(const QString &path);
    void logChanged();
    void busyChanged();
    // kind: info, good, bad. action names what the button in it does.
    void notify(const QString &text, const QString &kind, const QString &action, const QString &argument);
    void runQuestion(const QVariantMap &question);
    void pushQuestion(const QVariantMap &question);
    void showPage(const QString &page, const QString &argument);
    void raiseRequested();
    void openSearchItem(const QString &what, const QString &argument);
    void settingChanged(const QString &key, const QVariant &value);
    void created(const QString &path);
    void asked();

private:
    friend class Demo;
    friend class Cli;
    struct Status { QString text; int level = 0; QString action; }; // what is left to do for a project
    const Local *local(const QString &path) const;
    Local *local(const QString &path);
    const Repo *repo(const QString &key) const;
    const Local *primary(const QString &repoKey) const;
    QList<const Local *> clonesOf(const QString &repoKey) const;
    bool isProject(const Local &l) const;
    QString nameOf(const Local &l) const;
    int behind(const Local &l) const;     // -1: GitHub has more, count not known yet
    int unpushedBranches(const Local &l) const;
    int unpushedCommits(const Local &l) const;
    Status statusOf(const Local &l) const;
    Runner::Known knownRun(const Local &l, bool *approved = nullptr) const;
    // The project's own app in the menu, unless the user typed a command instead.
    bool opensDesktop(const Local &l) const;
    bool canOpen(const Local &l) const { return !knownRun(l).kind.isEmpty() || opensDesktop(l); }
    QDateTime lastWorked(const Local &l) const;
    QString pictureKey(const Local &l) const;
    QString collectionOf(const Local &l) const;
    QString deskText(const Local &l) const;
    void touch(const QString &path);
    void scheduleRebuild();
    void scan(const QString &only = {});
    void inspect(const QStringList &paths);
    void inspectAll();
    void afterInspect();
    void watchFiles();
    void requestPictures();
    void saveLocals();
    void checkSsh();
    void rebuildRepos();
    void rebuildProjects();
    void rebuildRunning();
    void rebuildContainers();
    void rebuildBackups();
    void rebuildProject();
    void loadProjectDetails();
    void setBusy(const QString &id, bool on);
    bool isBusy(const QString &id) const { return m_busy.contains(id); }
    // In demo mode says so and returns true: nothing real is touched.
    bool demoOnly();
    void work(const QString &busyId, std::function<backup::Outcome()> job, std::function<void(backup::Outcome)> done);
    QVariantMap containerRow(const Container &c) const;
    QVariantList problemList(const backup::Check &check) const;
    void startThen(const QString &path, const QString &then);
    void openWhenReady(const QString &path, int port);
    void waitForPort(const QString &path, int port, int limitMs, std::function<void(bool)> done);
    void rebuildThreads();
    QJsonArray savedCollections() const;
    // What stands in for the real thing in demo mode: demo.cpp.
    void demoLogs(const QString &path);
    void demoReview(const QString &path);
    void demoDiff(const QString &file);
    void demoMove();
    void demoRemoval();
    void removeFolder(const QString &path, const QStringList &goneRepo);
    void reviewCheck();
    void doPush(const QString &path);

    bool m_demo;
    std::unique_ptr<Launcher> m_launcher;
    Runner m_runner;
    ListModel m_repos, m_projects, m_attention, m_runningList, m_containerList, m_threadList, m_atRisk, m_unconnected, m_safe, m_results;
    LogModel m_logs;
    QVariantMap m_counts, m_hero, m_project, m_review, m_move, m_removal, m_filter;
    QVariantList m_collections, m_busy;
    QStringList m_languages;
    QString m_diskFree, m_projectSort = "worked", m_collection, m_current, m_logPath;
    bool m_scanning = false, m_scanned = false, m_started = false;
    std::shared_ptr<std::atomic<bool>> m_cancel = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> m_moveCancel;
    QThreadPool m_pool;
    QTimer m_rebuild, m_reinspect, m_rescan;
    QSet<QString> m_dirty, m_inspecting;
    QFileSystemWatcher m_watcher;
    QElapsedTimer m_sinceInspect;
    QHash<QString, QList<git::Commit>> m_commits;
    QHash<QString, QList<AiThread>> m_threads;
    QSet<QString> m_threadsLoading;
    QList<QPair<QString, QString>> m_actions; // what each search result does
    QString m_copiedCode;
    bool m_live = false, m_seen = true;
    bool m_sshChecked = false;
    bool m_once = false; // the command line: nothing runs in the background
    QStringList m_selected;
    quint64 m_reviewRound = 0;
    QList<git::Change> m_changes;
    QString m_openAfterScan;
    struct Removed { QString trashed; QStringList goneRepo; QJsonValue run; };
    QHash<QString, Removed> m_removed; // by path, for as long as Vibe is open
    QFileSystemWatcher m_programs;
};
