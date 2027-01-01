#pragma once

#include <QCoreApplication>
#include <QJsonArray>
#include <QList>
#include <QString>

#include <optional>

struct LaunchOption
{
    enum class Type { Executable, Script };

    QString name;
    Type type = Type::Executable;
    QString path;
};

// Manages the launch options of one configuration, listed in <configuration>/launch.json.
class LaunchStore
{
    Q_DECLARE_TR_FUNCTIONS(LaunchStore)

public:
    explicit LaunchStore(const QString &configurationPath);

    // In the order they were added.
    // Returns nothing and sets errorMessage if the launch options cannot be read.
    std::optional<QList<LaunchOption>> loadAll(QString *errorMessage) const;

    // Creates launch.json if it does not exist yet.
    // Returns false and sets errorMessage if the launch option was not added.
    bool add(const LaunchOption &option, QString *errorMessage) const;

private:
    std::optional<QJsonArray> readOptions(QString *errorMessage) const;
    bool writeOptions(const QJsonArray &options, QString *errorMessage) const;
    QString filePath() const;

    QString m_configurationPath;
};
