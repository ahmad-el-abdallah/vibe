#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Finds the pictures in a README, in Markdown or HTML, in the order a reader
// sees them. The text is only searched, never run or shown as HTML.
namespace readme {

struct Image {
    QString source; // as written
    QString alt;
};

QList<Image> images(const QString &text);

// Badges and pictures a service draws on the fly say nothing about a project.
bool generated(const QString &source);

// Where an image is: a path in the repository, or an address on GitHub's hosts.
// Neither means Vibe doesn't load it.
struct Place {
    QString path; // relative to the repository's top folder
    QString url;
    bool valid() const { return !path.isEmpty() || !url.isEmpty(); }
};
Place place(const QString &source, const QString &readmePath, const QString &fullName);

// The usual names, in the order GitHub looks for them.
const QStringList &fileNames();
QString findIn(const QString &folder); // relative path, empty when there is none

bool githubHost(const QString &url);

// Whether Qt draws this SVG as its author meant it.
bool svgSupported(const QByteArray &svg);

} // namespace readme
