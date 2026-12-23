#include "matcher.h"

#include <algorithm>

#include "util.h"

namespace matcher {

Result match(const QList<Repo> &repos, const QList<scanner::Found> &found, const QString &vibeFolder,
             const QHash<QString, QString> &renames, const QString &sshConfig) {
    Result result;
    QSet<QString> keys;
    for (const Repo &repo : repos)
        keys.insert(repo.key());
    for (int i = 0; i < found.size(); ++i) {
        bool matched = false;
        for (const git::Remote &remote : found[i].remotes) {
            const auto url = RemoteUrl::parse(remote.url, sshConfig);
            if (!url)
                continue;
            QString key = url->key();
            if (!keys.contains(key) && url->github()) {
                const QString now = renames.value(url->fullName().toLower());
                if (now.isEmpty() && !result.unknown.contains(url->fullName()))
                    result.unknown << url->fullName();
                if (!now.isEmpty())
                    key = ("github.com/" + now).toLower();
            }
            if (keys.contains(key)) {
                matched = true;
                if (!result.clones[key].contains(i))
                    result.clones[key] << i;
            }
        }
        if (!matched)
            result.others << i;
    }
    for (QList<int> &list : result.clones)
        std::stable_sort(list.begin(), list.end(), [&](int a, int b) {
            auto rank = [&](int i) {
                const git::Location &at = found[i].location;
                return (at.kind == git::Location::Clone ? 0 : 10) + (util::inside(at.path, vibeFolder) ? 0 : 1);
            };
            return rank(a) != rank(b) ? rank(a) < rank(b) : found[a].location.path.size() < found[b].location.path.size();
        });
    return result;
}

} // namespace matcher
