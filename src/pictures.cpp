#include "pictures.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QtConcurrent>
#include <algorithm>

#include "proc.h"
#include "readme.h"
#include "util.h"

namespace {

constexpr qint64 maxBytes = 25 * 1024 * 1024;
constexpr int maxSide = 1440; // enough for the opened gallery on a 4K screen

bool isSvg(const QByteArray &content) {
    const QByteArray start = content.left(2048);
    return start.contains("<svg") || (start.trimmed().startsWith("<?xml") && content.contains("<svg"));
}

QString indexFile() { return util::cacheDir() + "/pictures.json"; }

QImage drawSvg(const QByteArray &content, const QSize &size) {
    QSvgRenderer renderer(content);
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}

} // namespace

Pictures::Pictures(QObject *parent) : QObject(parent), m_index(util::readJson(indexFile())) {}
Pictures::~Pictures() = default;

QString Pictures::blobId(const QByteArray &content) {
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData("blob " + QByteArray::number(content.size()) + '\0');
    hash.addData(content);
    return QString::fromLatin1(hash.result().toHex());
}

QString Pictures::cachePath(const QString &oid) {
    if (oid.startsWith(':'))
        return oid; // built into the binary, for demo mode
    return util::cacheDir() + "/pictures/" + oid;
}

QColor Pictures::mainColour(const QImage &source) {
    const QImage image = source.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32);
    // The hue that covers most of the picture, with vivid pixels counting a little more.
    struct Bin { double weight = 0, r = 0, g = 0, b = 0; } bins[18], all;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() < 128)
                continue;
            float h, s, v;
            c.getHsvF(&h, &s, &v);
            auto add = [&](Bin &bin, double weight) {
                bin.weight += weight;
                bin.r += c.redF() * weight;
                bin.g += c.greenF() * weight;
                bin.b += c.blueF() * weight;
            };
            add(all, 1);
            if (h >= 0)
                add(bins[int(h * 17.999)], double(s) * v);
        }
    }
    if (all.weight == 0)
        return QColor("#8d93b4");
    const Bin &best = *std::max_element(std::begin(bins), std::end(bins), [](const Bin &a, const Bin &b) { return a.weight < b.weight; });
    const Bin &use = best.weight > all.weight * 0.01 ? best : all;
    return QColor::fromRgbF(use.r / use.weight, use.g / use.weight, use.b / use.weight);
}

Pictures::Info Pictures::store(const QByteArray &content) {
    Info info;
    info.known = true;
    if (content.isEmpty() || content.size() >= maxBytes)
        return info;
    const QString oid = blobId(content);
    QImage image;
    QByteArray keep;
    if (isSvg(content)) {
        if (!readme::svgSupported(content))
            return info;
        info.size = QSvgRenderer(content).defaultSize();
        if (info.size.isEmpty() || info.size.width() > 20000 || info.size.height() > 20000)
            return info;
        image = drawSvg(content, info.size.scaled(256, 256, Qt::KeepAspectRatio).expandedTo({1, 1}));
        keep = content;
    } else {
        QBuffer buffer;
        buffer.setData(content);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        info.size = reader.size();
        if (info.size.width() > maxSide || info.size.height() > maxSide)
            reader.setScaledSize(info.size.scaled(maxSide, maxSide, Qt::KeepAspectRatio));
        image = reader.read();
        if (image.isNull())
            return info;
        info.size = image.size();
        if (content.size() < 300 * 1024 && !reader.scaledSize().isValid()) {
            keep = content;
        } else {
            QBuffer out(&keep);
            image.save(&out, image.hasAlphaChannel() ? "PNG" : "JPG", image.hasAlphaChannel() ? 60 : 88);
        }
    }
    // An image with nothing in it is no picture either.
    const QImage small = image.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    bool visible = false;
    for (int y = 0; y < small.height() && !visible; ++y)
        for (int x = 0; x < small.width() && !visible; ++x)
            visible = qAlpha(small.pixel(x, y)) > 16;
    if (!visible || image.width() < 8 || image.height() < 8)
        return info;
    info.tint = mainColour(image);
    if (QFile::exists(cachePath(oid)) || util::writeFile(cachePath(oid), keep))
        info.oid = oid;
    return info;
}

Pictures::Info Pictures::readLocal(const QString &folder, int galleryLimit) {
    Info info;
    info.known = true;
    const QString file = readme::findIn(folder);
    if (file.isEmpty())
        return info;
    bool first = true;
    QStringList seen;
    for (const auto &image : readme::images(QString::fromUtf8(util::readFile(folder + "/" + file, 1024 * 1024)))) {
        if (readme::generated(image.source))
            continue;
        const auto place = readme::place(image.source, file, {});
        if (place.path.isEmpty() || seen.contains(place.path))
            continue; // on another host: only the GitHub fetch can load it
        seen << place.path;
        // A link in the repository must not reach files outside it.
        const QString real = QFileInfo(folder + "/" + place.path).canonicalFilePath();
        if (real.isEmpty() || !util::inside(real, QFileInfo(folder).canonicalFilePath())) {
            first = false;
            continue;
        }
        const Info one = store(util::readFile(real, maxBytes));
        if (first) {
            // The first image is the picture. If it can't be drawn, there is none.
            info.oid = one.oid;
            info.size = one.size;
            info.tint = one.tint;
            first = false;
        } else if (!one.oid.isEmpty() && !info.gallery.contains(one.oid) && one.oid != info.oid) {
            info.gallery << one.oid;
        }
        if (info.gallery.size() >= galleryLimit)
            break;
    }
    return info;
}

Pictures::Info Pictures::addBuiltin(const QString &key, const QString &resource, const QStringList &gallery) {
    Info info;
    info.known = true;
    if (!resource.isEmpty()) {
        QImageReader reader(resource);
        const QImage image = reader.read();
        info.oid = resource;
        info.size = image.size();
        info.tint = mainColour(image);
        info.gallery = gallery;
    }
    m_info.insert(key, info);
    return info;
}

QJsonObject Pictures::toJson(const Info &info) {
    return {{"oid", info.oid}, {"w", info.size.width()}, {"h", info.size.height()}, {"tint", info.tint.name()}};
}

Pictures::Info Pictures::fromJson(const QJsonObject &o) {
    Info info;
    info.oid = o["oid"].toString();
    info.size = {o["w"].toInt(), o["h"].toInt()};
    info.tint = QColor(o["tint"].toString());
    info.known = true;
    return info;
}

void Pictures::request(const Request &request) {
    // The command line shows no pictures, and Qt aborts when text is drawn without a QGuiApplication.
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
    // What was found last time shows at once.
    const QString id = request.path.isEmpty() ? request.fullName + "@" + request.readmeOid : request.path;
    if (!m_info.value(request.key).known && m_index.contains(id)) {
        const Info info = fromJson(m_index[id].toObject());
        if (info.oid.isEmpty() || QFile::exists(cachePath(info.oid))) {
            m_info.insert(request.key, info);
            if (request.path.isEmpty())
                return; // the same README blob has the same picture
        }
    } else if (request.path.isEmpty() && m_index.contains(id)) {
        return;
    }
    if (request.path.isEmpty() && request.readmeOid.isEmpty()) {
        Info none;
        none.known = true;
        m_info.insert(request.key, none);
        return;
    }
    m_queue.enqueue(request);
    next();
}

void Pictures::next() {
    while (m_active < 4 && !m_queue.isEmpty()) {
        const Request request = m_queue.dequeue();
        ++m_active;
        if (request.path.isEmpty()) {
            fetch(request);
            continue;
        }
        auto *watcher = new QFutureWatcher<Info>(this);
        connect(watcher, &QFutureWatcher<Info>::finished, this, [this, watcher, request] {
            watcher->deleteLater();
            finish(request, watcher->result());
        });
        watcher->setFuture(QtConcurrent::run([path = request.path] { return readLocal(path); }));
    }
}

void Pictures::finish(const Request &request, const Info &info) {
    --m_active;
    const QString id = request.path.isEmpty() ? request.fullName + "@" + request.readmeOid : request.path;
    const QJsonObject json = toJson(info);
    if (m_index[id].toObject() != json) {
        m_index.insert(id, json);
        save();
    }
    const Info before = m_info.value(request.key);
    m_info.insert(request.key, info);
    if (!before.known || before.oid != info.oid || before.gallery != info.gallery)
        emit ready(request.key);
    next();
}

void Pictures::save() { util::writeJson(indexFile(), m_index); }

void Pictures::fetch(const Request &request) {
    proc::start(this, {"gh", {"api", "-H", "Accept: application/vnd.github.raw", "repos/" + request.fullName + "/git/blobs/" + request.readmeOid},
                       {}, {}, 30000, {}}, [this, request](const proc::Result &r) {
        if (!r.ok()) {
            // Not an answer about the README, so nothing is remembered.
            --m_active;
            next();
            return;
        }
        QStringList sources;
        for (const auto &image : readme::images(QString::fromUtf8(r.out)))
            if (!readme::generated(image.source) && readme::place(image.source, request.readmePath, request.fullName).valid())
                sources << image.source;
        tryImages(request, sources.mid(0, 1));
    });
}

void Pictures::tryImages(const Request &request, QStringList sources) {
    if (sources.isEmpty()) {
        Info none;
        none.known = true;
        finish(request, none);
        return;
    }
    const auto place = readme::place(sources.takeFirst(), request.readmePath, request.fullName);
    if (!place.path.isEmpty()) {
        const QString path = QString::fromUtf8(QUrl::toPercentEncoding(place.path, "/"));
        proc::start(this, {"gh", {"api", "-H", "Accept: application/vnd.github.raw", "repos/" + request.fullName + "/contents/" + path},
                           {}, {}, 60000, {}}, [this, request](const proc::Result &r) {
            finish(request, r.ok() ? store(r.out) : store({}));
        });
        return;
    }
    // An image uploaded to an issue or a comment. Created here, because most
    // people never need it.
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest get{QUrl(place.url)};
    get.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    get.setTransferTimeout(30000);
    QNetworkReply *reply = m_network->get(get);
    connect(reply, &QNetworkReply::redirected, reply, [reply](const QUrl &to) {
        if (readme::githubHost(to.toString(QUrl::FullyEncoded)))
            emit reply->redirectAllowed();
        else
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) {
        if (got > maxBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, request] {
        reply->deleteLater();
        finish(request, store(reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray()));
    });
}

QImage PictureProvider::requestImage(const QString &id, QSize *size, const QSize &requested) {
    // The id's own slashes come with demo images, so the options are at the end.
    const QString oid = id.section('/', 0, -3), mode = id.section('/', -2, -2);
    const qreal radius = id.section('/', -1).toDouble();
    const QString path = Pictures::cachePath(oid);
    const QSize box = requested.isEmpty() ? QSize(256, 256) : requested;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const bool svg = isSvg(file.peek(4096));
    QSvgRenderer renderer;
    QImageReader reader(&file);
    QSize natural;
    if (svg) {
        renderer.load(file.readAll());
        natural = renderer.defaultSize();
    } else {
        natural = reader.size();
    }
    if (natural.isEmpty())
        return {};

    // How large the whole picture is drawn, and which part of it is kept.
    const bool wide = natural.width() > natural.height() * 1.25, tall = natural.height() > natural.width() * 1.25;
    const bool fill = mode == "cover" || (mode == "square" && (wide || tall));
    const QSize scaled = natural.scaled(box, fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio).expandedTo({1, 1});
    QImage image;
    if (svg) {
        image = QImage(scaled, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
    } else {
        reader.setScaledSize(scaled);
        image = reader.read();
    }
    if (image.isNull())
        return {};
    if (fill) // from the top left: where a wide logo has its mark
        image = image.copy(QRect(QPoint(0, 0), box.boundedTo(image.size())));
    if (radius > 0) {
        QImage rounded(image.size(), QImage::Format_ARGB32_Premultiplied);
        rounded.fill(Qt::transparent);
        QPainter painter(&rounded);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(rounded.rect(), radius, radius);
        painter.setClipPath(path);
        painter.drawImage(0, 0, image);
        painter.end();
        image = rounded;
    }
    if (size)
        *size = image.size();
    return image;
}

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requested) {
    QByteArray svg = util::readFile(":/icons/" + id.section('/', 0, 0) + ".svg");
    const QByteArray colour = "#" + id.section('/', 1, 1).toLatin1();
    svg.replace("#000", colour);
    svg.replace("currentColor", colour);
    const QSize box = requested.isEmpty() ? QSize(20, 20) : requested;
    if (size)
        *size = box;
    return drawSvg(svg, box);
}
