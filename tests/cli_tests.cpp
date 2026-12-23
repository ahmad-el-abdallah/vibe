// The command line, as a program without a display. `gh` is a script.
#include <QSignalSpy>

#include "helpers.h"
#include "pictures.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

class CliTests : public QObject {
    Q_OBJECT

    struct Answer { int code; QString out, err; };
    static Answer vibe(const QStringList &args) {
        QProcess process;
        auto environment = QProcessEnvironment::systemEnvironment();
        for (const char *name : {"DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM", "DBUS_SESSION_BUS_ADDRESS"})
            environment.remove(name);
        process.setProcessEnvironment(environment);
        process.start(VIBE_BINARY, args);
        process.waitForFinished(60000);
        return {process.exitCode(), QString::fromUtf8(process.readAllStandardOutput()), QString::fromUtf8(process.readAllStandardError())};
    }
    static QByteArray gh(const TestHome &home) {
        return R"sh(case "$1 $2" in
  "--version "*) echo "gh version 2.106.0 (2026-01-01)";;
  "auth status") echo "  Logged in to github.com account me (keyring)"; echo "  - Active account: true";;
  "api graphql") echo '{"login":"me"}
{"id":"1","nameWithOwner":"me/here","isPrivate":true,"diskUsage":1,"pushedAt":"2026-01-01T00:00:00Z"}
{"id":"2","nameWithOwner":"me/away","isPrivate":false,"diskUsage":1,"pushedAt":"2026-01-01T00:00:00Z"}';;
  "repo clone") git clone -q ')sh" + home.path("remote").toUtf8() + R"sh(' "$4";;
esac
)sh";
    }

private slots:
    void helpAndVersion() {
        QCOMPARE(vibe({"--version"}).out, QString("vibe " VIBE_VERSION "\n"));
        QVERIFY(vibe({"help"}).out.contains("vibe clone <repo>"));
        QCOMPARE(vibe({"nonsense"}).code, 2);
        QCOMPARE(vibe({"clone"}).code, 1);
        const Answer window = vibe({});
        QCOMPARE(window.code, 1);
        QVERIFY(window.err.contains("no display"));
    }

    void listsAndClones() {
        TestHome home;
        home.program("gh", gh(home));
        repository(home.path("remote"));
        repository(home.path("Vibe/here"), "git@github.com:me/here.git");
        auto rows = [] { return QJsonDocument::fromJson(vibe({"list", "--json"}).out.toUtf8()).array(); };
        QJsonArray list = rows();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0)["name"].toString(), QString("here"));
        QCOMPARE(list.at(0)["status"].toString(), QString("vibe"));
        QCOMPARE(list.at(0)["path"].toString(), home.path("Vibe/here"));
        QCOMPARE(list.at(1)["status"].toString(), QString("missing"));
        QVERIFY(vibe({"list"}).out.contains("not cloned"));

        const Answer cloned = vibe({"clone", "away"});
        QCOMPARE(cloned.code, 0);
        QVERIFY(QFileInfo::exists(home.path("Vibe/away/README.md")));
        QVERIFY(vibe({"clone", "nothing-like-it"}).code == 1);
        write(home.path("Vibe/taken/file"), "mine");
        QCOMPARE(vibe({"clone", "other/taken"}).code, 1);
        QCOMPARE(read(home.path("Vibe/taken/file")), QByteArray("mine"));
    }

    // Qt aborts when an SVG with text is drawn without a window system, as the commands run.
    void theCommandsReadNoPictures() {
        TestHome home;
        write(home.path("p/README.md"), "![logo](logo.svg)");
        write(home.path("p/logo.svg"), "<svg xmlns='http://www.w3.org/2000/svg' width='90' height='30'><text x='5' y='20'>here</text></svg>");
        Pictures pictures;
        QSignalSpy ready(&pictures, &Pictures::ready);
        pictures.request({home.path("p"), home.path("p"), {}, {}, {}});
        QVERIFY(!ready.wait(700));
    }

    void doctorSaysWhatIsMissing() {
        TestHome home;
        home.program("gh", "[ \"$1\" = --version ] && echo 'gh version 2.106.0 (x)'; [ \"$1\" = --version ]\n");
        const Answer answer = vibe({"doctor", "--json"});
        QCOMPARE(answer.code, 1);
        const QJsonObject result = QJsonDocument::fromJson(answer.out.toUtf8()).object();
        QCOMPARE(result["ok"].toBool(true), false);
        QHash<QString, QString> states;
        for (const QJsonValue &check : result["checks"].toArray())
            states.insert(check["id"].toString(), check["state"].toString());
        QCOMPARE(states["git"], QString("ok"));
        QCOMPARE(states["gh"], QString("ok"));
        QCOMPARE(states["account"], QString("failed"));
    }

    void aNewCommandIsNeverRunUnasked() {
        TestHome home;
        home.program("gh", "exit 1\n");
        write(home.path("Vibe/app/package.json"), R"({"scripts":{"dev":"touch ran"}})");
        repository(home.path("Vibe/app"));
        const Answer answer = vibe({"start", "app"});
        QCOMPARE(answer.code, 1);
        QVERIFY(answer.err.contains("npm run dev") && answer.err.contains("--yes"));
        QVERIFY(!QFileInfo::exists(home.path("Vibe/app/ran")));
    }
};

QTEST_GUILESS_MAIN(CliTests)
#include "cli_tests.moc"
