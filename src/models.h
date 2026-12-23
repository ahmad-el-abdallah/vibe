#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <deque>

#include "proc.h"

// A list of maps for QML, as the one role `item`. Setting a new list only
// touches the rows that changed, so a refresh never loses the scroll position
// or the focus.
class ListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    using QAbstractListModel::QAbstractListModel;
    int count() const { return int(m_items.size()); }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "item"}}; }
    // Rows are told apart by their "key".
    void set(const QVariantList &items);
    const QVariantList &items() const { return m_items; }
    Q_INVOKABLE QVariantMap get(int row) const { return m_items.value(row).toMap(); }

signals:
    void countChanged();

private:
    QVariantList m_items;
};

// One project's log, live. It keeps a limited number of lines and shows the
// ones that match the chosen service and the search.
class LogModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString service READ service WRITE setService NOTIFY filterChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QStringList services READ services NOTIFY servicesChanged)
    Q_PROPERTY(int count READ rowCountNow NOTIFY countChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool hasError READ hasError NOTIFY countChanged)
public:
    static constexpr int maxLines = 5000;
    struct Line { QString time, service, text; int level = 0; }; // 1 warning, 2 error
    enum Format { Compose, Journal, Plain, DockerSingle };

    explicit LogModel(QObject *parent = nullptr);
    void follow(const proc::Spec &spec, Format format, const QString &service = {});
    void stop();
    void clear();
    void append(const QList<Line> &lines);

    static Line parse(const QByteArray &line, Format format, const QString &service = {});
    static int levelOf(const QString &text);

    QString service() const { return m_service; }
    void setService(const QString &service);
    QString search() const { return m_search; }
    void setSearch(const QString &search);
    QStringList services() const { return m_services; }
    bool running() const { return m_job; }
    bool hasError() const;
    int rowCountNow() const { return int(m_shown.size()); }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : rowCountNow(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The lines on screen, as text.
    QString text() const;
    // The last error with the lines around it, for an AI tool. Not yet redacted.
    QString errorContext(int lines = 40) const;

signals:
    void filterChanged();
    void servicesChanged();
    void countChanged();
    void runningChanged();

private:
    bool matches(const Line &line) const;
    void refilter();
    void flush();
    std::deque<Line> m_lines;
    std::deque<qint64> m_shown; // numbers of the shown lines, counted from the first ever
    qint64 m_first = 0;         // the number of m_lines.front()
    QString m_service, m_search;
    QStringList m_services;
    QPointer<proc::Job> m_job;
    QByteArray m_out, m_err;
    QList<Line> m_pending;
    QTimer m_flush;
};
