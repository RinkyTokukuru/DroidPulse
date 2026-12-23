#include "core/inc/redaction.hpp"

#include <QRegularExpression>

QString maskSecrets(QString text)
{
    // Match HTTP headers first, because their values may contain spaces and semicolons.
    static const QRegularExpression headers(
        R"((?i)(\b(?:authorization|proxy-authorization|set-cookie|cookie)\s*[:=]\s*)[^\r\n]+)");
    static const QRegularExpression bearer(
        R"((?i)(\b(?:Bearer|Basic)[ \t]+)[\w.~+/\-=]+)");
    static const QRegularExpression pairs(
        R"regex((?i)((?<![\w])(?:password|passwd|passphrase|pwd|token|(?:access|refresh|id|auth|x-auth)[_-]?token|(?:x-)?api[_-]?key|(?:client[_-]?)?secret|session[_-]?id|authorization|cookie|пароль)["']?\s*[:=]\s*)(?:"[^"\r\n]*"|'[^'\r\n]*'|[^\s&;,#}\]]+))regex");
    static const QRegularExpression url(R"((://[^/\s:@]+:)[^@\s/]+@)");
    return text.replace(headers, "\\1***").replace(bearer, "\\1***")
        .replace(pairs, "\\1***").replace(url, "\\1***@");
}
