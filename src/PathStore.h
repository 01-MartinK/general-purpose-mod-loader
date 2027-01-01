#pragma once

#include <QCoreApplication>
#include <QJsonArray>
#include <QList>
#include <QString>

#include <optional>

struct TargetPath
{
    QString name;
    QString path;
};

// Manages the target paths of one configuration, listed in <configuration>/paths.json.
class PathStore
{
    Q_DECLARE_TR_FUNCTIONS(PathStore)

public:
    explicit PathStore(const QString &configurationPath);

    // In the order they were added.
    // Returns nothing and sets errorMessage if the paths cannot be read.
    std::optional<QList<TargetPath>> loadAll(QString *errorMessage) const;

    // Creates paths.json if it does not exist yet.
    // Returns false and sets errorMessage if the path was not added.
    bool add(const TargetPath &targetPath, QString *errorMessage) const;

    // Replaces the path with the given oldName in place.
    // Returns false and sets errorMessage if the path was not updated.
    bool update(const QString &oldName, const TargetPath &targetPath, QString *errorMessage) const;

    // Removes the path from paths.json.
    bool remove(const TargetPath &targetPath, QString *errorMessage) const;

private:
    std::optional<QJsonArray> readPaths(QString *errorMessage) const;
    bool writePaths(const QJsonArray &paths, QString *errorMessage) const;
    QString filePath() const;

    QString m_configurationPath;
};
