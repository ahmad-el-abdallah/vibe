#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QQuickImageProvider>
#include <QQueue>
#include <QSize>
#include <QStringList>

class QNetworkAccessManager;

// A project's picture is the first real image in its README, or none at all.
// Images are kept by their git blob id, scaled down, in ~/.cache/vibe.
class Pictures : public QObject {
    Q_OBJECT
public:
    struct Info {
        QString oid;     // empty: this project has no picture
        QSize size;
        QColor tint;     // the picture's main colour
        QStringList gallery; // the README's other images, for local projects
        bool known = false;  // false until the README has been read
    };
    struct Request {
        QString key;       // what info() is asked with
        QString path;      // the clone on this computer, if there is one
        QString fullName, readmePath, readmeOid; // on GitHub, otherwise
    };

    explicit Pictures(QObject *parent = nullptr);
    ~Pictures() override;

    Info info(const QString &key) const { return m_info.value(key); }
    void request(const Request &request);
    void add(const QString &key, const Info &info) { m_info.insert(key, info); }
    // Demo mode's own images, from the binary.
    Info addBuiltin(const QString &key, const QString &resource, const QStringList &gallery = {});

    // Git's name for a file's content.
    static QString blobId(const QByteArray &content);
    static QString cachePath(const QString &oid);
    // Checks, scales and keeps an image; an Info with no oid if Qt can't draw it.
    static Info store(const QByteArray &content);
    static QColor mainColour(const QImage &image);
    static Info readLocal(const QString &folder, int galleryLimit = 12);

signals:
    void ready(const QString &key);

private:
    void next();
    void fetch(const Request &request);
    void tryImages(const Request &request, QStringList sources);
    void finish(const Request &request, const Info &info);
    void save();
    static QJsonObject toJson(const Info &info);
    static Info fromJson(const QJsonObject &object);

    QHash<QString, Info> m_info;
    QJsonObject m_index; // "owner/name@readme-oid" -> Info, so nothing is fetched twice
    QQueue<Request> m_queue;
    int m_active = 0;
    QNetworkAccessManager *m_network = nullptr;
};

// image://picture/<oid>/<fit|square|cover>/<corner radius in pixels>
class PictureProvider : public QQuickImageProvider {
public:
    PictureProvider() : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};

// image://icon/<name>/<rrggbb>: Vibe's own line icons in any colour.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
