// The window itself, in demo mode, and what it follows: theme and language.
#include "helpers.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QClipboard>

#include "backend.h"
#include "demo.h"
#include "theme.h"
#include "translator.h"

namespace {

int lines(const QString &path) { return read(path).count('\n'); }

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    script(command, "echo >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8() + "/response.json'\n");
    return command;
}

QJsonObject readCatalog(const QString &path) { return QJsonDocument::fromJson(read(path)).object(); }

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// The first visible item that has this text or accessible name.
QQuickItem *withText(QQuickItem *from, const QString &text) {
    if (!from->isVisible())
        return nullptr;
    const auto *meta = from->metaObject();
    if (meta->indexOfProperty("text") >= 0 && from->property("text").toString() == text)
        return from;
    for (auto *child : from->childItems())
        if (auto *found = withText(child, text))
            return found;
    return nullptr;
}

// The whole program as main() puts it together, on invented projects.
struct Window {
    QTemporaryDir dir;
    Translator translator{dir.path() + "/language"};
    Theme theme{dir.path()};
    Backend backend{true, nullptr, new Launcher};
    QQmlApplicationEngine engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;

    explicit Window(const QString &page = {}, int count = -1, const QByteArray &language = {}) {
        if (!language.isEmpty())
            write(dir.path() + "/language", language + "\n");
        else
            write(dir.path() + "/language", "en\n");
        QTest::qWait(150);
        QCoreApplication::installTranslator(&translator);
        Demo::fill(backend, count, page);
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.addImageProvider("picture", new PictureProvider);
        engine.addImageProvider("icon", new IconProvider);
        QQmlContext *context = engine.rootContext();
        context->setContextProperty("translator", &translator);
        context->setContextProperty("theme", &theme);
        context->setContextProperty("backend", &backend);
        context->setContextProperty("monoFont", "monospace");
        context->setContextProperty("startPage", page);
        engine.load(QUrl("qrc:/qml/Main.qml"));
        window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (window) {
            window->requestActivate();
            (void)QTest::qWaitForWindowActive(window);
        }
    }
    ~Window() {
        QCoreApplication::removeTranslator(&translator);
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
    }
    // Every text that is shown stays inside the window, from side to side.
    QStringList outside() const { QStringList found; collectOutside(window->contentItem(), found); return found; }
    void collectOutside(QQuickItem *item, QStringList &found) const {
        if (!item->isVisible() || item->opacity() == 0)
            return;
        const QString text = item->property("text").toString();
        if (!text.isEmpty() && item->width() > 0) {
            const qreal left = item->mapToScene({0, 0}).x(), right = item->mapToScene({item->width(), 0}).x();
            if (left < -1 || right > window->width() + 1)
                found << QString("%1: \"%2\" from %3 to %4").arg(page(), text.left(40)).arg(left).arg(right);
        }
        for (QQuickItem *child : item->childItems())
            collectOutside(child, found);
    }
    QString page() const { return window->property("page").toString(); }
    QQuickItem *find(const QString &text) const { return withText(window->contentItem(), text); }
    bool click(const QString &text) const {
        QQuickItem *item = find(text);
        if (!item)
            return false;
        QTest::mouseClick(window, Qt::LeftButton, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
        return true;
    }
    void type(const QString &text) const {
        for (const QChar c : text)
            QTest::keyClick(window, c.toLatin1());
    }
};

} // namespace

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Basic");
        QStandardPaths::setTestModeEnabled(true);
        qputenv("VIBE_HOME", m_home.path().toUtf8());
        // Nothing on this desktop is asked or followed.
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
    }

    void themeHasItsOwnPalettes() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        for (bool light : {false, true}) {
            theme.setLight(light);
            QCOMPARE(theme.light(), light);
            for (const QColor &text : {theme.foreground(), theme.body(), theme.dim(), theme.good(), theme.warning(), theme.bad()})
                for (const QColor &ground : {theme.background(), theme.panel(), theme.side()})
                    QVERIFY2(Theme::contrast(text, ground) >= 4.5, qPrintable(text.name() + " on " + ground.name() + (light ? " light" : " dark")));
            QVERIFY(Theme::contrast(theme.accentForeground(), theme.accent()) >= 4.5);
            QVERIFY(Theme::contrast(theme.foreground(), theme.button()) >= 4.5);
        }
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // bin/i18n keeps en.json in step with the sources; running it again
        // must change nothing.
        QTemporaryDir copy;
        QProcess process;
        process.start("cp", {"-r", VIBE_SOURCE_DIR "/src", VIBE_SOURCE_DIR "/bin", copy.path()});
        QVERIFY(process.waitForFinished() && process.exitCode() == 0);
        process.start("python3", {copy.filePath("bin/i18n")});
        QVERIFY(process.waitForFinished() && process.exitCode() == 0);
        for (const QString &file : QDir(VIBE_SOURCE_DIR "/src/i18n").entryList({"*.json"}))
            QVERIFY2(read(copy.filePath("src/i18n/" + file)) == read(QString(VIBE_SOURCE_DIR "/src/i18n/") + file), qPrintable(file + " is out of step: run bin/i18n"));
        const QJsonObject english = readCatalog(VIBE_SOURCE_DIR "/src/i18n/en.json");
        QVERIFY(english.size() > 400);
        for (auto it = english.begin(); it != english.end(); ++it)
            QCOMPARE(it.value().isObject() ? it.value().toObject()["other"].toString() : it.value().toString(), it.key());
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QString(VIBE_SOURCE_DIR "/src/i18n");
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.erase(std::remove_if(needed.begin(), needed.end(), [&](const QString &p) { return p.endsWith('n') && !has.contains(p); }), needed.end());
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void everyPageLoadsAtEverySize_data() {
        QTest::addColumn<int>("count");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QByteArray>("language");
        QTest::newRow("no repositories") << 0 << QSize(1440, 960) << QByteArray();
        QTest::newRow("one") << 1 << QSize(900, 600) << QByteArray();
        QTest::newRow("usual") << -1 << QSize(1440, 960) << QByteArray();
        QTest::newRow("small window") << 13 << QSize(900, 600) << QByteArray();
        QTest::newRow("small window, long words") << 13 << QSize(900, 600) << QByteArray("de");
        QTest::newRow("smallest window, right to left") << 13 << QSize(900, 600) << QByteArray("ar");
        QTest::newRow("300, 4K") << 300 << QSize(3840, 2160) << QByteArray();
        QTest::newRow("right to left") << -1 << QSize(1200, 800) << QByteArray("ar");
    }
    void everyPageLoadsAtEverySize() {
        QFETCH(int, count);
        QFETCH(QSize, size);
        QFETCH(QByteArray, language);
        Window w({}, count, language);
        QVERIFY(w.window);
        w.window->resize(size);
        for (int i = 0; i < 7; ++i) {
            QTest::keyClick(w.window, Qt::Key(Qt::Key_1 + i), Qt::ControlModifier);
            QTest::qWait(60);
            QVERIFY2(w.outside().isEmpty(), qPrintable(w.outside().join('\n')));
        }
        QCOMPARE(w.page(), QString("backups"));
        QTest::keyClick(w.window, Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(w.page(), QString("settings"));
        if (count != 0) {
            emit w.backend.showPage("project", w.backend.hero()["path"].toString());
            QCOMPARE(w.page(), QString("project"));
            QTest::qWait(100);
            QVERIFY2(w.outside().isEmpty(), qPrintable(w.outside().join('\n')));
        }
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void projectsStartAtTheTop() {
        Window w;
        w.window->resize(900, 600);
        QTRY_VERIFY(w.find("Start working"));
        QTest::qWait(200);
        const qreal picture = w.find("Start working")->mapToScene({0, 0}).y();
        QVERIFY2(picture > 120 && picture < 260, qPrintable(QString::number(picture)));
    }
    void everyQuestionOpens_data() {
        QTest::addColumn<QString>("page");
        for (const char *sheet : {"NewProjectSheet", "CloneAllSheet", "ShortcutsSheet", "SignOutSheet", "SignInSheet", "StopAllSheet", "AskLogSheet",
                                  "CollectionSheet", "DockerSheet", "CreateRepoSheet", "HttpsSheet", "MoveSheet", "DeleteSheet", "CloneSheet"})
            QTest::newRow(sheet) << QString(sheet);
        QTest::newRow("install gh") << "setup:install";
        QTest::newRow("sign in") << "setup:code";
        QTest::newRow("review") << "review:" + m_home.path() + "/Vibe/harbor";
    }
    void everyQuestionOpens() {
        QFETCH(QString, page);
        Window w(page.endsWith("Sheet") && page != "ShortcutsSheet" ? page + ":" + m_home.path() + "/projects/dotfiles" : page);
        QVERIFY(w.window);
        QTest::qWait(250);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        if (page == "setup:install")
            QVERIFY(w.find("Install the GitHub CLI"));
        if (page == "setup:code")
            QVERIFY(w.find("WXYZ-1234"));
        if (page.startsWith("review"))
            QVERIFY(w.find("No passwords or keys found in these files"));
    }

    void theKeyboardReachesEverything() {
        Window w;
        QVERIFY(w.window);
        // Search opens a project.
        QTest::keyClick(w.window, Qt::Key_K, Qt::ControlModifier);
        QTest::qWait(150);
        w.type("kettle");
        QTRY_VERIFY(w.backend.results()->count() > 0);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.page(), QString("project"));
        QCOMPARE(w.backend.project()["name"].toString(), QString("kettle"));
        QTRY_VERIFY(w.find("Desk"));
        // Tab goes on to something that shows it has the focus.
        QTest::qWait(150);
        QSet<QQuickItem *> visited;
        for (int i = 0; i < 12; ++i) {
            QTest::keyClick(w.window, Qt::Key_Tab);
            if (QQuickItem *item = w.window->activeFocusItem())
                visited << item;
        }
        QVERIFY(visited.size() >= 8);
        w.window->contentItem()->forceActiveFocus();
        QTest::keyClick(w.window, Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(w.page(), QString("projects"));
        // The filter on the GitHub page.
        QTest::keyClick(w.window, Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(w.page(), QString("github"));
        const int all = w.backend.repos()->count();
        QTest::qWait(100);
        QTest::keyClick(w.window, Qt::Key_Slash);
        w.type("har");
        QTRY_VERIFY(w.backend.repos()->count() < all);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theDemoChangesNothing() {
        Window w("projects");
        QVERIFY(w.window);
        QStringList told;
        connect(&w.backend, &Backend::notify, this, [&](const QString &text) { told << text; });
        const QString path = w.backend.hero()["path"].toString();
        w.backend.openTerminal(path);
        w.backend.push(path);
        w.backend.startProject(path);
        w.backend.setDocker(false);
        w.backend.clone("vibe-demo/old-portfolio");
        w.backend.newProject("x", "web", {}, true);
        QTest::qWait(200);
        QVERIFY(told.contains("This is the demo, so nothing on your computer changed"));
        QVERIFY(QDir(m_home.path()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
    }

    void buttonsAnswerTheMouse() {
        Window w("github");
        QVERIFY(w.window);
        QTest::qWait(200);
        QVERIFY(w.click("Not cloned"));
        QTRY_COMPARE(w.backend.repoFilter()["tab"].toString(), QString("missing"));
        QVERIFY(w.click("New project"));
        QTRY_VERIFY(w.find("Also create a private repository on GitHub"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTRY_VERIFY(!w.find("Also create a private repository on GitHub"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    // On GitHub it is for good: only with the name typed out.
    void deletingOnGitHubAsksForTheName() {
        Window w("DeleteSheet:vibe-demo/old-portfolio");
        QVERIFY(w.window);
        QTRY_VERIFY(w.find("Type old-portfolio to delete it on GitHub"));
        QVERIFY(!w.find("Move the folder to the trash"));
        QQuickItem *button = w.find("Delete");
        QVERIFY(button && !button->isEnabled());
        w.type("old-portfoli");
        QTest::qWait(50);
        QVERIFY(!button->isEnabled());
        w.type("o");
        QTRY_VERIFY(button->isEnabled());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTRY_VERIFY(!w.find("Type old-portfolio to delete it on GitHub"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    // Without a command there is a place to write one, and nothing to start.
    void onlyWhatRunsCanBeStarted() {
        Window w;
        QVERIFY(w.window);
        QString without, with;
        for (int i = 0; i < w.backend.projects()->count(); ++i) {
            const QVariantMap p = w.backend.projects()->get(i);
            if (!p["running"].toBool() && !p["crashed"].toBool())
                (p["canOpen"].toBool() ? with : without) = p["path"].toString();
        }
        QVERIFY(!without.isEmpty() && !with.isEmpty());
        QMetaObject::invokeMethod(w.window, "go", Q_ARG(QVariant, "project"), Q_ARG(QVariant, without));
        QTRY_VERIFY(w.find("Vibe knows no command that runs this project. If it has one, write it here."));
        for (const char *text : {"Start", "Open app", "Logs"})
            if (QQuickItem *item = w.find(text); item && item->mapToScene({0, 0}).x() > w.window->width() / 4)
                QFAIL(text);
        QMetaObject::invokeMethod(w.window, "go", Q_ARG(QVariant, "project"), Q_ARG(QVariant, with));
        QTRY_VERIFY(w.find("Start"));
        QVERIFY(w.find("Change"));
        QVERIFY(!w.find("Vibe knows no command that runs this project. If it has one, write it here."));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    // Once the message goes, so does its button: the action must still run.
    void aMessagesButtonDoesWhatItSays() {
        Window w("github");
        QVERIFY(w.window);
        emit w.backend.notify("Something moved", "good", "settings", {});
        QTRY_VERIFY(w.find("Something moved"));
        QTest::qWait(100);
        QVERIFY(w.click("Settings"));
        QTRY_COMPARE(w.window->property("page").toString(), QString("settings"));
        QTRY_VERIFY(!w.find("Something moved"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

private:
    QTemporaryDir m_home;
};

QTEST_MAIN(WindowTests)
#include "window_tests.moc"
