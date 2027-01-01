#pragma once

#include <QCoreApplication>
#include <QJsonArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

struct LaunchOption
{
    enum class Type { Executable, Script, Command };

    QString name;
    Type type = Type::Executable;
    QString path{};
    QString arguments{};
    QString command{};
};

struct LaunchCommand
{
    QString program;
    QStringList arguments;
    QString workingDirectory;
};

// Builds the command, parsed arguments, and working directory for a launch option.
LaunchCommand resolveLaunchCommand(const LaunchOption &option,
                                   const QString &defaultWorkingDirectory = QString());

// Starts the launch option as a detached process.
// Returns false and sets errorMessage if it could not be started.
bool startLaunchOption(const LaunchOption &option,
                       QString *errorMessage,
                       const QString &defaultWorkingDirectory = QString());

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

    // Replaces the launch option with the given oldName in place.
    // Returns false and sets errorMessage if the launch option was not updated.
    bool update(const QString &oldName, const LaunchOption &option, QString *errorMessage) const;

    // Removes the launch option from launch.json.
    bool remove(const LaunchOption &option, QString *errorMessage) const;

private:
    std::optional<QJsonArray> readOptions(QString *errorMessage) const;
    bool writeOptions(const QJsonArray &options, QString *errorMessage) const;
    QString filePath() const;

    QString m_configurationPath;
};
