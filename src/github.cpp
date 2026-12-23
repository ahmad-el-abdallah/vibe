#include "github.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include "util.h"

namespace {

// One query for every repository the user owns or works on, 100 at a time.
// gh follows the pages by itself through $endCursor.
const char *reposQuery = R"(
query($endCursor: String) {
  viewer {
    login
    repositories(first: 100, after: $endCursor, orderBy: {field: PUSHED_AT, direction: DESC},
                 affiliations: [OWNER, COLLABORATOR, ORGANIZATION_MEMBER],
                 ownerAffiliations: [OWNER, COLLABORATOR, ORGANIZATION_MEMBER]) {
      pageInfo { hasNextPage endCursor }
      nodes {
        id nameWithOwner description isPrivate isArchived isFork diskUsage pushedAt url sshUrl
        primaryLanguage { name }
        defaultBranchRef { name target { oid } }
        r0: object(expression: "HEAD:README.md") { oid }
        r1: object(expression: "HEAD:readme.md") { oid }
        r2: object(expression: "HEAD:Readme.md") { oid }
        r3: object(expression: "HEAD:.github/README.md") { oid }
        r4: object(expression: "HEAD:docs/README.md") { oid }
      }
    }
  }
})";
const char *readmeNames[] = {"README.md", "readme.md", "Readme.md", ".github/README.md", "docs/README.md"};

QString cacheFile() { return util::cacheDir() + "/repositories.json"; }

// A name inside a GraphQL string. GitHub's names never need escaping, so
// anything else is refused rather than quoted.
bool plainName(const QString &fullName) {
    static const QRegularExpression name("^[A-Za-z0-9-]+/[A-Za-z0-9._-]+$");
    return name.match(fullName).hasMatch();
}

} // namespace

QJsonObject Repo::toJson() const {
    return {{"id", id}, {"fullName", fullName}, {"description", description}, {"language", language},
            {"defaultBranch", defaultBranch}, {"defaultHead", defaultHead}, {"url", url}, {"sshUrl", sshUrl},
            {"private", isPrivate}, {"archived", archived}, {"fork", fork}, {"sizeKb", sizeKb},
            {"pushed", pushed.toString(Qt::ISODate)}, {"readmePath", readmePath}, {"readmeOid", readmeOid}};
}

Repo Repo::fromJson(const QJsonObject &o) {
    Repo r;
    r.id = o["id"].toString();
    r.fullName = o["fullName"].toString();
    r.owner = r.fullName.section('/', 0, 0);
    r.name = r.fullName.section('/', 1);
    r.description = o["description"].toString();
    r.language = o["language"].toString();
    r.defaultBranch = o["defaultBranch"].toString();
    r.defaultHead = o["defaultHead"].toString();
    r.url = o["url"].toString();
    r.sshUrl = o["sshUrl"].toString();
    r.isPrivate = o["private"].toBool();
    r.archived = o["archived"].toBool();
    r.fork = o["fork"].toBool();
    r.sizeKb = o["sizeKb"].toInteger();
    r.pushed = QDateTime::fromString(o["pushed"].toString(), Qt::ISODate);
    r.readmePath = o["readmePath"].toString();
    r.readmeOid = o["readmeOid"].toString();
    return r;
}

GitHub::GitHub(QObject *parent) : QObject(parent) {}

void GitHub::loadCache() {
    const QJsonObject cache = util::readJson(cacheFile());
    login = cache["login"].toString();
    checked = QDateTime::fromString(cache["checked"].toString(), Qt::ISODate);
    repos.clear();
    for (const QJsonValue &repo : cache["repositories"].toArray())
        repos << Repo::fromJson(repo.toObject());
    const QJsonObject old = cache["renames"].toObject();
    for (auto it = old.begin(); it != old.end(); ++it)
        renames.insert(it.key(), it.value().toString());
    // Shown at once; check() corrects it if the sign-in has gone.
    if (!login.isEmpty() && !proc::find("gh").isEmpty())
        status = Connected;
}

void GitHub::saveCache() {
    QJsonArray list;
    for (const Repo &repo : repos)
        list << repo.toJson();
    QJsonObject old;
    for (auto it = renames.cbegin(); it != renames.cend(); ++it)
        old.insert(it.key(), it.value());
    util::writeJson(cacheFile(), {{"login", login}, {"checked", checked.toString(Qt::ISODate)},
                                  {"repositories", list}, {"renames", old}});
}

QStringList GitHub::parseAccounts(const QString &text, QString *active) {
    // gh 2.40+: "Logged in to github.com account NAME (keyring)" and
    // "- Active account: true"; before that "Logged in to github.com as NAME".
    static const QRegularExpression entry("(Logged in|Failed to log in|Timeout trying to log in) to github\\.com (?:account|as) (\\S+)");
    static const QRegularExpression activeLine("Active account:\\s*(true|false)");
    QStringList accounts;
    QString last;
    bool said = false;
    for (const QString &line : text.split('\n')) {
        if (const auto m = entry.match(line); m.hasMatch()) {
            last = m.captured(1) == "Failed to log in" ? QString() : m.captured(2);
            if (!last.isEmpty())
                accounts << last;
        } else if (const auto a = activeLine.match(line); a.hasMatch()) {
            said = true;
            if (a.captured(1) == "true" && active)
                *active = last;
        }
    }
    if (!said && active && !accounts.isEmpty())
        *active = accounts.first();
    accounts.removeDuplicates();
    return accounts;
}

QString GitHub::parseCode(const QString &output) {
    static const QRegularExpression pattern("one-time code[^\\n]*?\\b([A-Z0-9]{4}-[A-Z0-9]{4})\\b");
    return pattern.match(output).captured(1);
}

bool GitHub::looksOffline(const QString &message) {
    static const QRegularExpression pattern(
        "error connecting to|check your internet connection|no such host|network is unreachable|connection refused|"
        "i/o timeout|timeout trying|temporary failure in name resolution|TLS handshake timeout|no route to host|"
        "could not resolve|server misbehaving",
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(message).hasMatch();
}

void GitHub::check() {
    if (proc::find("gh").isEmpty()) {
        status = Missing;
        version.clear();
        emit changed();
        return;
    }
    proc::start(this, {"gh", {"--version"}, {}, {}, 15000, {}}, [this](const proc::Result &r) {
        static const QRegularExpression number("version (\\S+)");
        version = number.match(r.text()).captured(1);
        emit changed();
    });
    proc::start(this, {"gh", {"auth", "status", "--hostname", "github.com"}, {}, {}, 30000, {}}, [this](const proc::Result &r) {
        // Older versions write this to stderr. It holds a masked token at
        // most, and only the names are kept.
        const QString text = QString::fromUtf8(r.out + "\n" + r.err);
        QString active;
        const QStringList found = parseAccounts(text, &active);
        offline = looksOffline(text);
        if (offline && active.isEmpty())
            active = login;
        if (active.isEmpty()) {
            status = SignedOut;
            accounts.clear();
            emit changed();
            return;
        }
        const bool other = active != login;
        accounts = found.isEmpty() ? QStringList{active} : found;
        status = Connected;
        if (other) {
            login = active;
            repos.clear();
            states.clear();
            checked = {};
            emit reposChanged();
        }
        if (refreshing)
            emit changed();
        else
            refresh(); // says that it changed, too
    });
}

QList<Repo> GitHub::parseRepos(const QByteArray &lines, QString *login) {
    QList<Repo> found;
    for (const QByteArray &line : lines.split('\n')) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.isEmpty())
            continue;
        if (o.contains("login")) {
            if (login)
                *login = o["login"].toString();
            continue;
        }
        Repo r;
        r.id = o["id"].toString();
        r.fullName = o["nameWithOwner"].toString();
        if (!r.fullName.contains('/'))
            continue;
        r.owner = r.fullName.section('/', 0, 0);
        r.name = r.fullName.section('/', 1);
        r.description = o["description"].toString();
        r.isPrivate = o["isPrivate"].toBool();
        r.archived = o["isArchived"].toBool();
        r.fork = o["isFork"].toBool();
        r.sizeKb = o["diskUsage"].toInteger();
        r.pushed = QDateTime::fromString(o["pushedAt"].toString(), Qt::ISODate);
        r.url = o["url"].toString();
        r.sshUrl = o["sshUrl"].toString();
        r.language = o["primaryLanguage"].toObject()["name"].toString();
        const QJsonObject branch = o["defaultBranchRef"].toObject();
        r.defaultBranch = branch["name"].toString();
        r.defaultHead = branch["target"].toObject()["oid"].toString();
        for (int i = 0; i < 5 && r.readmeOid.isEmpty(); ++i) {
            r.readmeOid = o["r" + QString::number(i)].toObject()["oid"].toString();
            r.readmePath = r.readmeOid.isEmpty() ? QString() : QString(readmeNames[i]);
        }
        found << r;
    }
    return found;
}

void GitHub::refresh() {
    if (refreshing || status != Connected)
        return;
    refreshing = true;
    error.clear();
    emit changed();
    proc::start(this, {"gh", {"api", "graphql", "--paginate", "-f", QString("query=") + reposQuery,
                              "--jq", ".data.viewer | {login}, .repositories.nodes[]"}, {}, {}, 180000, {}},
                [this](const proc::Result &r) {
        refreshing = false;
        if (!r.ok()) {
            fail(r);
            return;
        }
        offline = false;
        QString viewer;
        repos = parseRepos(r.out, &viewer);
        if (!viewer.isEmpty())
            login = viewer;
        checked = QDateTime::currentDateTime();
        saveCache();
        emit changed();
        emit reposChanged();
    });
}

void GitHub::fail(const proc::Result &result) {
    const QString message = result.error();
    offline = result.timedOut || looksOffline(QString::fromUtf8(result.err));
    static const QRegularExpression signedOut("gh auth login|HTTP 401|Bad credentials");
    if (!offline && signedOut.match(QString::fromUtf8(result.err)).hasMatch())
        status = SignedOut;
    else
        error = offline ? QString() : message;
    emit changed();
}

void GitHub::signIn() {
    if (signingIn)
        return;
    signingIn = true;
    code.clear();
    signInError.clear();
    m_signInText.clear();
    emit changed();
    // Without a terminal gh prints the code and waits for the approval. The
    // browser is ours to open, so gh gets one that does nothing.
    auto *job = new proc::Job({"gh", {"auth", "login", "--hostname", "github.com", "--web", "--git-protocol", "https"},
                               {}, {}, 0, {{"GH_BROWSER", "true"}, {"BROWSER", "true"}}}, this);
    job->collect = false;
    m_signIn = job;
    auto read = [this](const QByteArray &chunk) {
        if (!code.isEmpty())
            return;
        m_signInText += chunk;
        code = parseCode(QString::fromUtf8(m_signInText));
        if (!code.isEmpty())
            emit changed();
    };
    connect(job, &proc::Job::output, this, read);
    connect(job, &proc::Job::errorOutput, this, [this, read](const QByteArray &chunk) {
        if (!code.isEmpty())
            m_signInText += chunk; // the reason, if this ends badly
        read(chunk);
    });
    connect(job, &proc::Job::done, this, [this](const proc::Result &r) {
        const QString text = QString::fromUtf8(m_signInText);
        signingIn = false;
        code.clear();
        m_signInText.clear();
        if (r.ok()) {
            emit changed();
            check();
            return;
        }
        if (!r.cancelled) {
            if (!r.started)
                signInError = tr("The GitHub CLI could not be started.");
            else if (looksOffline(text))
                signInError = tr("GitHub can't be reached. Check your internet connection and try again.");
            else if (text.contains("expired", Qt::CaseInsensitive))
                signInError = tr("The code expired. Get a new one.");
            else if (text.contains("access_denied") || text.contains("denied", Qt::CaseInsensitive))
                signInError = tr("The sign-in was refused on github.com.");
            else if (text.contains("unknown flag"))
                signInError = tr("This GitHub CLI is too old. Update it and try again.");
            else
                signInError = tr("The sign-in did not finish. Try again.");
        }
        emit changed();
    });
    job->start();
}

void GitHub::cancelSignIn() {
    if (m_signIn)
        m_signIn->cancel();
}

void GitHub::signOut() {
    QStringList args{"auth", "logout", "--hostname", "github.com"};
    if (accounts.size() > 1)
        args << "--user" << login;
    // Older versions ask for a confirmation, and take the answer from stdin.
    proc::start(this, {"gh", args, {}, "y\n", 30000, {}}, [this](const proc::Result &r) {
        if (!r.ok())
            error = r.error();
        login.clear();
        repos.clear();
        states.clear();
        checked = {};
        saveCache();
        emit reposChanged();
        check();
    });
}

void GitHub::switchAccount(const QString &account) {
    proc::start(this, {"gh", {"auth", "switch", "--hostname", "github.com", "--user", account}, {}, {}, 30000, {}},
                [this](const proc::Result &r) {
        if (!r.ok()) {
            error = r.error();
            emit changed();
        }
        check();
    });
}

void GitHub::fetchStates(const QStringList &names) {
    if (status != Connected)
        return;
    for (qsizetype start = 0; start < names.size(); start += 25) {
        const QStringList batch = names.mid(start, 25);
        QString query = "query {";
        for (qsizetype i = 0; i < batch.size(); ++i) {
            if (!plainName(batch[i]))
                continue;
            query += QString(" r%1: repository(owner: \"%2\", name: \"%3\") { nameWithOwner"
                             " refs(refPrefix: \"refs/heads/\", first: 100) { nodes { name target { oid } } }"
                             " pullRequests(states: OPEN) { totalCount } issues(states: OPEN) { totalCount }"
                             " defaultBranchRef { target { ... on Commit { statusCheckRollup { state } } } } }")
                         .arg(i).arg(batch[i].section('/', 0, 0), batch[i].section('/', 1));
        }
        query += " }";
        proc::start(this, {"gh", {"api", "graphql", "-f", "query=" + query}, {}, {}, 60000, {}},
                    [this, batch](const proc::Result &r) {
            // One missing repository makes gh exit 1 while the others are there.
            const QJsonObject data = QJsonDocument::fromJson(r.out).object()["data"].toObject();
            if (data.isEmpty()) {
                if (!r.ok())
                    fail(r);
                return;
            }
            for (qsizetype i = 0; i < batch.size(); ++i) {
                const QJsonObject o = data["r" + QString::number(i)].toObject();
                if (o.isEmpty())
                    continue;
                RemoteState state;
                state.valid = true;
                for (const QJsonValue &ref : o["refs"].toObject()["nodes"].toArray())
                    state.heads.insert(ref["name"].toString(), ref["target"]["oid"].toString());
                state.pullRequests = o["pullRequests"]["totalCount"].toInt();
                state.issues = o["issues"]["totalCount"].toInt();
                const QString checks = o["defaultBranchRef"]["target"]["statusCheckRollup"]["state"].toString();
                state.checks = checks == "SUCCESS" ? "passed" : checks == "FAILURE" || checks == "ERROR" ? "failed"
                               : checks.isEmpty() ? QString() : "running";
                states.insert(batch[i].toLower(), state);
            }
            offline = false;
            emit statesChanged();
        });
    }
}

void GitHub::countBehind(const QString &fullName, const QString &commit, const QString &branch) {
    const QString key = fullName.toLower() + " " + branch + " " + commit;
    if (behind.contains(key) || !plainName(fullName))
        return;
    behind.insert(key, -1); // asked, not known yet
    const QString range = commit + "..." + QString::fromUtf8(QUrl::toPercentEncoding(branch));
    proc::start(this, {"gh", {"api", "repos/" + fullName + "/compare/" + range, "--jq", ".ahead_by"}, {}, {}, 30000, {}},
                [this, key](const proc::Result &r) {
        if (!r.ok())
            return;
        behind.insert(key, r.text().toInt());
        emit statesChanged();
    });
}

void GitHub::remove(const QString &fullName, std::function<void(QString, bool)> done) {
    if (status != Connected || !plainName(fullName)) {
        done(tr("Sign in to GitHub first."), false);
        return;
    }
    // gh itself refuses when private forks of others would go with it.
    proc::start(this, {"gh", {"repo", "delete", "github.com/" + fullName, "--yes"}, {}, {}, 60000, {}},
                [this, fullName, done = std::move(done)](const proc::Result &r) {
        if (!r.ok()) {
            const QString text = QString::fromUtf8(r.err);
            const bool refused = text.contains("delete_repo");
            done(refused ? tr("GitHub has not allowed Vibe to delete repositories yet.")
                 : r.timedOut || looksOffline(text) ? tr("GitHub can't be reached. Check your internet connection and try again.") : r.error(), refused);
            return;
        }
        repos.removeIf([&](const Repo &repo) { return repo.fullName.compare(fullName, Qt::CaseInsensitive) == 0; });
        states.remove(fullName.toLower());
        saveCache();
        done({}, false);
        emit reposChanged();
    });
}

void GitHub::resolveRenames(const QStringList &names) {
    if (status != Connected)
        return;
    QStringList ask;
    for (const QString &name : names)
        if (plainName(name) && !renames.contains(name.toLower()) && !m_pendingRenames.contains(name.toLower()))
            ask << name;
    if (ask.isEmpty())
        return;
    ask = ask.mid(0, 50);
    QString query = "query {";
    for (qsizetype i = 0; i < ask.size(); ++i) {
        m_pendingRenames << ask[i].toLower();
        query += QString(" r%1: repository(owner: \"%2\", name: \"%3\", followRenames: true) { nameWithOwner }")
                     .arg(i).arg(ask[i].section('/', 0, 0), ask[i].section('/', 1));
    }
    proc::start(this, {"gh", {"api", "graphql", "-f", "query=" + query + " }"}, {}, {}, 60000, {}},
                [this, ask](const proc::Result &r) {
        const QJsonObject data = QJsonDocument::fromJson(r.out).object()["data"].toObject();
        bool found = false;
        for (qsizetype i = 0; i < ask.size() && !data.isEmpty(); ++i) {
            const QString now = data["r" + QString::number(i)]["nameWithOwner"].toString();
            renames.insert(ask[i].toLower(), now.isEmpty() ? ask[i] : now);
            found |= !now.isEmpty() && now.compare(ask[i], Qt::CaseInsensitive) != 0;
        }
        if (!data.isEmpty())
            saveCache();
        if (found)
            emit reposChanged();
    });
}

GitHub::Install GitHub::installCommand() {
    const QStringList like = [] {
        QString ids;
        for (const QByteArray &line : util::readFile("/etc/os-release").split('\n'))
            if (line.startsWith("ID=") || line.startsWith("ID_LIKE="))
                ids += " " + QString::fromUtf8(line.mid(line.indexOf('=') + 1)).remove('"');
        return ids.split(' ', Qt::SkipEmptyParts);
    }();
    // The first package manager that is really here; os-release only helps
    // tell openSUSE's and Fedora's apart when both are installed.
    if (!proc::find("pacman").isEmpty())
        return {"sudo pacman -S --needed github-cli"};
    if (!proc::find("apt-get").isEmpty() && !like.contains("fedora"))
        return {"sudo apt-get install -y gh"};
    if (!proc::find("dnf").isEmpty())
        return {"sudo dnf install -y gh"};
    if (!proc::find("zypper").isEmpty())
        return {"sudo zypper install -y gh"};
    if (!proc::find("xbps-install").isEmpty())
        return {"sudo xbps-install -Sy github-cli"};
    if (!proc::find("apk").isEmpty())
        return {"sudo apk add github-cli"};
    return {{}, true};
}
