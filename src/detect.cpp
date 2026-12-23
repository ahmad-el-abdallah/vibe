#include "detect.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>

#include "util.h"

namespace detect {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("detect", text); }

QString withoutQuotes(QString value) {
    value = value.trimmed();
    if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
        return value.mid(1, value.size() - 2);
    // A comment after a plain value.
    if (const qsizetype comment = value.indexOf(" #"); comment >= 0)
        value = value.left(comment).trimmed();
    return value;
}

// ${PORT:-8080} is 8080 unless the user's environment says otherwise.
QString withDefaults(QString value) {
    static const QRegularExpression variable("\\$\\{[A-Za-z_][A-Za-z0-9_]*(?::?-([^}]*))?\\}");
    for (auto m = variable.match(value); m.hasMatch(); m = variable.match(value))
        value.replace(m.capturedStart(), m.capturedLength(), m.captured(1));
    return value;
}

QStringList filesNamed(const QString &root, const QStringList &patterns, int depth) {
    QStringList found;
    QStringList level{root};
    for (int d = 0; d <= depth && !level.isEmpty(); ++d) {
        QStringList next;
        for (const QString &folder : level) {
            const QDir dir(folder);
            for (const QFileInfo &file : dir.entryInfoList(patterns, QDir::Files))
                found << file.absoluteFilePath();
            if (d < depth)
                for (const QFileInfo &sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
                    if (!sub.fileName().startsWith('.') && sub.fileName() != "node_modules" && sub.fileName() != "venv"
                        && sub.fileName() != "build" && next.size() < 200)
                        next << sub.absoluteFilePath();
        }
        level = next;
    }
    return found;
}

QString installedUnit(const QString &name, bool user) {
    const QStringList folders = user ? QStringList{util::home() + "/.config/systemd/user", "/etc/systemd/user", "/usr/lib/systemd/user"}
                                     : QStringList{"/etc/systemd/system", "/usr/lib/systemd/system", "/lib/systemd/system"};
    for (const QString &folder : folders)
        if (QFileInfo::exists(folder + "/" + name))
            return folder + "/" + name;
    return {};
}

int portIn(const QString &text) {
    static const QList<QRegularExpression> patterns{
        QRegularExpression("https?://(?:127\\.0\\.0\\.1|localhost|0\\.0\\.0\\.0|\\[::1?\\]):(\\d{2,5})"),
        QRegularExpression("--?port[= ](\\d{2,5})"), QRegularExpression("\\b[A-Z_]*PORT=[\"']?(\\d{2,5})")};
    for (const auto &pattern : patterns)
        if (const auto m = pattern.match(text); m.hasMatch())
            return m.captured(1).toInt();
    return 0;
}

} // namespace

QString hostPort(const QString &mapping) {
    QString text = withDefaults(withoutQuotes(mapping)).section('/', 0, 0);
    // The last colon separates the container's side; the host's address may
    // come before the host's port.
    const QStringList parts = text.split(':');
    if (parts.size() < 2)
        return {}; // only the container's port: the host's is picked at random
    const QString host = parts[parts.size() - 2];
    static const QRegularExpression number("^\\d+(-\\d+)?$");
    return number.match(host).hasMatch() ? host.section('-', 0, 0) : QString();
}

QList<Service> parseCompose(const QString &yaml) {
    // The few parts Vibe shows: names, images and ports, by indentation.
    QList<Service> services;
    bool inServices = false;
    int serviceIndent = -1, keyIndent = -1;
    QString list;
    for (QString line : yaml.split('\n')) {
        line.replace('\t', "  ");
        const QString text = line.trimmed();
        if (text.isEmpty() || text.startsWith('#'))
            continue;
        int indent = 0;
        while (indent < line.size() && line[indent] == ' ')
            ++indent;
        if (indent == 0) {
            inServices = text == "services:" || text.startsWith("services: ");
            serviceIndent = keyIndent = -1;
            continue;
        }
        if (!inServices)
            continue;
        if (serviceIndent < 0)
            serviceIndent = indent;
        if (indent == serviceIndent) {
            if (!text.contains(':') || text.startsWith("<<"))
                continue;
            services << Service{withoutQuotes(text.section(':', 0, 0)), {}, {}};
            keyIndent = -1;
            list.clear();
            continue;
        }
        if (services.isEmpty())
            continue;
        if (keyIndent < 0)
            keyIndent = indent;
        if (indent == keyIndent && !text.startsWith('-')) {
            const QString key = text.section(':', 0, 0).trimmed(), value = text.section(':', 1).trimmed();
            list = key;
            if (key == "image")
                services.last().image = withDefaults(withoutQuotes(value));
            else if (key == "ports" && value.startsWith('['))
                for (const QString &item : value.mid(1, value.lastIndexOf(']') - 1).split(','))
                    if (const QString port = hostPort(item); !port.isEmpty())
                        services.last().ports << port;
        } else if (list == "ports" && text.startsWith('-')) {
            const QString item = text.mid(1).trimmed();
            if (item.startsWith("published:"))
                services.last().ports << withDefaults(withoutQuotes(item.section(':', 1)));
            else if (const QString port = hostPort(item); !port.isEmpty() && !item.startsWith("target:"))
                services.last().ports << port;
        } else if (list == "ports" && text.startsWith("published:")) {
            services.last().ports << withDefaults(withoutQuotes(text.section(':', 1)));
        }
    }
    return services;
}

Project inspect(const QString &path, const QString &language) {
    Project project;
    const QDir dir(path);
    auto has = [&](const char *name) { return dir.exists(QString::fromLatin1(name)); };
    auto text = [&](const QString &name) { return QString::fromUtf8(util::readFile(path + "/" + name, 1024 * 1024)); };

    // How it runs.
    for (const char *name : {"compose.yaml", "compose.yml", "docker-compose.yml", "docker-compose.yaml"}) {
        if (!has(name))
            continue;
        project.composeFile = name;
        project.services = parseCompose(text(name));
        break;
    }

    // A service or an app that is already installed on this computer beats
    // everything: that is how its owner runs it.
    const QStringList units = filesNamed(path, {"*.service", "*.service.in"}, 2);
    for (const QString &file : units) {
        QString name = QFileInfo(file).fileName();
        if (name.endsWith(".in"))
            name.chop(3);
        for (const bool user : {true, false}) {
            const QString installed = installedUnit(name, user);
            if (installed.isEmpty())
                continue;
            const QString content = QString::fromUtf8(util::readFile(installed, 65536));
            // One-shot helpers beside the real service aren't the app.
            if (content.contains("Type=oneshot"))
                continue;
            Run run;
            run.kind = user ? "user" : "system";
            run.unit = name;
            run.command = QString("systemctl %1start %2").arg(user ? "--user " : "", name);
            run.port = portIn(content);
            project.runs << run;
        }
    }
    const QStringList desktops = filesNamed(path, {"*.desktop", "*.desktop.in"}, 3);
    QStringList names{QFileInfo(path).fileName() + ".desktop"};
    for (const QString &file : desktops)
        names << QFileInfo(file).fileName().remove(QRegularExpression("\\.in$"));
    for (const QString &name : names)
        for (const QString &folder : {util::home() + "/.local/share/applications", QString("/usr/local/share/applications"), QString("/usr/share/applications")})
            if (project.desktop.isEmpty() && QFileInfo::exists(folder + "/" + name))
                project.desktop = folder + "/" + name;

    if (!project.composeFile.isEmpty()) {
        Run run;
        run.kind = "compose";
        run.command = "docker compose up -d";
        for (const Service &service : project.services)
            for (const QString &port : service.ports) {
                // The page a person opens: 80 before a database.
                static const QStringList notWeb{"5432", "3306", "6379", "27017", "5672", "9200", "11211", "1883"};
                if (notWeb.contains(port))
                    continue;
                const int number = port.toInt();
                if (run.port == 0 || number == 80 || (number == 443 && run.port != 80))
                    run.port = number;
            }
        project.runs << run;
    }
    const auto command = [&](const QString &line, int port) {
        Run run;
        run.kind = "command";
        run.command = line;
        run.port = port;
        project.runs << run;
    };
    const QJsonObject package = util::readJson(path + "/package.json");
    if (const QJsonObject scripts = package["scripts"].toObject(); !scripts.isEmpty()) {
        const QString manager = has("pnpm-lock.yaml") ? "pnpm" : has("yarn.lock") ? "yarn" : has("bun.lock") || has("bun.lockb") ? "bun" : "npm";
        for (const char *script : {"dev", "start", "serve"})
            if (scripts.contains(script)) {
                const QString line = scripts[script].toString();
                const int port = portIn(line);
                command(manager + " run " + script, port ? port : line.contains("vite") ? 5173 : line.contains("next") ? 3000 : 0);
                break;
            }
    }
    if (has("Makefile")) {
        const QString make = text("Makefile");
        for (const char *target : {"run", "dev", "start", "serve", "up"})
            if (QRegularExpression("^" + QString(target) + "\\s*:(?!=)", QRegularExpression::MultilineOption).match(make).hasMatch()) {
                command(QString("make ") + target, 0);
                break;
            }
    }
    if (has("manage.py")) {
        const QString python = QFileInfo::exists(path + "/venv/bin/python") ? "venv/bin/python"
                               : QFileInfo::exists(path + "/.venv/bin/python") ? ".venv/bin/python" : "python3";
        command(python + " manage.py runserver", 8000);
    }
    if (has("Cargo.toml"))
        command("cargo run", 0);
    if (!project.desktop.isEmpty()) {
        Run run;
        run.kind = "desktop";
        run.desktop = project.desktop;
        run.command = QFileInfo(project.desktop).fileName();
        project.runs << run;
    }

    // What it is, for the line under its name and the suggested collection.
    const bool kicad = !filesNamed(path, {"*.kicad_pcb", "*.kicad_pro"}, 1).isEmpty();
    const bool firmware = !filesNamed(path, {"platformio.ini", "sdkconfig", "sdkconfig.defaults", "*.ino"}, 3).isEmpty();
    const bool android = !filesNamed(path, {"AndroidManifest.xml"}, 4).isEmpty();
    const QString cmake = has("CMakeLists.txt") ? text("CMakeLists.txt") : QString();
    const QJsonObject dependencies = package["dependencies"].toObject();
    if (kicad) {
        project.type = tr("KiCad board");
        project.collection = "boards";
    } else if (firmware) {
        project.type = tr("Firmware");
        project.collection = "boards";
    } else if (android) {
        project.type = tr("Android app");
        project.collection = "apps";
    } else if (!project.composeFile.isEmpty()) {
        project.type = tr("Docker");
        project.collection = "apps";
    } else if (has("manage.py")) {
        project.type = tr("Django app");
        project.collection = "apps";
    } else if (cmake.contains("Qt6") || cmake.contains("Qt5") || cmake.contains("gtk")) {
        project.type = tr("Desktop app");
        project.collection = "apps";
    } else if (dependencies.contains("react") || dependencies.contains("vue") || dependencies.contains("svelte")
               || dependencies.contains("next")) {
        project.type = tr("Web app");
        project.collection = "apps";
    } else if (!project.desktop.isEmpty() || (!project.runs.isEmpty() && project.runs.first().kind == "system")) {
        project.type = tr("App");
        project.collection = "apps";
    } else {
        project.collection = "tools";
        const QString kind = !language.isEmpty() ? language : has("Cargo.toml") ? "Rust" : has("go.mod") ? "Go"
            : has("pyproject.toml") || has("setup.py") || has("requirements.txt") ? "Python"
            : !package.isEmpty() ? "JavaScript" : !cmake.isEmpty() ? "C++" : has("Makefile") ? "C" : QString();
        project.type = kind;
    }
    return project;
}

} // namespace detect
