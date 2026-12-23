#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

// Small helpers used everywhere: where things live, and how sizes, times and
// paths are written for people.
namespace util {

// The user's home. VIBE_HOME replaces it, so tests never touch the real one.
QString home();
QString configDir(); // ~/.config/vibe: settings, notes, saved commands
QString cacheDir();  // ~/.cache/vibe: repository list, pictures
QString stateDir();  // ~/.local/state/vibe: moves, logs of started projects
QString dataDir();   // ~/.local/share/vibe: the installer's status and log

QString tilde(const QString &path);
QString expand(const QString &path);
// True when path is folder itself or somewhere below it.
bool inside(const QString &path, const QString &folder);

QByteArray readFile(const QString &path, qint64 limit = 32 * 1024 * 1024);
// Replaces the file in one step, so a crash never leaves half of it.
bool writeFile(const QString &path, const QByteArray &content);
QJsonObject readJson(const QString &path);
bool writeJson(const QString &path, const QJsonObject &object);

QString size(qint64 bytes);
QString number(qint64 value);
// "today", "8 h ago", "Oct 17", or with compact "17 min", "Sep 18".
QString ago(const QDateTime &when, bool compact = false);
QString duration(qint64 seconds);

// A name safe for a unit, a file or a socket: lowercase letters, digits, dashes.
QString slug(const QString &text);
// A folder name GitHub or a person may pick: one path component, nothing special.
bool validFolderName(const QString &name);
// Quoted for /bin/sh, for the commands Vibe shows and hands to a terminal.
QString shellQuote(const QString &text);

} // namespace util
