#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include "proc.h"

// Everything about GitHub goes through its own command line tool, gh. Vibe
// never asks gh for a token, and never keeps gh's sign-in output.
struct Repo {
    QString id, fullName, name, owner, description, language, defaultBranch, defaultHead, url, sshUrl;
    bool isPrivate = false, archived = false, fork = false;
    qint64 sizeKb = 0;
    QDateTime pushed;
    QString readmePath, readmeOid;

    QString key() const { return ("github.com/" + fullName).toLower(); }
    QJsonObject toJson() const;
    static Repo fromJson(const QJsonObject &object);
};

// How GitHub sees a repository that is also on this computer. It comes from
// the API, so it needs no fetch and works when the clone's own remote doesn't.
struct RemoteState {
    QHash<QString, QString> heads; // branch -> commit
    QString checks;                // passed, failed, running or empty
    int pullRequests = 0, issues = 0;
    bool valid = false;
};

class GitHub : public QObject {
    Q_OBJECT
public:
    enum Status { Checking, Missing, SignedOut, Connected };
    Q_ENUM(Status)
    explicit GitHub(QObject *parent = nullptr);

    Status status = Checking;
    QString version, login;
    QStringList accounts;
    bool offline = false;
    bool refreshing = false;
    QString error;
    QList<Repo> repos;
    QDateTime checked;

    // Signing in.
    QString code;          // the one-time code to show, while waiting
    QString signInError;
    bool signingIn = false;

    void loadCache();
    void check();
    void refresh();
    void signIn();
    void cancelSignIn();
    void signOut();
    void switchAccount(const QString &account);

    // The states of these repositories (owner/name), one request for many.
    void fetchStates(const QStringList &fullNames);
    QHash<QString, RemoteState> states; // by lowercased full name
    // How far GitHub's branch is ahead of a commit GitHub already has.
    void countBehind(const QString &fullName, const QString &commit, const QString &branch);
    QHash<QString, int> behind; // "owner/name branch commit" -> commits

    // For good, on GitHub. refused: the sign-in isn't allowed to delete.
    void remove(const QString &fullName, std::function<void(QString error, bool refused)> done);

    // Old names of renamed repositories -> their name now.
    void resolveRenames(const QStringList &fullNames);
    QHash<QString, QString> renames;

    static QStringList parseAccounts(const QString &statusText, QString *active);
    static QString parseCode(const QString &output);
    static bool looksOffline(const QString &message);
    // The lines gh prints for the repository query.
    static QList<Repo> parseRepos(const QByteArray &lines, QString *login);

    struct Install {
        QString display;      // shown to the user
        bool download = false; // no package: the official release instead
    };
    static Install installCommand();

signals:
    void changed();
    void reposChanged();
    void statesChanged();

private:
    void fail(const proc::Result &result);
    void saveCache();
    QPointer<proc::Job> m_signIn;
    QByteArray m_signInText;
    QStringList m_pendingRenames;
};
