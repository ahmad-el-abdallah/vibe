#include "util.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>

namespace util {

namespace {
QString xdg(const char *variable, const QString &fallback) {
    // A test's home never leaks into the user's own XDG folders.
    if (qEnvironmentVariableIsSet("VIBE_HOME"))
        return home() + fallback;
    const QString value = qEnvironmentVariable(variable);
    return QDir::isAbsolutePath(value) ? value : home() + fallback;
}
QString tr(const char *text, int n = -1) { return QCoreApplication::translate("util", text, nullptr, n); }
} // namespace

QString home() {
    const QString replaced = qEnvironmentVariable("VIBE_HOME");
    return replaced.isEmpty() ? QDir::homePath() : QDir::cleanPath(replaced);
}
QString configDir() { return xdg("XDG_CONFIG_HOME", "/.config") + "/vibe"; }
QString cacheDir() { return xdg("XDG_CACHE_HOME", "/.cache") + "/vibe"; }
QString stateDir() { return xdg("XDG_STATE_HOME", "/.local/state") + "/vibe"; }
// The installer and CoolPilot agree on this path, so it ignores XDG_DATA_HOME.
QString dataDir() { return home() + "/.local/share/vibe"; }

QString tilde(const QString &path) {
    const QString h = home();
    return path == h ? QString("~") : path.startsWith(h + "/") ? "~" + path.mid(h.size()) : path;
}

QString expand(const QString &path) {
    if (path == "~")
        return home();
    return QDir::cleanPath(path.startsWith("~/") ? home() + path.mid(1) : path);
}

bool inside(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder.endsWith('/') ? folder : folder + "/");
}

QByteArray readFile(const QString &path, qint64 limit) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(limit) : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
}

QJsonObject readJson(const QString &path) { return QJsonDocument::fromJson(readFile(path)).object(); }

bool writeJson(const QString &path, const QJsonObject &object) {
    return writeFile(path, QJsonDocument(object).toJson());
}

QString size(qint64 bytes) {
    const QLocale locale;
    double value = bytes;
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    for (; value >= 1000 && unit < 4; ++unit)
        value /= 1000;
    return locale.toString(value, 'f', unit >= 3 && value < 100 ? 1 : 0) + " " + units[unit];
}

QString number(qint64 value) { return QLocale().toString(value); }

QString ago(const QDateTime &when, bool compact) {
    if (!when.isValid())
        return {};
    const QDateTime now = QDateTime::currentDateTime(), local = when.toLocalTime();
    const qint64 seconds = local.secsTo(now);
    const QLocale locale;
    if (seconds < 60)
        return tr("just now");
    if (seconds < 3600)
        return (compact ? tr("%1 min") : tr("%1 min ago")).arg(locale.toString(seconds / 60));
    if (seconds < 86400 && (compact || local.date() == now.date() || seconds < 43200))
        return (compact ? tr("%1 h") : tr("%1 h ago")).arg(locale.toString(seconds / 3600));
    if (local.date().daysTo(now.date()) == 1)
        return tr("yesterday");
    if (local.date().year() != now.date().year())
        return locale.toString(local.date(), "MMM yyyy");
    // The day first, except where the language says the month first.
    const bool monthFirst = locale.language() == QLocale::English || locale.dateFormat(QLocale::ShortFormat).startsWith('M');
    const bool dotted = locale.dateFormat(QLocale::ShortFormat).contains(QLatin1String("d."));
    return locale.toString(local.date(), monthFirst ? "MMM d" : dotted ? "d. MMM" : "d MMM");
}

QString duration(qint64 seconds) {
    const QLocale locale;
    if (seconds < 60)
        return tr("%1 s").arg(locale.toString(qMax<qint64>(0, seconds)));
    if (seconds < 3600)
        return tr("%1 min").arg(locale.toString(seconds / 60));
    if (seconds < 86400 * 2)
        return tr("%1 h").arg(locale.toString(seconds / 3600));
    return tr("%Ln days", int(seconds / 86400));
}

QString slug(const QString &text) {
    QString out;
    for (const QChar c : text.toLower())
        out += (c.unicode() < 128 && c.isLetterOrNumber()) ? c : QChar('-');
    static const QRegularExpression dashes("-+");
    out.replace(dashes, "-");
    while (out.startsWith('-'))
        out.remove(0, 1);
    while (out.endsWith('-'))
        out.chop(1);
    return out.isEmpty() ? QString("project") : out.left(60);
}

bool validFolderName(const QString &name) {
    if (name.isEmpty() || name.size() > 200 || name == "." || name == ".." || name.startsWith('-') || name != name.trimmed())
        return false;
    for (const QChar c : name)
        if (c == '/' || c.unicode() < 32 || c.unicode() == 127)
            return false;
    return true;
}

QString shellQuote(const QString &text) {
    static const QRegularExpression plain("^[A-Za-z0-9_@%+=:,./-]+$");
    if (plain.match(text).hasMatch())
        return text;
    return "'" + QString(text).replace("'", "'\\''") + "'";
}

} // namespace util
