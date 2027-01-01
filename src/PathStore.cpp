#include "PathStore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <utility>

namespace {

const QString nameKey = QStringLiteral("name");
const QString pathKey = QStringLiteral("path");

} // namespace

PathStore::PathStore(const QString &configurationPath)
    : m_configurationPath(configurationPath)
{
}

std::optional<QList<TargetPath>> PathStore::loadAll(QString *errorMessage) const
{
    const auto array = readPaths(errorMessage);
    if (!array)
        return std::nullopt;

    QList<TargetPath> paths;
    for (const QJsonValue &value : *array) {
        const QJsonObject object = value.toObject();
        paths.append({object.value(nameKey).toString(),
                      object.value(pathKey).toString()});
    }
    return paths;
}

bool PathStore::add(const TargetPath &targetPath, QString *errorMessage) const
{
    auto paths = readPaths(errorMessage);
    if (!paths)
        return false;

    for (const QJsonValue &value : std::as_const(*paths)) {
        const QString name = value.toObject().value(nameKey).toString();
        if (name.compare(targetPath.name, Qt::CaseInsensitive) == 0) {
            *errorMessage = tr("A path named \"%1\" already exists.").arg(name);
            return false;
        }
    }

    paths->append(QJsonObject{{nameKey, targetPath.name},
                              {pathKey, targetPath.path}});
    return writePaths(*paths, errorMessage);
}

bool PathStore::update(const QString &oldName,
                       const TargetPath &targetPath,
                       QString *errorMessage) const
{
    auto paths = readPaths(errorMessage);
    if (!paths)
        return false;

    qsizetype index = -1;
    for (qsizetype i = 0; i < paths->size(); ++i) {
        if (paths->at(i).toObject().value(nameKey).toString() == oldName) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        *errorMessage = tr("The path \"%1\" was not found in paths.json.").arg(oldName);
        return false;
    }

    for (qsizetype i = 0; i < paths->size(); ++i) {
        if (i == index)
            continue;
        const QString name = paths->at(i).toObject().value(nameKey).toString();
        if (name.compare(targetPath.name, Qt::CaseInsensitive) == 0) {
            *errorMessage = tr("A path named \"%1\" already exists.").arg(name);
            return false;
        }
    }

    (*paths)[index] = QJsonObject{{nameKey, targetPath.name},
                                  {pathKey, targetPath.path}};
    return writePaths(*paths, errorMessage);
}

bool PathStore::remove(const TargetPath &targetPath, QString *errorMessage) const
{
    const auto paths = readPaths(errorMessage);
    if (!paths)
        return false;

    QJsonArray updated;
    for (const QJsonValue &value : *paths) {
        if (value.toObject().value(nameKey).toString() == targetPath.name)
            continue;
        updated.append(value);
    }
    return writePaths(updated, errorMessage);
}

std::optional<QJsonArray> PathStore::readPaths(QString *errorMessage) const
{
    QFile file(filePath());
    if (!file.exists())
        return QJsonArray();
    if (!file.open(QIODevice::ReadOnly)) {
        *errorMessage = tr("Could not read paths.json: %1").arg(file.errorString());
        return std::nullopt;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *errorMessage = tr("Could not read paths.json: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    if (!document.isArray()) {
        *errorMessage = tr("Could not read paths.json: it does not contain a list.");
        return std::nullopt;
    }
    return document.array();
}

bool PathStore::writePaths(const QJsonArray &paths, QString *errorMessage) const
{
    QSaveFile file(filePath());
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(paths).toJson()) < 0
        || !file.commit()) {
        *errorMessage = tr("Could not write paths.json: %1").arg(file.errorString());
        return false;
    }
    return true;
}

QString PathStore::filePath() const
{
    return QDir(m_configurationPath).filePath(QStringLiteral("paths.json"));
}
