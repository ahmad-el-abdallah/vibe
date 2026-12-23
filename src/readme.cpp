#include "readme.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QSvgRenderer>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>

namespace readme {

namespace {

QString attribute(const QString &tag, const QString &name) {
    const QRegularExpression pattern("\\b" + name + "\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s>]+))",
                                     QRegularExpression::CaseInsensitiveOption);
    const auto match = pattern.match(tag);
    for (int i = 1; i <= 3; ++i)
        if (!match.captured(i).isEmpty())
            return match.captured(i).trimmed();
    return {};
}

// Code samples and comments can hold images nobody sees. Blanked, not removed,
// so positions stay the same.
QString withoutCode(QString text) {
    static const QList<QRegularExpression> hidden{
        QRegularExpression("<!--.*?-->", QRegularExpression::DotMatchesEverythingOption),
        QRegularExpression("^ {0,3}(```+|~~~+)[^\\n]*\\n.*?(?:^ {0,3}\\1[^\\n]*$|\\z)",
                           QRegularExpression::DotMatchesEverythingOption | QRegularExpression::MultilineOption),
        QRegularExpression("(?<!`)(`+)(?!`)[^\\n]*?(?<!`)\\1(?!`)")};
    for (const auto &pattern : hidden) {
        for (auto it = pattern.globalMatch(QString(text)); it.hasNext();) {
            const auto match = it.next();
            text.replace(match.capturedStart(), match.capturedLength(), QString(match.capturedLength(), ' '));
        }
    }
    return text;
}

} // namespace

QList<Image> images(const QString &readme) {
    const QString text = withoutCode(readme.left(512 * 1024));
    QList<QPair<qsizetype, Image>> found;

    // ![alt](source "title"), where the source may be in <angle brackets>.
    static const QRegularExpression inlined("!\\[([^\\]]*)\\]\\(\\s*(?:<([^>]+)>|([^\\s)]+))[^)]*\\)");
    for (auto it = inlined.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        found.append({m.capturedStart(), {m.captured(2).isEmpty() ? m.captured(3) : m.captured(2), m.captured(1)}});
    }
    // ![alt][name] with [name]: source further down.
    static const QRegularExpression definition("^ {0,3}\\[([^\\]]+)\\]:\\s*<?([^\\s>]+)>?", QRegularExpression::MultilineOption);
    QHash<QString, QString> references;
    for (auto it = definition.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        references.insert(m.captured(1).toLower(), m.captured(2));
    }
    static const QRegularExpression referenced("!\\[([^\\]]*)\\](?:\\[([^\\]]*)\\])?(?!\\()");
    for (auto it = referenced.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString name = m.captured(2).isEmpty() ? m.captured(1) : m.captured(2);
        if (const QString source = references.value(name.toLower()); !source.isEmpty())
            found.append({m.capturedStart(), {source, m.captured(1)}});
    }
    static const QRegularExpression html("<img\\b[^>]*>", QRegularExpression::CaseInsensitiveOption);
    for (auto it = html.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        if (const QString source = attribute(m.captured(), "src"); !source.isEmpty())
            found.append({m.capturedStart(), {QString(source).replace("&amp;", "&"), attribute(m.captured(), "alt")}});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<Image> out;
    for (const auto &entry : found)
        out << entry.second;
    return out;
}

bool generated(const QString &source) {
    const QUrl url(source);
    const QString host = url.host().toLower(), path = url.path().toLower();
    if (host.isEmpty()) {
        // A badge saved in the repository is still a badge.
        const QString file = QFileInfo(path).fileName();
        return file.contains("badge") || file.startsWith("shield");
    }
    static const QStringList services{
        "shields.io", "badgen.net", "badge.fury.io", "badge.buildkite.com", "forthebadge.com", "codecov.io", "coveralls.io",
        "travis-ci.org", "travis-ci.com", "circleci.com", "ci.appveyor.com", "app.netlify.com", "api.netlify.com",
        "snyk.io", "sonarcloud.io", "codacy.com", "codeclimate.com", "readthedocs.org", "isitmaintained.com",
        "opencollective.com", "contrib.rocks", "star-history.com", "starchart.cc", "komarev.com", "visitor-badge.laobi.icu",
        "hits.seeyoufarm.com", "img.badgesize.io", "deps.rs", "docs.rs", "goreportcard.com", "godoc.org", "pkg.go.dev",
        "skillicons.dev", "capsule-render.vercel.app", "readme-typing-svg.demolab.com", "readme-typing-svg.herokuapp.com",
        "github-readme-stats.vercel.app", "github-readme-streak-stats.herokuapp.com", "streak-stats.demolab.com",
        "github-profile-trophy.vercel.app", "github-readme-activity-graph.vercel.app", "spotify-github-profile.vercel.app",
        "deepwiki.com", "trendshift.io", "herokucdn.com", "deploy.workers.cloudflare.com", "ko-fi.com", "buymeacoffee.com"};
    for (const QString &service : services)
        if (host == service || host.endsWith("." + service))
            return true;
    static const QRegularExpression words("capsule-render|readme-typing|readme-stats|streak-stats|/badges?(/|\\.|$)|badge\\.svg|/workflows/");
    return words.match(host + path).hasMatch();
}

bool githubHost(const QString &address) {
    const QUrl url(address);
    const QString host = url.host().toLower();
    static const QRegularExpression uploads("^github-production-user-asset-[a-z0-9]+\\.s3\\.amazonaws\\.com$");
    return url.scheme() == "https" && url.userInfo().isEmpty()
           && (host == "github.com" || host.endsWith(".githubusercontent.com") || uploads.match(host).hasMatch());
}

Place place(const QString &source, const QString &readmePath, const QString &fullName) {
    Place at;
    if (source.startsWith("//") || source.startsWith("data:") || source.contains('\0'))
        return at;
    const QUrl url(source);
    auto cleaned = [](const QString &path) {
        const QString clean = QDir::cleanPath("/" + path).mid(1);
        return clean.isEmpty() || clean.startsWith("..") ? QString() : clean;
    };
    if (url.host().isEmpty()) {
        if (!url.scheme().isEmpty())
            return at;
        const QString path = QUrl::fromPercentEncoding(source.section('#', 0, 0).section('?', 0, 0).toUtf8());
        // cleanPath() on an absolute path can't climb out of the repository.
        const QString folder = QFileInfo(readmePath).path();
        at.path = cleaned(path.startsWith('/') || folder == "." ? path : folder + "/" + path);
        return at;
    }
    if (!githubHost(source))
        return at;
    // A full address of a file in this same repository is that file.
    const QStringList parts = url.path().split('/', Qt::SkipEmptyParts);
    const bool raw = url.host() == "raw.githubusercontent.com";
    if (parts.size() > (raw ? 3 : 4) && (parts[0] + "/" + parts[1]).compare(fullName, Qt::CaseInsensitive) == 0
        && (raw || parts[2] == "blob" || parts[2] == "raw")) {
        QStringList rest = parts.mid(raw ? 2 : 3);
        if (rest.size() > 3 && rest[0] == "refs" && rest[1] == "heads")
            rest = rest.mid(2);
        at.path = cleaned(rest.mid(1).join('/'));
        return at;
    }
    at.url = source;
    return at;
}

const QStringList &fileNames() {
    static const QStringList names{"README.md", "readme.md", "Readme.md", ".github/README.md", "docs/README.md",
                                   "README.markdown", "README.rst", "README"};
    return names;
}

QString findIn(const QString &folder) {
    for (const QString &name : fileNames())
        if (QFileInfo(folder + "/" + name).isFile())
            return name;
    return {};
}

bool svgSupported(const QByteArray &svg) {
    // Qt draws SVG's static core. What it leaves out would make a broken
    // picture, so a file that leans on it counts as having none.
    static const QSet<QString> unsupported{"foreignObject", "animateTransform", "animateMotion", "script", "clipPath"
#if QT_VERSION < QT_VERSION_CHECK(6, 7, 0)
                                           , "filter", "mask", "pattern", "marker"
#endif
    };
    QXmlStreamReader xml(svg);
    QSet<QString> used, defined;
    int depth = 0;
    bool root = false;
    static const QRegularExpression reference("url\\(\\s*['\"]?#([^)'\"]+)");
    QHash<QString, QString> kinds;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::DTD && xml.text().contains(QLatin1String("<!ENTITY")))
            return false;
        if (token == QXmlStreamReader::EndElement)
            --depth;
        if (token != QXmlStreamReader::StartElement)
            continue;
        const QString name = xml.name().toString();
        if (depth++ == 0) {
            if (name != "svg")
                return false;
            root = true;
        }
        if (name == "foreignObject" || name == "script")
            return false;
        const QString id = xml.attributes().value("id").toString();
        if (unsupported.contains(name)) {
            // A clip that is one plain rectangle is what design tools add
            // around the whole picture; leaving it out changes nothing.
            if (name == "clipPath") {
                bool plain = false;
                int children = 0;
                while (xml.readNextStartElement()) {
                    ++children;
                    plain = xml.name() == QLatin1String("rect") && !xml.attributes().hasAttribute("rx");
                    xml.skipCurrentElement();
                }
                --depth;
                if (children == 1 && plain)
                    continue;
            }
            kinds.insert(id, name);
        }
        if (name == "style") {
            const QString css = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            --depth;
            static const QRegularExpression hard("@keyframes|@import|@font-face|animation|var\\(|:root|clip-path");
            if (hard.match(css).hasMatch())
                return false;
            continue;
        }
        for (const auto &attr : xml.attributes()) {
            const QString value = attr.value().toString();
            if (value.contains("var("))
                return false;
            for (auto it = reference.globalMatch(value); it.hasNext();)
                used.insert(it.next().captured(1));
            // An outside file is never loaded.
            if (attr.name() == QLatin1String("href") && name == "image" && !value.startsWith("data:image/"))
                return false;
        }
    }
    if (xml.hasError() || !root)
        return false;
    for (const QString &id : used)
        if (kinds.contains(id))
            return false;
    return QSvgRenderer(svg).isValid();
}

} // namespace readme
