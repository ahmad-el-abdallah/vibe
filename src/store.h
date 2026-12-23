#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

// What the user told Vibe: settings, and per project its notes, saved
// commands, run command, desk and collection. Kept in ~/.config/vibe, never
// inside a project.
class Store : public QObject {
    Q_OBJECT
public:
    explicit Store(QObject *parent = nullptr);

    // Keeps everything in memory and writes nothing: demo mode.
    void setReadOnly(bool readOnly);
    void reload();

    QJsonValue setting(const QString &key, const QJsonValue &fallback = {}) const;
    void setSetting(const QString &key, const QJsonValue &value);
    QString folder() const; // where new clones go, ~/Vibe unless changed
    QStringList list(const QString &key) const;
    void setList(const QString &key, const QStringList &values);

    QJsonObject project(const QString &path) const;
    QJsonValue value(const QString &path, const QString &key) const { return project(path).value(key); }
    void setValue(const QString &path, const QString &key, const QJsonValue &value);
    void moveProject(const QString &from, const QString &to);
    QStringList projectPaths() const;

signals:
    void changed();
    void failed(const QString &message);

private:
    void saveSettings();
    void saveProjects();
    QJsonObject m_settings, m_projects;
    bool m_readOnly = false;
};
