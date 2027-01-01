#include "LaunchStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>

#include <utility>

namespace {

const QString nameKey = QStringLiteral("name");
const QString typeKey = QStringLiteral("type");
const QString pathKey = QStringLiteral("path");
const QString argumentsKey = QStringLiteral("arguments");
const QString commandKey = QStringLiteral("command");

const QString executableType = QStringLiteral("exe");
const QString scriptType = QStringLiteral("script");
const QString commandType = QStringLiteral("command");

QString typeToString(LaunchOption::Type type)
{
    switch (type) {
    case LaunchOption::Type::Executable:
        return executableType;
    case LaunchOption::Type::Script:
        return scriptType;
    case LaunchOption::Type::Command:
        return commandType;
    }
    return executableType;
}

LaunchOption::Type typeFromString(const QString &value)
{
    if (value == scriptType)
        return LaunchOption::Type::Script;
    if (value == commandType)
        return LaunchOption::Type::Command;
    return LaunchOption::Type::Executable;
}

QJsonObject toJsonObject(const LaunchOption &option)
{
    if (option.type == LaunchOption::Type::Command) {
        return QJsonObject{{nameKey, option.name},
                           {typeKey, commandType},
                           {commandKey, option.command}};
    }
    return QJsonObject{{nameKey, option.name},
                       {typeKey, typeToString(option.type)},
                       {pathKey, option.path},
                       {argumentsKey, option.arguments}};
}

} // namespace

LaunchCommand resolveLaunchCommand(const LaunchOption &option,
                                   const QString &defaultWorkingDirectory)
{
    if (option.type == LaunchOption::Type::Command) {
        return {QStringLiteral("bash"),
                QStringList{QStringLiteral("-c"), option.command},
                defaultWorkingDirectory};
    }

    const QFileInfo info(option.path);
    const QString workingDirectory = info.absolutePath();
    const QStringList args = QProcess::splitCommand(option.arguments);

    if (option.type == LaunchOption::Type::Executable) {
#ifdef Q_OS_MACOS
        if (info.isBundle()) {
            QStringList openArgs{QStringLiteral("-a"), option.path};
            if (!args.isEmpty()) {
                openArgs.append(QStringLiteral("--args"));
                openArgs.append(args);
            }
            return {QStringLiteral("open"), openArgs, workingDirectory};
        }
#endif
        return {option.path, args, workingDirectory};
    }

    const QString suffix = info.suffix().toLower();
#ifdef Q_OS_WIN
    if (suffix == QLatin1String("bat") || suffix == QLatin1String("cmd")) {
        QStringList cmdArgs{QStringLiteral("/c"), option.path};
        cmdArgs.append(args);
        return {QStringLiteral("cmd.exe"), cmdArgs, workingDirectory};
    }
    if (suffix == QLatin1String("ps1")) {
        QStringList psArgs{
            QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
            QStringLiteral("-File"), option.path};
        psArgs.append(args);
        return {QStringLiteral("powershell.exe"), psArgs, workingDirectory};
    }
    if (suffix == QLatin1String("py")) {
        QStringList pyArgs{option.path};
        pyArgs.append(args);
        return {QStringLiteral("python"), pyArgs, workingDirectory};
    }
    if (suffix == QLatin1String("sh")) {
        QStringList shArgs{option.path};
        shArgs.append(args);
        return {QStringLiteral("sh"), shArgs, workingDirectory};
    }
    return {option.path, args, workingDirectory};
#else
    if (info.isExecutable() && suffix != QLatin1String("bat") && suffix != QLatin1String("cmd"))
        return {option.path, args, workingDirectory};

    if (suffix == QLatin1String("sh") || suffix == QLatin1String("command")) {
        QStringList shArgs{option.path};
        shArgs.append(args);
        return {QStringLiteral("/bin/sh"), shArgs, workingDirectory};
    }
    if (suffix == QLatin1String("py")) {
        QStringList pyArgs{option.path};
        pyArgs.append(args);
        return {QStringLiteral("python3"), pyArgs, workingDirectory};
    }
    if (suffix == QLatin1String("ps1")) {
        QStringList psArgs{QStringLiteral("-File"), option.path};
        psArgs.append(args);
        return {QStringLiteral("pwsh"), psArgs, workingDirectory};
    }
    return {option.path, args, workingDirectory};
#endif
}

bool startLaunchOption(const LaunchOption &option,
                       QString *errorMessage,
                       const QString &defaultWorkingDirectory)
{
    if (option.type == LaunchOption::Type::Command) {
        if (option.command.trimmed().isEmpty()) {
            if (errorMessage)
                *errorMessage = LaunchStore::tr("The command is empty.");
            return false;
        }
    } else if (option.path.isEmpty() || !QFileInfo::exists(option.path)) {
        if (errorMessage) {
            *errorMessage = LaunchStore::tr("The file %1 does not exist.")
                                .arg(QDir::toNativeSeparators(option.path));
        }
        return false;
    }

    const LaunchCommand command = resolveLaunchCommand(option, defaultWorkingDirectory);
    QProcess process;
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    if (!command.workingDirectory.isEmpty() && QDir(command.workingDirectory).exists())
        process.setWorkingDirectory(command.workingDirectory);
    if (!process.startDetached()) {
        if (errorMessage) {
            const QString target = option.type == LaunchOption::Type::Command
                ? command.program
                : QDir::toNativeSeparators(option.path);
            const QString detail = process.errorString();
            *errorMessage = detail.isEmpty()
                ? LaunchStore::tr("Could not start %1.").arg(target)
                : LaunchStore::tr("Could not start %1: %2").arg(target, detail);
        }
        return false;
    }
    return true;
}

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
        options.append({object.value(nameKey).toString(),
                        typeFromString(object.value(typeKey).toString()),
                        object.value(pathKey).toString(),
                        object.value(argumentsKey).toString(),
                        object.value(commandKey).toString()});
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

    options->append(toJsonObject(option));
    return writeOptions(*options, errorMessage);
}

bool LaunchStore::update(const QString &oldName,
                         const LaunchOption &option,
                         QString *errorMessage) const
{
    auto options = readOptions(errorMessage);
    if (!options)
        return false;

    qsizetype index = -1;
    for (qsizetype i = 0; i < options->size(); ++i) {
        if (options->at(i).toObject().value(nameKey).toString() == oldName) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        *errorMessage = tr("The launch option \"%1\" was not found in launch.json.").arg(oldName);
        return false;
    }

    for (qsizetype i = 0; i < options->size(); ++i) {
        if (i == index)
            continue;
        const QString name = options->at(i).toObject().value(nameKey).toString();
        if (name.compare(option.name, Qt::CaseInsensitive) == 0) {
            *errorMessage = tr("A launch option named \"%1\" already exists.").arg(name);
            return false;
        }
    }

    (*options)[index] = toJsonObject(option);
    return writeOptions(*options, errorMessage);
}

bool LaunchStore::remove(const LaunchOption &option, QString *errorMessage) const
{
    const auto options = readOptions(errorMessage);
    if (!options)
        return false;

    QJsonArray updated;
    for (const QJsonValue &value : *options) {
        if (value.toObject().value(nameKey).toString() == option.name)
            continue;
        updated.append(value);
    }
    return writeOptions(updated, errorMessage);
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
