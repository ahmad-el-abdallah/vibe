#include "remoteurl.h"

#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

namespace {

// `Host work` / `HostName github.com` in ~/.ssh/config: the alias's real host.
QString sshHost(const QString &alias, const QString &config) {
    bool matches = false;
    static const QRegularExpression separator("[\\s=]+");
    for (const QString &raw : config.split('\n')) {
        const QStringList words = raw.trimmed().split(separator, Qt::SkipEmptyParts);
        if (words.size() < 2 || words[0].startsWith('#'))
            continue;
        if (words[0].compare("Host", Qt::CaseInsensitive) == 0)
            matches = words.mid(1).contains(alias, Qt::CaseInsensitive);
        else if (matches && words[0].compare("HostName", Qt::CaseInsensitive) == 0)
            return words[1];
    }
    return alias;
}

} // namespace

std::optional<RemoteUrl> RemoteUrl::parse(const QString &address, const QString &sshConfig) {
    const QString text = address.trimmed();
    RemoteUrl url;
    QString path;
    if (text.contains("://")) {
        const QUrl parsed(text);
        const QString scheme = parsed.scheme().toLower();
        if (!parsed.isValid() || parsed.host().isEmpty()
            || !QStringList{"https", "http", "ssh", "git", "git+ssh"}.contains(scheme))
            return std::nullopt;
        url.ssh = scheme.contains("ssh");
        url.host = parsed.host();
        path = parsed.path();
    } else {
        // git@github.com:owner/name.git, where the colon comes before any slash.
        static const QRegularExpression scp("^(?:[^@/:\\s]+@)?([^/:\\s]+):(?!/?/)(.+)$");
        const auto match = scp.match(text);
        if (!match.hasMatch())
            return std::nullopt;
        url.ssh = true;
        url.host = match.captured(1);
        path = match.captured(2);
    }
    if (url.ssh)
        url.host = sshHost(url.host, sshConfig);
    url.host = url.host.toLower();
    // GitHub also answers on these names.
    if (url.host == "www.github.com" || url.host == "ssh.github.com")
        url.host = "github.com";

    QStringList parts = path.split('/', Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return std::nullopt;
    url.name = parts.takeLast();
    if (url.name.endsWith(".git", Qt::CaseInsensitive))
        url.name.chop(4);
    url.owner = parts.join('/');
    if (url.name.isEmpty())
        return std::nullopt;
    return url;
}
