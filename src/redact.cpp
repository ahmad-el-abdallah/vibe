#include "redact.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QList>
#include <QRegularExpression>

namespace redact {

namespace {

struct Rule {
    const char *what;
    QRegularExpression pattern;
    int secret; // which group holds the secret; the rest stays readable
};

const QList<Rule> &rules() {
    static const auto i = QRegularExpression::CaseInsensitiveOption;
    static const QList<Rule> list{
        {QT_TRANSLATE_NOOP("redact", "Private key"), QRegularExpression("(-----BEGIN [A-Z ]*PRIVATE KEY-----[\\s\\S]*?(?:-----END [A-Z ]*PRIVATE KEY-----|\\z))"), 1},
        {QT_TRANSLATE_NOOP("redact", "GitHub token"), QRegularExpression("\\b(gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})"), 1},
        {QT_TRANSLATE_NOOP("redact", "AWS key"), QRegularExpression("\\b((?:AKIA|ASIA)[A-Z0-9]{16})\\b"), 1},
        {QT_TRANSLATE_NOOP("redact", "API key"), QRegularExpression("\\b(sk-[A-Za-z0-9_-]{20,}|sk_(?:live|test)_[A-Za-z0-9]{16,}|rk_live_[A-Za-z0-9]{16,}|"
                                                                    "AIza[A-Za-z0-9_-]{35}|glpat-[A-Za-z0-9_-]{20,}|npm_[A-Za-z0-9]{36}|hf_[A-Za-z0-9]{30,}|"
                                                                    "xox[abprs]-[A-Za-z0-9-]{10,}|SG\\.[A-Za-z0-9_-]{16,}\\.[A-Za-z0-9_-]{16,})"), 1},
        {QT_TRANSLATE_NOOP("redact", "Sign-in token"), QRegularExpression("\\b(eyJ[A-Za-z0-9_-]{10,}\\.eyJ[A-Za-z0-9_-]{10,}\\.[A-Za-z0-9_-]{10,})"), 1},
        {QT_TRANSLATE_NOOP("redact", "Sign-in token"), QRegularExpression("\\b(?:authorization|proxy-authorization)[\"']?\\s*[:=]\\s*[\"']?(?:bearer|basic|token)?\\s*([A-Za-z0-9+/_.=-]{8,})", i), 1},
        {QT_TRANSLATE_NOOP("redact", "Sign-in token"), QRegularExpression("\\bbearer\\s+([A-Za-z0-9+/_.=-]{16,})", i), 1},
        {QT_TRANSLATE_NOOP("redact", "Password in an address"), QRegularExpression("\\b[a-z][a-z0-9+.-]*://[^\\s:/@]*:([^\\s@/]+)@", i), 1},
        // NAME=value and "name": "value", where the name says it is a secret.
        {QT_TRANSLATE_NOOP("redact", "Password"), QRegularExpression("(?:\\b|_)(?:password|passwd|pwd|passphrase|secret|secret[_-]?key|api[_-]?key|access[_-]?key|auth[_-]?token|access[_-]?token|refresh[_-]?token|client[_-]?secret|private[_-]?key|token)"
                                                                     "[\"']?\\s*[:=]\\s*(?:\"([^\"\\n]{4,})\"|'([^'\\n]{4,})'|([^\\s\"',;&]{4,}))", i), 0},
    };
    return list;
}

// Values that only name a secret: ${DB_PASSWORD}, os.environ["X"], changeme.
bool placeholder(const QString &value) {
    static const QRegularExpression reference(
        "^(\\$|%|<|\\{\\{|process\\.env|os\\.|env[.(\\[]|getenv|config[.(\\[]|settings\\.|self\\.|this\\.|args\\.|request\\.|None\\b|null\\b|nil\\b|true\\b|false\\b|undefined|"
        "x{3,}|\\*{3,}|\\.{3}|your[_-]|change[_-]?me|example|placeholder|dummy|required|optional|str\\b|string\\b|String\\b|int\\b|bool)",
        QRegularExpression::CaseInsensitiveOption);
    // A call or a variable, not a literal: get_token(), user.password.
    static const QRegularExpression code("^[A-Za-z_][A-Za-z0-9_]*(\\.[A-Za-z_][A-Za-z0-9_]*)*[(\\[]|^[a-z_]+\\.[a-z_.]+$");
    return reference.match(value).hasMatch() || code.match(value).hasMatch();
}

} // namespace

QString hide(const QString &source) {
    QString text = source;
    for (const Rule &rule : rules()) {
        qsizetype from = 0;
        while (true) {
            const auto m = rule.pattern.match(text, from);
            if (!m.hasMatch())
                break;
            int group = rule.secret;
            for (int g = 1; group == 0 && g <= 3; ++g)
                if (m.capturedLength(g) > 0)
                    group = g;
            if (group == 0 || m.captured(group) == "[hidden]") {
                from = m.capturedEnd();
                continue;
            }
            // Hiding too much costs nothing here, so placeholders go too.
            text.replace(m.capturedStart(group), m.capturedLength(group), "[hidden]");
            from = m.capturedStart(group) + 8;
        }
    }
    return text;
}

QList<Finding> find(const QString &text) {
    QList<Finding> found;
    for (const Rule &rule : rules()) {
        for (auto it = rule.pattern.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            QString value = m.captured(rule.secret);
            bool quoted = true;
            if (rule.secret == 0) {
                value = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
                quoted = !value.isEmpty();
                if (!quoted)
                    value = m.captured(3);
            }
            if (placeholder(value))
                continue;
            // A loose NAME=value must look like a secret, or every form
            // field called "password" would stop a push.
            static const QRegularExpression digit("\\d"), letter("[A-Za-z]");
            if (rule.secret == 0 && (value.size() < 8 || value.contains(' ') || !value.contains(digit) || !value.contains(letter)))
                continue;
            found << Finding{QCoreApplication::translate("redact", rule.what), int(text.left(m.capturedStart()).count('\n')) + 1};
        }
    }
    return found;
}

bool secretFile(const QString &path) {
    const QString name = QFileInfo(path).fileName().toLower();
    if (name == ".env" || (name.startsWith(".env.") && !name.contains("example") && !name.contains("sample") && !name.contains("template") && !name.contains("dist")))
        return true;
    static const QStringList names{"id_rsa", "id_dsa", "id_ecdsa", "id_ed25519", ".netrc", ".npmrc", ".pypirc", ".pgpass", "credentials.json",
                                   "service-account.json", "secrets.yml", "secrets.yaml", "keystore.properties", ".htpasswd", "kaggle.json"};
    return names.contains(name) || name.endsWith(".pem") || name.endsWith(".key") || name.endsWith(".p12") || name.endsWith(".pfx")
           || name.endsWith(".jks") || name.endsWith(".keystore") || name.endsWith(".kdbx");
}

QString unwantedFolder(const QString &path) {
    static const QStringList folders{"node_modules", "venv", ".venv", "__pycache__", ".gradle", ".pytest_cache", ".tox", ".mypy_cache"};
    for (const QString &part : path.split('/'))
        if (folders.contains(part))
            return part;
    return {};
}

} // namespace redact
