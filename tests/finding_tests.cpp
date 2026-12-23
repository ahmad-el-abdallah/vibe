// Finding things: clones and their repositories, README pictures, how a
// project runs, and secrets.
#include "helpers.h"

#include <QImage>
#include <QBuffer>

#include "aitools.h"
#include "detect.h"
#include "docker.h"
#include "github.h"
#include "launcher.h"
#include "matcher.h"
#include "models.h"
#include "pictures.h"
#include "readme.h"
#include "redact.h"
#include "remoteurl.h"
#include "scanner.h"
#include "util.h"

namespace {
Repo repo(const QString &fullName) {
    Repo r;
    r.fullName = fullName;
    r.owner = fullName.section('/', 0, 0);
    r.name = fullName.section('/', 1);
    return r;
}
} // namespace

class FindingTests : public QObject {
    Q_OBJECT

private slots:
    void remoteAddresses_data() {
        QTest::addColumn<QString>("address");
        QTest::addColumn<QString>("key");
        QTest::newRow("https") << "https://github.com/Owner/Name" << "github.com/owner/name";
        QTest::newRow("https .git") << "https://github.com/owner/name.git" << "github.com/owner/name";
        QTest::newRow("trailing slash") << "https://github.com/owner/name/" << "github.com/owner/name";
        QTest::newRow("with a password") << "https://me:secret@github.com/owner/name.git" << "github.com/owner/name";
        QTest::newRow("scp") << "git@github.com:owner/name.git" << "github.com/owner/name";
        QTest::newRow("scp, no user") << "github.com:owner/name" << "github.com/owner/name";
        QTest::newRow("ssh") << "ssh://git@github.com/owner/name.git" << "github.com/owner/name";
        QTest::newRow("ssh over 443") << "ssh://git@ssh.github.com:443/owner/name.git" << "github.com/owner/name";
        QTest::newRow("alias") << "git@work:owner/name.git" << "github.com/owner/name";
        QTest::newRow("dots in the name") << "https://github.com/owner/name.github.io" << "github.com/owner/name.github.io";
        QTest::newRow("another host") << "https://gitlab.com/group/sub/name.git" << "gitlab.com/group/sub/name";
        QTest::newRow("a folder") << "/srv/git/name.git" << "";
        QTest::newRow("a file address") << "file:///srv/git/owner/name.git" << "";
        QTest::newRow("only an owner") << "https://github.com/owner" << "";
        QTest::newRow("nothing") << "" << "";
    }
    void remoteAddresses() {
        QFETCH(QString, address);
        QFETCH(QString, key);
        const auto url = RemoteUrl::parse(address, "Host work\n  HostName github.com\n  User git\n");
        QCOMPARE(url ? url->key() : QString(), key);
        if (url)
            QVERIFY(!url->key().contains("secret") && !url->fullName().contains("secret"));
    }

    void findsEveryKindOfClone() {
        TestHome home;
        // Another remote than origin, an ssh address, and two clones of one.
        repository(home.path("Vibe/fork/src"), "https://github.com/someone/fork.git");
        runGit(home.path("Vibe/fork/src"), {"remote", "add", "plus", "https://github.com/Me/Fork-Plus.git"});
        repository(home.path("Documents/tool"), "git@github.com:me/tool.git");
        repository(home.path("Vibe/tool"), "https://github.com/me/tool");
        runGit(home.path("Vibe/tool"), {"worktree", "add", "-q", home.path("work/tool-idea"), "-b", "idea"});
        // Renamed on GitHub since it was cloned.
        repository(home.path("Vibe/old"), "https://github.com/me/old-name");
        // The same name as a repository, but no git.
        write(home.path("projects/ghost/README.md"), "nothing");
        // Places that are never looked into.
        repository(home.path("Vibe/tool/node_modules/dep"), "https://github.com/me/hidden");
        repository(home.path(".cargo/registry/x"), "https://github.com/me/hidden");
        repository(home.path(".local/share/x"), "https://github.com/me/hidden");

        const auto found = scanner::scan({home.path()});
        QStringList paths;
        for (const auto &one : found)
            paths << one.location.path;
        const QList<Repo> repos{repo("me/fork-plus"), repo("me/tool"), repo("me/new-name"), repo("me/ghost"), repo("me/hidden")};

        auto result = matcher::match(repos, found, home.path("Vibe"));
        auto pathsOf = [&](const QString &name) {
            QStringList list;
            for (int i : result.clones.value("github.com/me/" + name))
                list << paths[i];
            return list;
        };
        QCOMPARE(pathsOf("fork-plus"), QStringList{home.path("Vibe/fork/src")});
        QCOMPARE(pathsOf("tool"), (QStringList{home.path("Vibe/tool"), home.path("Documents/tool"), home.path("work/tool-idea")}));
        QVERIFY(pathsOf("ghost").isEmpty());
        QVERIFY(pathsOf("hidden").isEmpty());
        QVERIFY(result.unknown.contains("me/old-name"));
        QVERIFY(pathsOf("new-name").isEmpty());

        result = matcher::match(repos, found, home.path("Vibe"), {{"me/old-name", "me/new-name"}});
        QCOMPARE(pathsOf("new-name"), QStringList{home.path("Vibe/old")});
    }

    void findsSubmodules() {
        TestHome home;
        repository(home.path("library"), "https://github.com/me/library");
        repository(home.path("Vibe/app"), "https://github.com/me/app");
        runGit(home.path("Vibe/app"), {"submodule", "--quiet", "add", home.path("library"), "vendor/library"});
        const auto at = git::locate(home.path("Vibe/app/vendor/library"));
        QVERIFY(at);
        QCOMPARE(int(at->kind), int(git::Location::Submodule));
        QCOMPARE(git::remotes(at->commonDir).value(0).url, home.path("library"));
    }

    void readmePictures_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("first");
        QTest::newRow("markdown") << "# A\n![Icon](docs/icon.svg)\n![Shot](shot.png)" << "docs/icon.svg";
        QTest::newRow("html comes first") << "<p align=center><img width=96 src='icon.png'></p>\n![Shot](shot.png)" << "icon.png";
        QTest::newRow("badges are skipped") << "[![CI](https://github.com/a/b/actions/workflows/ci.yml/badge.svg)](x) ![v](https://img.shields.io/badge/v-1-green)\n![Shot](shot.png)" << "shot.png";
        QTest::newRow("generated banners") << "![x](https://capsule-render.vercel.app/api?text=A)\n<img src=\"https://readme-typing-svg.demolab.com?lines=A\">\n![](real.png)" << "real.png";
        QTest::newRow("a badge in the repository") << "![b](docs/badge-ci.svg)\n![](real.png)" << "real.png";
        QTest::newRow("reference") << "![Logo][logo]\n\n[logo]: assets/logo.png \"Logo\"" << "assets/logo.png";
        QTest::newRow("title and brackets") << "![x](<my picture.png> \"A title\")" << "my picture.png";
        QTest::newRow("not in code") << "```\n![x](code.png)\n```\n`![y](inline.png)`\n<!-- ![z](hidden.png) -->\n![](real.png)" << "real.png";
        QTest::newRow("none") << "# Only words\n[a link](x.png)" << "";
    }
    void readmePictures() {
        QFETCH(QString, text);
        QFETCH(QString, first);
        QString found;
        for (const auto &image : readme::images(text))
            if (!readme::generated(image.source)) {
                found = image.source;
                break;
            }
        QCOMPARE(found, first);
    }

    void picturesOnlyComeFromTheRepositoryOrGitHub() {
        QVERIFY(!readme::place("../../../etc/passwd", "README.md", "a/b").valid());
        QCOMPARE(readme::place("../img/a.png?raw=true", "docs/README.md", "a/b").path, QString("img/a.png"));
        QCOMPARE(readme::place("https://github.com/A/b/blob/main/img/a.png?raw=true", "README.md", "a/B").path, QString("img/a.png"));
        QCOMPARE(readme::place("https://raw.githubusercontent.com/a/b/refs/heads/main/a.png", "README.md", "a/b").path, QString("a.png"));
        QVERIFY(!readme::place("https://github.com/user-attachments/assets/1", "README.md", "a/b").url.isEmpty());
        QVERIFY(!readme::place("https://example.com/a.png", "README.md", "a/b").valid());
        QVERIFY(!readme::place("http://github.com/a.png", "README.md", "a/b").valid());
        QVERIFY(!readme::githubHost("https://github.com.example.com/a.png"));
        QVERIFY(!readme::githubHost("https://me@github.com/a.png"));
    }

    void anSvgQtCantDrawIsNoPicture() {
        const QByteArray head = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'>";
        QVERIFY(readme::svgSupported(head + "<rect width='10' height='10' fill='red'/></svg>"));
        QVERIFY(!readme::svgSupported(head + "<foreignObject><p>x</p></foreignObject></svg>"));
        QVERIFY(!readme::svgSupported(head + "<style>@keyframes a{}</style><rect width='1' height='1'/></svg>"));
        QVERIFY(!readme::svgSupported(head + "<rect fill='var(--x)' width='1' height='1'/></svg>"));
        QVERIFY(!readme::svgSupported(head + "<image href='http://example.com/a.png'/></svg>"));
        QVERIFY(!readme::svgSupported("<svg><rect></svg>"));
        QVERIFY(!readme::svgSupported("not an image"));
    }

    void aLinkCantShowFilesFromOutside() {
        TestHome home;
        QImage image(40, 40, QImage::Format_RGB32);
        image.fill(Qt::red);
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        write(home.path("private.png"), buffer.data());
        write(home.path("Vibe/app/README.md"), "![x](leak.png)");
        QVERIFY(QFile::link(home.path("private.png"), home.path("Vibe/app/leak.png")));
        QVERIFY(Pictures::readLocal(home.path("Vibe/app")).oid.isEmpty());

        write(home.path("Vibe/good/README.md"), "![x](a.png)");
        write(home.path("Vibe/good/a.png"), buffer.data());
        const auto info = Pictures::readLocal(home.path("Vibe/good"));
        QCOMPARE(info.oid, runGit(home.path(), {"hash-object", home.path("private.png")}));
        QVERIFY(info.tint.red() > 200 && info.tint.green() < 40);
    }

    void findsHowAProjectRuns() {
        TestHome home;
        write(home.path("a/compose.yaml"), "services:\n  web:\n    image: nginx:alpine\n    ports:\n      - \"127.0.0.1:8080:80\"\n  db:\n    image: postgres:16\nvolumes:\n  data:\n");
        auto project = detect::inspect(home.path("a"));
        QCOMPARE(project.runs.value(0).kind, QString("compose"));
        QCOMPARE(project.services.size(), 2);
        QCOMPARE(project.services[0].ports, QStringList{"8080"});

        write(home.path("b/package.json"), R"({"name":"b","scripts":{"dev":"vite"}})");
        project = detect::inspect(home.path("b"));
        QCOMPARE(project.runs.value(0).kind, QString("command"));
        QVERIFY(project.runs.value(0).command.contains("npm run dev"));

        write(home.path("c/board.kicad_pcb"), "x");
        write(home.path("c/board.kicad_pro"), "{}");
        QCOMPARE(detect::inspect(home.path("c")).collection, QString("boards"));
        QVERIFY(detect::inspect(home.path("c")).runs.isEmpty());

        QCOMPARE(detect::hostPort("127.0.0.1:5432:5432/tcp"), QString("5432"));
        QCOMPARE(detect::hostPort("8080:80"), QString("8080"));
    }

    void hidesSecretsBeforeAnAiToolSeesThem() {
        const QString token = "ghp_" + QString(36, 'a');
        const QString log = "login with " + token + "\nDB_PASSWORD=hunter2hunter2\n"
                            "postgres://app:s3cretpw@db:5432/x\nAuthorization: Bearer abcdef1234567890abcdef\n"
                            "{\"api_key\": \"q1w2e3r4t5\"}\nGET /library 200";
        const QString safe = redact::hide(log);
        for (const QString &secret : {token, QString("hunter2"), QString("s3cretpw"), QString("abcdef1234567890"), QString("q1w2e3r4t5")})
            QVERIFY2(!safe.contains(secret), qPrintable(secret));
        QVERIFY(safe.contains("GET /library 200") && safe.contains("postgres://app:") && safe.contains("DB_PASSWORD="));
    }

    void findsSecretsButNotPlaceholders() {
        QCOMPARE(redact::find("a\nkey = \"ghp_" + QString(36, 'b') + "\"").value(0).line, 2);
        QCOMPARE(redact::find("password = \"c0rrect-horse-9\"").size(), 1);
        for (const char *fine : {"password = os.environ[\"DB_PASSWORD\"]", "PASSWORD=${DB_PASSWORD}", "token: changeme", "password = input(\"Password\")", "secret = get_secret()"})
            QVERIFY2(redact::find(fine).isEmpty(), fine);
        QVERIFY(redact::secretFile("config/.env"));
        QVERIFY(redact::secretFile("server.pem"));
        QVERIFY(!redact::secretFile(".env.example"));
        QCOMPARE(redact::unwantedFolder("web/node_modules/x/index.js"), QString("node_modules"));
    }

    void readsGh() {
        QString active;
        QCOMPARE(GitHub::parseAccounts("github.com\n  ✓ Logged in to github.com account one (keyring)\n  - Active account: false\n"
                                       "  ✓ Logged in to github.com account two (keyring)\n  - Active account: true\n", &active),
                 (QStringList{"one", "two"}));
        QCOMPARE(active, QString("two"));
        active.clear();
        QCOMPARE(GitHub::parseAccounts("  ✓ Logged in to github.com as old (/home/x)\n", &active), QStringList{"old"}); // gh 2.23
        QCOMPARE(active, QString("old"));
        QCOMPARE(GitHub::parseCode("! First copy your one-time code: AB12-CD34\nOpen this URL"), QString("AB12-CD34"));
        QVERIFY(GitHub::parseCode("nothing here").isEmpty());
        QVERIFY(GitHub::looksOffline("error connecting to api.github.com"));

        QString login;
        const auto repos = GitHub::parseRepos("{\"login\":\"me\"}\n" R"({"id":"1","nameWithOwner":"me/<b>x</b>","isPrivate":true,"diskUsage":5,"pushedAt":"2026-01-02T03:04:05Z","primaryLanguage":null,"defaultBranchRef":null})" "\nnot json\n", &login);
        QCOMPARE(login, QString("me"));
        QCOMPARE(repos.size(), 1);
        QVERIFY(repos[0].isPrivate);
        QCOMPARE(repos[0].name, QString("<b>x</b>")); // shown as text, never as HTML
    }

    void readsDocker() {
        const auto list = Docker::parseInspect(R"([{"Id":"abc","Name":"/app-web-1","State":{"Status":"running","StartedAt":"2026-01-01T00:00:00Z","Health":{"Status":"healthy"}},
            "Config":{"Image":"nginx","Labels":{"com.docker.compose.project":"app","com.docker.compose.service":"web","com.docker.compose.project.working_dir":"/srv/app"}},
            "NetworkSettings":{"Ports":{"80/tcp":[{"HostIp":"0.0.0.0","HostPort":"8080"},{"HostIp":"::","HostPort":"8080"}],"443/tcp":null}},
            "Mounts":[{"Type":"bind","Source":"/srv/app/data"},{"Type":"volume","Source":"/var/lib/docker/x"}]}])");
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].service, QString("web"));
        QCOMPARE(list[0].ports, QStringList{"8080"});
        QVERIFY(list[0].running() && list[0].mounts.contains("/srv/app/data"));
        QCOMPARE(Docker::parseSize("1.5GiB"), qint64(1.5 * 1024 * 1024 * 1024));
        // Volumes hold data: no action may ever remove one.
        for (const char *action : {"up", "stop", "restart", "rebuild", "down", "anything"}) {
            const QStringList args = Docker::composeArguments(action);
            QVERIFY(!args.contains("-v") && !args.contains("--volumes") && !args.contains("down") && !args.contains("rm"));
        }
    }

    void readsLogs() {
        auto line = LogModel::parse("web-1  | 2026-01-02T03:04:05.123456789Z ImportError: no", LogModel::Compose);
        QCOMPARE(line.service, QString("web"));
        QCOMPARE(line.text, QString("ImportError: no"));
        QCOMPARE(line.level, 2);
        QCOMPARE(LogModel::levelOf("all fine, 0 errors"), 0);

        LogModel model;
        QList<LogModel::Line> many;
        for (int i = 0; i < LogModel::maxLines + 500; ++i)
            many << LogModel::Line{"", i % 2 ? "a" : "b", QString("line %1").arg(i), 0};
        model.append(many);
        QCOMPARE(model.rowCountNow(), LogModel::maxLines); // a limited number, the newest
        model.setService("a");
        QCOMPARE(model.rowCountNow(), LogModel::maxLines / 2);
        model.setSearch(QString("line %1").arg(LogModel::maxLines + 499));
        QCOMPARE(model.rowCountNow(), 1);
    }

    void aToolsArgumentsAreNeverAShellLine() {
        const QString message = "$(touch /tmp/x); `id` \"quoted\"";
        for (const char *tool : {"claude", "codex", "opencode"})
            QVERIFY(AiTools::terminalArguments(tool, message).contains(message));
        QCOMPARE(util::shellQuote("it's $HOME"), QString("'it'\\''s $HOME'"));
        QVERIFY(!util::validFolderName("../x") && !util::validFolderName("") && !util::validFolderName(".") && !util::validFolderName("a/b"));
        QVERIFY(util::validFolderName("my-project.v2"));
    }

    void picksAFreeWorkspace() {
        const QList<Hyprland::Window> windows{{"0x1", "a", 1, {}}, {"0x2", "b", 2, {}}, {"0x3", "c", 4, {}}};
        QCOMPARE(Hyprland::freeWorkspace(windows, 0, 1), 3);
        QCOMPARE(Hyprland::freeWorkspace(windows, 7, 1), 7);
        QCOMPARE(Hyprland::freeWorkspace(windows, 4, 1), 3);
    }
};

QTEST_MAIN(FindingTests)
#include "finding_tests.moc"
