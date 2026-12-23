#include "models.h"

#include <QJsonArray>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

QVariant ListModel::data(const QModelIndex &index, int role) const {
    return role == Qt::UserRole && index.isValid() && index.row() < m_items.size() ? m_items[index.row()] : QVariant();
}

void ListModel::set(const QVariantList &items) {
    auto keyOf = [](const QVariant &item) { return item.toMap().value("key").toString(); };
    const int before = count();
    // Same rows in the same order is the usual case: only their text changed.
    // Otherwise remove what left, then insert or move into place.
    QSet<QString> wanted;
    for (const QVariant &item : items)
        wanted.insert(keyOf(item));
    for (int row = int(m_items.size()) - 1; row >= 0; --row)
        if (!wanted.contains(keyOf(m_items[row]))) {
            beginRemoveRows({}, row, row);
            m_items.removeAt(row);
            endRemoveRows();
        }
    for (int row = 0; row < items.size(); ++row) {
        const QString key = keyOf(items[row]);
        int at = -1;
        for (int i = row; i < m_items.size(); ++i)
            if (keyOf(m_items[i]) == key) {
                at = i;
                break;
            }
        if (at < 0) {
            beginInsertRows({}, row, row);
            m_items.insert(row, items[row]);
            endInsertRows();
            continue;
        }
        if (at != row) {
            beginMoveRows({}, at, at, {}, row);
            m_items.move(at, row);
            endMoveRows();
        }
        if (m_items[row] != items[row]) {
            m_items[row] = items[row];
            emit dataChanged(index(row), index(row));
        }
    }
    if (m_items.size() > items.size()) {
        beginRemoveRows({}, int(items.size()), int(m_items.size()) - 1);
        m_items = m_items.mid(0, items.size());
        endRemoveRows();
    }
    if (count() != before)
        emit countChanged();
}

LogModel::LogModel(QObject *parent) : QAbstractListModel(parent) {
    m_flush.setSingleShot(true);
    m_flush.setInterval(80);
    connect(&m_flush, &QTimer::timeout, this, &LogModel::flush);
}

QHash<int, QByteArray> LogModel::roleNames() const {
    return {{Qt::UserRole, "time"}, {Qt::UserRole + 1, "service"}, {Qt::UserRole + 2, "text"}, {Qt::UserRole + 3, "level"}};
}

QVariant LogModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= rowCountNow())
        return {};
    const Line &line = m_lines[size_t(m_shown[size_t(index.row())] - m_first)];
    switch (role) {
    case Qt::UserRole: return line.time;
    case Qt::UserRole + 1: return line.service;
    case Qt::UserRole + 2: return line.text;
    case Qt::UserRole + 3: return line.level;
    }
    return {};
}

int LogModel::levelOf(const QString &text) {
    static const QRegularExpression error("\\b(error|exception|traceback|fatal|panic|critical|segfault|[A-Za-z]+Error|[A-Za-z]+Exception)\\b(?!s?\\s*[:=]?\\s*(0|none|null)\\b)",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression warning("\\bwarn(ing)?\\b", QRegularExpression::CaseInsensitiveOption);
    const QString start = text.left(600);
    return error.match(start).hasMatch() ? 2 : warning.match(start).hasMatch() ? 1 : 0;
}

LogModel::Line LogModel::parse(const QByteArray &raw, Format format, const QString &service) {
    Line line;
    line.service = service;
    QString text;
    if (format == Journal) {
        const QJsonObject o = QJsonDocument::fromJson(raw).object();
        text = o["MESSAGE"].toString();
        // A message that isn't UTF-8 arrives as an array of bytes.
        if (o["MESSAGE"].isArray()) {
            QByteArray bytes;
            for (const QJsonValue &b : o["MESSAGE"].toArray())
                bytes += char(b.toInt());
            text = QString::fromUtf8(bytes);
        }
        if (const qint64 us = o["__REALTIME_TIMESTAMP"].toString().toLongLong(); us > 0)
            line.time = QDateTime::fromMSecsSinceEpoch(us / 1000).toString("HH:mm:ss");
    } else {
        text = QString::fromUtf8(raw);
        if (format == Compose) {
            // "backend-1  | 2026-12-23T19:41:07.123456789Z message"
            const qsizetype bar = text.indexOf('|');
            if (bar > 0 && bar < 80) {
                line.service = text.left(bar).trimmed();
                static const QRegularExpression number("-\\d+$");
                line.service.remove(number);
                text = text.mid(bar + 1);
                if (text.startsWith(' '))
                    text.remove(0, 1);
            }
        }
        static const QRegularExpression stamp("^(\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\d)(?:\\.\\d+)?(Z|[+-]\\d\\d:\\d\\d)\\s?");
        if (const auto m = stamp.match(text); m.hasMatch() && format != Plain) {
            line.time = QDateTime::fromString(m.captured(1) + m.captured(2), Qt::ISODate).toLocalTime().toString("HH:mm:ss");
            text = text.mid(m.capturedLength());
        }
    }
    // Colours and cursor moves are for terminals.
    static const QRegularExpression escapes("\\x1b(?:\\[[0-9;?]*[ -/]*[@-~]|\\][^\\x07\\x1b]*(?:\\x07|\\x1b\\\\)|[@-Z\\\\-_])");
    text.remove(escapes);
    text.remove('\r');
    text.replace('\t', "    ");
    line.text = text.left(4000);
    line.level = levelOf(line.text);
    return line;
}

void LogModel::follow(const proc::Spec &spec, Format format, const QString &service) {
    stop();
    clear();
    if (spec.program.isEmpty())
        return;
    auto *job = new proc::Job(spec, this);
    job->collect = false;
    m_job = job;
    auto read = [this, format, service](QByteArray &buffer, const QByteArray &chunk) {
        buffer += chunk;
        qsizetype from = 0;
        for (qsizetype at; (at = buffer.indexOf('\n', from)) >= 0; from = at + 1)
            m_pending << parse(buffer.mid(from, at - from), format, service);
        buffer.remove(0, from);
        // More than fits on a page is never shown, so it isn't kept either.
        if (m_pending.size() > maxLines)
            m_pending = m_pending.mid(m_pending.size() - maxLines);
        if (!m_flush.isActive())
            m_flush.start();
    };
    connect(job, &proc::Job::output, this, [this, read](const QByteArray &chunk) { read(m_out, chunk); });
    connect(job, &proc::Job::errorOutput, this, [this, read, format, service](const QByteArray &chunk) {
        // docker logs repeats the container's own error output here; journalctl
        // and compose write their own messages.
        if (format == DockerSingle) {
            read(m_err, chunk);
            return;
        }
        for (const QByteArray &line : chunk.split('\n'))
            if (!line.trimmed().isEmpty())
                m_pending << Line{{}, service, QString::fromUtf8(line), 1};
        if (!m_flush.isActive())
            m_flush.start();
    });
    connect(job, &proc::Job::done, this, [this, job] {
        flush();
        if (m_job == job) {
            m_job = nullptr;
            emit runningChanged();
        }
    });
    job->start();
    emit runningChanged();
}

void LogModel::stop() {
    if (m_job) {
        m_job->disconnect(this);
        m_job->cancel();
        m_job = nullptr;
        emit runningChanged();
    }
    m_out.clear();
    m_err.clear();
    m_pending.clear();
}

void LogModel::clear() {
    beginResetModel();
    m_lines.clear();
    m_shown.clear();
    m_first = 0;
    m_services.clear();
    m_service.clear();
    endResetModel();
    emit servicesChanged();
    emit filterChanged();
    emit countChanged();
}

void LogModel::flush() {
    if (m_pending.isEmpty())
        return;
    const QList<Line> lines = m_pending;
    m_pending.clear();
    append(lines);
}

bool LogModel::matches(const Line &line) const {
    return (m_service.isEmpty() || line.service == m_service)
           && (m_search.isEmpty() || line.text.contains(m_search, Qt::CaseInsensitive));
}

void LogModel::append(const QList<Line> &lines) {
    QList<qint64> shown;
    bool newService = false;
    for (const Line &line : lines) {
        m_lines.push_back(line);
        if (!line.service.isEmpty() && !m_services.contains(line.service)) {
            m_services << line.service;
            newService = true;
        }
        if (matches(line))
            shown << m_first + qint64(m_lines.size()) - 1;
    }
    const qint64 tooMany = qint64(m_lines.size()) - maxLines;
    if (tooMany > 0) {
        const qint64 first = m_first + tooMany;
        int gone = 0;
        while (gone < int(m_shown.size()) && m_shown[size_t(gone)] < first)
            ++gone;
        if (gone > 0) {
            beginRemoveRows({}, 0, gone - 1);
            m_shown.erase(m_shown.begin(), m_shown.begin() + gone);
            m_lines.erase(m_lines.begin(), m_lines.begin() + tooMany);
            m_first = first;
            endRemoveRows();
        } else {
            m_lines.erase(m_lines.begin(), m_lines.begin() + tooMany);
            m_first = first;
        }
        while (!shown.isEmpty() && shown.first() < first)
            shown.removeFirst();
    }
    if (!shown.isEmpty()) {
        beginInsertRows({}, rowCountNow(), rowCountNow() + int(shown.size()) - 1);
        m_shown.insert(m_shown.end(), shown.begin(), shown.end());
        endInsertRows();
    }
    if (newService) {
        m_services.sort();
        emit servicesChanged();
    }
    emit countChanged();
}

void LogModel::refilter() {
    beginResetModel();
    m_shown.clear();
    for (size_t i = 0; i < m_lines.size(); ++i)
        if (matches(m_lines[i]))
            m_shown.push_back(m_first + qint64(i));
    endResetModel();
    emit filterChanged();
    emit countChanged();
}

void LogModel::setService(const QString &service) {
    if (service == m_service)
        return;
    m_service = service;
    refilter();
}

void LogModel::setSearch(const QString &search) {
    if (search == m_search)
        return;
    m_search = search;
    refilter();
}

bool LogModel::hasError() const {
    return std::any_of(m_shown.rbegin(), m_shown.rend(), [this](qint64 n) { return m_lines[size_t(n - m_first)].level == 2; });
}

QString LogModel::text() const {
    QStringList out;
    for (const qint64 n : m_shown) {
        const Line &line = m_lines[size_t(n - m_first)];
        QStringList parts;
        for (const QString &part : {line.time, line.service, line.text})
            if (!part.isEmpty())
                parts << part;
        out << parts.join("  ");
    }
    return out.join('\n');
}

QString LogModel::errorContext(int lines) const {
    int last = -1;
    for (int i = rowCountNow() - 1; i >= 0 && last < 0; --i)
        if (m_lines[size_t(m_shown[size_t(i)] - m_first)].level == 2)
            last = i;
    if (last < 0)
        last = rowCountNow() - 1;
    QStringList out;
    for (int i = qMax(0, last - lines * 3 / 4); i < qMin(rowCountNow(), last + lines / 4 + 1); ++i) {
        const Line &line = m_lines[size_t(m_shown[size_t(i)] - m_first)];
        out << (line.time + " " + line.service + " " + line.text).trimmed();
    }
    return out.join('\n');
}
