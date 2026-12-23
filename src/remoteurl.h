#pragma once

#include <QString>
#include <optional>

// A git remote's address, taken apart. It never keeps a user name or password
// from the address, so nothing built from it can show or log one.
struct RemoteUrl {
    QString host, owner, name;
    bool ssh = false;

    // How two addresses of the same repository compare equal.
    QString key() const { return (host + "/" + owner + "/" + name).toLower(); }
    QString fullName() const { return owner + "/" + name; }
    bool github() const { return host.compare("github.com", Qt::CaseInsensitive) == 0; }

    // https, ssh:// and git@ addresses, with or without .git. sshConfig is the
    // text of ~/.ssh/config, whose Host aliases stand for real hosts.
    static std::optional<RemoteUrl> parse(const QString &url, const QString &sshConfig = {});
};
