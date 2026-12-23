// Vibe: your GitHub repositories and the projects on this computer.

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <unistd.h>

#include "backend.h"
#include "cli.h"
#include "demo.h"
#include "theme.h"
#include "translator.h"
#include "util.h"

namespace {

// On a laptop with two graphics chips the window is drawn on the integrated
// one, so opening Vibe never wakes an NVIDIA card. Only for Vibe itself: the
// programs it starts keep the user's own settings.
void useIntegratedGraphics() {
    bool nvidia = false, other = false;
    for (const QString &card : QDir("/sys/class/drm").entryList({"card?"}, QDir::Dirs)) {
        const QByteArray vendor = util::readFile("/sys/class/drm/" + card + "/device/vendor").trimmed();
        nvidia |= vendor == "0x10de";
        other |= vendor == "0x8086" || vendor == "0x1002";
    }
    if (!nvidia || !other)
        return;
    const QByteArray mesa = "/usr/share/glvnd/egl_vendor.d/50_mesa.json";
    const struct { const char *name; QByteArray value; } variables[] = {{"__EGL_VENDOR_LIBRARY_FILENAMES", mesa}, {"__GLX_VENDOR_LIBRARY_NAME", "mesa"}};
    if (!QFile::exists(QString::fromUtf8(mesa)) || qEnvironmentVariableIsSet("DRI_PRIME"))
        return;
    for (const auto &variable : variables)
        if (!qEnvironmentVariableIsSet(variable.name)) {
            proc::hideFromChildren(variable.name, {}, false);
            qputenv(variable.name, variable.value);
        }
}

// Numbers are only kept fresh while the window can be seen.
class WindowWatcher : public QObject {
public:
    explicit WindowWatcher(Backend *backend) : m_backend(backend) {}
    bool eventFilter(QObject *object, QEvent *event) override {
        if (event->type() == QEvent::Expose)
            m_backend->setSeen(static_cast<QQuickWindow *>(object)->isExposed());
        return false;
    }

private:
    Backend *m_backend;
};

QString socketName(bool demo) {
    const QString folder = qEnvironmentVariable("XDG_RUNTIME_DIR", QDir::tempPath());
    return folder + QString("/vibe-%1%2.sock").arg(::getuid()).arg(demo ? "-demo" : "");
}

// Shows the window that is already open. False when there is none.
bool showOpenWindow(const QString &project, bool demo) {
    QLocalSocket socket;
    socket.connectToServer(socketName(demo));
    if (!socket.waitForConnected(300))
        return false;
    // The token lets the compositor hand the focus over.
    socket.write(QJsonDocument(QJsonObject{{"open", project}, {"token", qEnvironmentVariable("XDG_ACTIVATION_TOKEN")}}).toJson(QJsonDocument::Compact) + "\n");
    socket.waitForBytesWritten(1000);
    socket.waitForReadyRead(1000);
    return true;
}

// `omarchy agent look app` runs Vibe offscreen with these set, to see the
// window without a display: press the keys through the window's shortcuts,
// save a picture once it has settled, and quit.
void lookHook(QQuickWindow *window) {
    const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    if (shot.isEmpty())
        return;
    const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
    if (size.size() == 2)
        window->resize(size[0].toInt(), size[1].toInt());
    const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
    for (int i = 0; i < keys.size(); ++i)
        QTimer::singleShot(600 + i * 300, window, [window, key = QKeySequence(keys[i])] {
            for (QObject *shortcut : window->findChildren<QObject *>())
                if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0 && shortcut->property("enabled").toBool()
                    && QKeySequence(shortcut->property("sequence").toString()) == key) {
                    QMetaObject::invokeMethod(shortcut, "activated");
                    return;
                }
        });
    const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1200;
    QTimer::singleShot(600 + int(keys.size()) * 300 + delay, window, [window, shot] {
        window->grabWindow().save(shot);
        QCoreApplication::exit(0);
    });
}

} // namespace

int main(int argc, char *argv[]) {
    QStringList args;
    for (int i = 0; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (Cli::handles(args))
        return Cli::run(argc, argv);

#ifdef __GLIBC__
    // Pictures are decoded on several threads, in blocks of many megabytes. By default
    // glibc keeps such blocks after they are freed, which doubled the window's memory.
    mallopt(M_ARENA_MAX, 2);
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);
    mallopt(M_TRIM_THRESHOLD, 128 * 1024);
#endif

    // What is left opens the window: vibe [--demo[=N]] [--page NAME] [open PROJECT]
    bool demo = false, timing = false, selftest = false;
    int demoCount = -1;
    QString project, page;
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args[i];
        if (arg.startsWith("--demo")) {
            demo = true;
            demoCount = arg.contains('=') ? arg.section('=', 1).toInt() : -1;
        } else if (arg == "--selftest") { // draws one frame without a display: the installer's check
            selftest = demo = true;
            qputenv("QT_QPA_PLATFORM", "offscreen");
        } else if (arg == "--timing") {
            timing = true;
        } else if (arg == "--page" && i + 1 < args.size()) {
            page = args[++i].replace(":~/", ":" + util::home() + "/");
        } else if (arg == "open" && i + 1 < args.size()) {
            project = args[++i];
        } else {
            QTextStream(stderr) << "vibe: unknown command \"" << arg << "\"\n\n" << Cli::help();
            return 2;
        }
    }
    const bool looking = selftest || qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    if (!looking && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        QTextStream(stderr) << "vibe: there is no display to open the window on. `vibe help` lists what works without one.\n";
        return 1;
    }
    if (!looking && showOpenWindow(project, demo))
        return 0;

    QElapsedTimer clock;
    clock.start();
    useIntegratedGraphics();
    QGuiApplication app(argc, argv);
    app.setApplicationName("vibe");
    app.setApplicationVersion(VIBE_VERSION);
    // Matches the window to vibe.desktop, so the compositor and the launcher
    // show the installed icon; the built-in copy covers a run from build/.
    app.setDesktopFileName("vibe");
    app.setWindowIcon(QIcon::fromTheme("vibe", QIcon(":/vibe.svg")));
    for (const char *weight : {"Regular", "Medium", "SemiBold"})
        QFontDatabase::addApplicationFont(QString(":/fonts/Inter-%1.ttf").arg(weight));
    QFont font("Inter");
    font.setPixelSize(14);
    app.setFont(font);
    QQuickStyle::setStyle("Basic");

    Translator translator;
    app.installTranslator(&translator);
    Theme theme;
    Backend backend(demo, nullptr, new Launcher);
    theme.setMatchWindows(backend.settings()["corners"] == "windows");
    QObject::connect(&backend, &Backend::settingChanged, &theme, [&theme](const QString &key, const QVariant &value) {
        if (key == "corners")
            theme.setMatchWindows(value == "windows");
    });
    if (demo)
        Demo::fill(backend, demoCount, page);
    else
        backend.loadCache();
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::retranslate);

    const QStringList families = QFontDatabase::families();
    QString mono = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    for (const char *family : {"JetBrains Mono", "JetBrainsMono Nerd Font"})
        if (families.contains(QString(family))) {
            mono = family;
            break;
        }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.addImageProvider("picture", new PictureProvider);
    engine.addImageProvider("icon", new IconProvider);
    QQmlContext *context = engine.rootContext();
    context->setContextProperty("translator", &translator);
    context->setContextProperty("theme", &theme);
    context->setContextProperty("backend", &backend);
    context->setContextProperty("monoFont", mono);
    context->setContextProperty("startPage", page);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());

    // Another `vibe` only tells this one to come to the front.
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!looking) {
        QLocalServer::removeServer(socketName(demo)); // nobody answered above
        server.listen(socketName(demo));
        QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
            QLocalSocket *socket = server.nextPendingConnection();
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket, &backend, window] {
                if (!socket->canReadLine())
                    return;
                const QJsonObject message = QJsonDocument::fromJson(socket->readLine()).object();
                if (const QString token = message["token"].toString(); !token.isEmpty())
                    qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
                backend.raise(backend.pathOf(message["open"].toString()));
                window->show();
                window->raise();
                window->requestActivate();
                if (Hyprland::available())
                    Hyprland::focusWindow("vibe");
                socket->write("ok\n");
            });
        });
    }
    if (!project.isEmpty()) {
        const QString path = backend.pathOf(project);
        if (!path.isEmpty())
            emit backend.showPage("project", path);
        else
            emit backend.notify(QCoreApplication::translate("Backend", "There is no project named %1").arg(project), "bad", {}, {});
    }

    // The window first, from what is remembered; looking for news after it.
    QObject::connect(window, &QQuickWindow::frameSwapped, &backend, [&backend, &clock, timing] {
        if (timing)
            QTextStream(stderr) << "first frame after " << clock.elapsed() << " ms\n";
        if (!backend.isDemo())
            backend.start();
    }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
    WindowWatcher watcher(&backend);
    window->installEventFilter(&watcher);
    if (looking && !demo)
        backend.start();
    if (selftest) {
        const bool drawn = window && !window->grabWindow().isNull();
        QTextStream(stdout) << (drawn ? "ok\n" : "the window could not be drawn\n");
        return drawn ? 0 : 1;
    }
    lookHook(window);
#ifdef __GLIBC__
    // Once, when opening has settled: hand back what only starting needed.
    QTimer::singleShot(6000, &engine, [&engine] {
        engine.collectGarbage();
        malloc_trim(0);
    });
#endif
    return app.exec();
}
