#include "LaunchStore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <utility>

namespace {

const QString nameKey = QStringLiteral("name");
const QString typeKey = QStringLiteral("type");
const QString pathKey = QStringLiteral("path");

const QString executableType = QStringLiteral("exe");
const QString scriptType = QStringLiteral("script");

} // namespace

LaunchStore::LaunchStore(const QString &configurationPath)
    : m_configurationPath(configurationPath)
{
}

std::optional<QList<LaunchOption>> LaunchStore::loadAll(QString *errorMessage) const
{
    const auto array = readOptions(errorMessage);
    if (!array)
        return std::nullopt;

    QList<LaunchOption> options;
    for (const QJsonValue &value : *array) {
        const QJsonObject object = value.toObject();
        const bool isScript = object.value(typeKey).toString() == scriptType;
        options.append({object.value(nameKey).toString(),
                        isScript ? LaunchOption::Type::Script : LaunchOption::Type::Executable,
                        object.value(pathKey).toString()});
    }
    return options;
}

bool LaunchStore::add(const LaunchOption &option, QString *errorMessage) const
{
    auto options = readOptions(errorMessage);
    if (!options)
        return false;

    for (const QJsonValue &value : std::as_const(*options)) {
        const QString name = value.toObject().value(nameKey).toString();
        if (name.compare(option.name, Qt::CaseInsensitive) == 0) {
            *errorMessage = tr("A launch option named \"%1\" already exists.").arg(name);
            return false;
        }
    }

    const bool isScript = option.type == LaunchOption::Type::Script;
    options->append(QJsonObject{{nameKey, option.name},
                                {typeKey, isScript ? scriptType : executableType},
                                {pathKey, option.path}});
    return writeOptions(*options, errorMessage);
}

std::optional<QJsonArray> LaunchStore::readOptions(QString *errorMessage) const
{
    QFile file(filePath());
    if (!file.exists())
        return QJsonArray();
    if (!file.open(QIODevice::ReadOnly)) {
        *errorMessage = tr("Could not read launch.json: %1").arg(file.errorString());
        return std::nullopt;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *errorMessage = tr("Could not read launch.json: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    if (!document.isArray()) {
        *errorMessage = tr("Could not read launch.json: it does not contain a list.");
        return std::nullopt;
    }
    return document.array();
}

bool LaunchStore::writeOptions(const QJsonArray &options, QString *errorMessage) const
{
    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(options).toJson()) < 0
        || !file.commit()) {
        *errorMessage = tr("Could not write launch.json: %1").arg(file.errorString());
        return false;
    }
    return true;
}

QString LaunchStore::filePath() const
{
    return QDir(m_configurationPath).filePath(QStringLiteral("launch.json"));
}
