#include "Configuration.h"

#include <QRegularExpression>

QString Configuration::valueFromName(const QString &name)
{
    return name.trimmed().toLower().replace(QLatin1Char(' '), QLatin1Char('_'));
}

bool Configuration::isValidValue(const QString &value)
{
    static const QRegularExpression forbidden(QStringLiteral(R"([/\\:*?"<>|\x00-\x1f])"));
    static const QRegularExpression reserved(
        QStringLiteral(R"(^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\..*)?$)"));

    // Rejecting a trailing dot also rules out "." and "..".
    return !value.isEmpty()
        && !value.endsWith(QLatin1Char('.'))
        && !value.contains(forbidden)
        && !value.contains(reserved);
}
