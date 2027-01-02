#include "ConfigurationStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QtLogging>

#include <optional>

namespace {

const QString fileName = QStringLiteral("configuration.txt");
constexpr qsizetype maxRecent = 10;

std::optional<Configuration> readConfiguration(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return std::nullopt;

    Configuration configuration;
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const qsizetype separator = line.indexOf(QLatin1Char('='));
        if (separator < 0)
            continue;

        const QString key = line.left(separator);
        const QString content = line.mid(separator + 1);
        if (key == QLatin1String("name"))
            configuration.name = content;
        else if (key == QLatin1String("value"))
            configuration.value = content;
        else if (key == QLatin1String("gamePath"))
            configuration.gamePath = content;
        else if (key == QLatin1String("helper"))
            configuration.helper = content;
    }

    if (configuration.name.isEmpty() || configuration.value.isEmpty())
        return std::nullopt;
    return configuration;
}

} // namespace

ConfigurationStore::ConfigurationStore(const QString &rootPath)
    : m_rootPath(rootPath)
{
}

QList<Configuration> ConfigurationStore::loadAll() const
{
    QList<Configuration> configurations;
    const QDir root(m_rootPath);
    const QStringList folders = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &folder : folders) {
        const QString filePath = QDir(root.filePath(folder)).filePath(fileName);
        if (const auto configuration = readConfiguration(filePath))
            configurations.append(*configuration);
    }
    return configurations;
}

bool ConfigurationStore::exists(const QString &value) const
{
    return QFileInfo::exists(QDir(m_rootPath).filePath(value));
}

QString ConfigurationStore::folderPath(const Configuration &configuration) const
{
    return QDir(m_rootPath).filePath(configuration.value);
}

bool ConfigurationStore::create(const Configuration &configuration, QString *errorMessage) const
{
    if (!Configuration::isValidValue(configuration.value)) {
        *errorMessage = tr("The name cannot be used as a folder name.");
        return false;
    }
    if (exists(configuration.value)) {
        *errorMessage = tr("A configuration with the value \"%1\" already exists.")
                            .arg(configuration.value);
        return false;
    }

    const QDir root(m_rootPath);
    const QString folderPath = root.filePath(configuration.value);
    if (!root.mkpath(configuration.value)) {
        *errorMessage = tr("Could not create the folder %1.").arg(folderPath);
        return false;
    }

    if (!writeConfiguration(folderPath, configuration, errorMessage)) {
        root.rmdir(configuration.value);
        return false;
    }
    return true;
}

bool ConfigurationStore::update(const QString &oldValue,
                                const Configuration &configuration,
                                QString *errorMessage) const
{
    if (!Configuration::isValidValue(configuration.value)) {
        *errorMessage = tr("The name cannot be used as a folder name.");
        return false;
    }

    const bool renamed = configuration.value != oldValue;
    if (configuration.value.compare(oldValue, Qt::CaseInsensitive) != 0
        && exists(configuration.value)) {
        *errorMessage = tr("A configuration with the value \"%1\" already exists.")
                            .arg(configuration.value);
        return false;
    }

    QDir root(m_rootPath);
    const QString folderPath = root.filePath(configuration.value);
    if (renamed && !root.rename(oldValue, configuration.value)) {
        *errorMessage = tr("Could not rename the folder %1 to %2.")
                            .arg(QDir::toNativeSeparators(root.filePath(oldValue)),
                                 QDir::toNativeSeparators(folderPath));
        return false;
    }

    if (!writeConfiguration(folderPath, configuration, errorMessage)) {
        if (renamed)
            root.rename(configuration.value, oldValue);
        return false;
    }

    if (renamed)
        renameRecent(oldValue, configuration.value);
    return true;
}

QList<Configuration> ConfigurationStore::loadRecent() const
{
    const QList<Configuration> all = loadAll();
    QList<Configuration> recent;
    const QStringList values = readRecentValues();
    for (const QString &value : values) {
        for (const Configuration &configuration : all) {
            if (configuration.value == value) {
                recent.append(configuration);
                break;
            }
        }
    }
    return recent;
}

void ConfigurationStore::markRecent(const Configuration &configuration) const
{
    QStringList values = readRecentValues();
    values.removeAll(configuration.value);
    values.prepend(configuration.value);
    values = values.first(qMin(values.size(), maxRecent));
    writeRecentValues(values);
}

bool ConfigurationStore::writeConfiguration(const QString &folderPath,
                                            const Configuration &configuration,
                                            QString *errorMessage) const
{
    const QString text = QStringLiteral("name=") + configuration.name
        + QStringLiteral("\nvalue=") + configuration.value
        + QStringLiteral("\ngamePath=") + configuration.gamePath
        + QStringLiteral("\nhelper=") + configuration.helper + QLatin1Char('\n');

    QSaveFile file(QDir(folderPath).filePath(fileName));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)
        || file.write(text.toUtf8()) < 0
        || !file.commit()) {
        *errorMessage = tr("Could not write the configuration file: %1").arg(file.errorString());
        return false;
    }
    return true;
}

QString ConfigurationStore::recentFilePath() const
{
    return QDir(m_rootPath).filePath(QStringLiteral("recent.txt"));
}

QStringList ConfigurationStore::readRecentValues() const
{
    QFile file(recentFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

void ConfigurationStore::writeRecentValues(const QStringList &values) const
{
    // Losing the recent list is not worth interrupting the user for.
    QSaveFile file(recentFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)
        || file.write(values.join(QLatin1Char('\n')).toUtf8()) < 0
        || !file.commit())
        qWarning("Could not save recent configurations: %s", qPrintable(file.errorString()));
}

void ConfigurationStore::renameRecent(const QString &oldValue, const QString &newValue) const
{
    const QStringList values = readRecentValues();
    if (!values.contains(oldValue))
        return;

    QStringList updated;
    for (const QString &value : values) {
        const QString &entry = (value == oldValue) ? newValue : value;
        if (!updated.contains(entry))
            updated.append(entry);
    }
    writeRecentValues(updated);
}
