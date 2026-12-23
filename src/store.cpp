#include "store.h"

#include <QDir>

#include "util.h"

Store::Store(QObject *parent) : QObject(parent) { reload(); }

void Store::setReadOnly(bool readOnly) {
    m_readOnly = readOnly;
    if (readOnly)
        m_settings = m_projects = {};
}

void Store::reload() {
    m_settings = util::readJson(util::configDir() + "/config.json");
    m_projects = util::readJson(util::configDir() + "/projects.json");
}

QJsonValue Store::setting(const QString &key, const QJsonValue &fallback) const {
    const QJsonValue value = m_settings.value(key);
    return value.isUndefined() || value.isNull() ? fallback : value;
}

void Store::setSetting(const QString &key, const QJsonValue &value) {
    if (m_settings.value(key) == value)
        return;
    if (value.isNull() || value.isUndefined())
        m_settings.remove(key);
    else
        m_settings.insert(key, value);
    saveSettings();
}

QString Store::folder() const {
    const QString folder = util::expand(setting("folder").toString());
    return QDir::isAbsolutePath(folder) ? folder : util::home() + "/Vibe";
}

QStringList Store::list(const QString &key) const {
    QStringList values;
    for (const QJsonValue &value : setting(key).toArray())
        values << value.toString();
    return values;
}

void Store::setList(const QString &key, const QStringList &values) { setSetting(key, QJsonArray::fromStringList(values)); }

QJsonObject Store::project(const QString &path) const { return m_projects.value(util::tilde(path)).toObject(); }

void Store::setValue(const QString &path, const QString &key, const QJsonValue &value) {
    QJsonObject entry = project(path);
    if (value.isNull() || value.isUndefined())
        entry.remove(key);
    else
        entry.insert(key, value);
    if (entry.isEmpty())
        m_projects.remove(util::tilde(path));
    else
        m_projects.insert(util::tilde(path), entry);
    saveProjects();
}

void Store::moveProject(const QString &from, const QString &to) {
    const QJsonObject entry = project(from);
    if (entry.isEmpty())
        return;
    m_projects.remove(util::tilde(from));
    m_projects.insert(util::tilde(to), entry);
    saveProjects();
}

QStringList Store::projectPaths() const {
    QStringList paths;
    for (const QString &key : m_projects.keys())
        paths << util::expand(key);
    return paths;
}

void Store::saveSettings() {
    if (!m_readOnly && !util::writeJson(util::configDir() + "/config.json", m_settings))
        emit failed(tr("Vibe could not save its settings. Check that %1 can be written to.").arg(util::tilde(util::configDir())));
    emit changed();
}

void Store::saveProjects() {
    if (!m_readOnly && !util::writeJson(util::configDir() + "/projects.json", m_projects))
        emit failed(tr("Vibe could not save its settings. Check that %1 can be written to.").arg(util::tilde(util::configDir())));
    emit changed();
}
