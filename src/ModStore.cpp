#include "ModStore.h"

#include "ArchiveReader.h"
#include "Configuration.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryDir>

#include <algorithm>
#include <utility>

namespace {

const QString priorityKey = QStringLiteral("priority");
const QString activeKey = QStringLiteral("active");
const QString targetPathKey = QStringLiteral("targetPath");

int priorityOf(const QJsonValue &mod)
{
    return mod.toObject().value(priorityKey).toInt();
}

// Mods without a priority get the one after the mod before them in the file.
QJsonArray sortedByPriority(const QJsonArray &modList)
{
    QList<QJsonObject> mods;
    int previous = 0;
    for (const QJsonValue &value : modList) {
        QJsonObject mod = value.toObject();
        previous = mod.value(priorityKey).toInt(previous + 1);
        mod.insert(priorityKey, previous);
        mods.append(mod);
    }
    std::stable_sort(mods.begin(), mods.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return priorityOf(a) < priorityOf(b);
    });

    QJsonArray sorted;
    for (const QJsonObject &mod : std::as_const(mods))
        sorted.append(mod);
    return sorted;
}

} // namespace

ModStore::ModStore(const QString &configurationPath)
    : m_configurationPath(configurationPath)
{
}

QString ModStore::configurationPath() const
{
    return m_configurationPath;
}

std::optional<QList<Mod>> ModStore::loadAll(QString *errorMessage) const
{
    const auto modList = readModList(errorMessage);
    if (!modList)
        return std::nullopt;

    QList<Mod> mods;
    for (const QJsonValue &value : *modList) {
        const QJsonObject object = value.toObject();
        mods.append({object.value(QLatin1String("name")).toString(),
                     object.value(QLatin1String("path")).toString(),
                     priorityOf(object),
                     object.value(activeKey).toBool(),
                     object.value(targetPathKey).toString()});
    }
    return mods;
}

template <typename ExtractFn>
bool ModStore::installWith(const QString &modName,
                           ExtractFn &&extractFn,
                           QString *errorMessage) const
{
    const QString name = modName.trimmed();
    if (!Configuration::isValidValue(name.toLower())) {
        *errorMessage = tr("\"%1\" cannot be used as a folder name.").arg(name);
        return false;
    }

    // Find an unreadable mod list before spending time on extracting.
    if (!readModList(errorMessage))
        return false;

    const QDir configurationFolder(m_configurationPath);
    const Mod mod{name, QStringLiteral("mods/") + name, 0, false, {}};
    const QString modPath = configurationFolder.filePath(mod.path);
    if (QFileInfo::exists(modPath)) {
        *errorMessage = tr("A mod named \"%1\" is already installed.").arg(name);
        return false;
    }
    if (!configurationFolder.mkpath(QStringLiteral("mods"))) {
        *errorMessage = tr("Could not create the mods folder.");
        return false;
    }

    // Extract next to the final location and move the result into place when it is
    // complete. The temporary folder removes itself.
    const QTemporaryDir temporary(configurationFolder.filePath(QStringLiteral("mods/.installing-XXXXXX")));
    if (!temporary.isValid()) {
        *errorMessage = temporary.errorString();
        return false;
    }
    const QString extractedPath = temporary.filePath(QStringLiteral("mod"));
    if (!extractFn(extractedPath))
        return false;

    if (!QDir().rename(extractedPath, modPath)) {
        *errorMessage = tr("Could not create the folder %1.").arg(QDir::toNativeSeparators(modPath));
        return false;
    }
    if (!addToModList(mod, errorMessage)) {
        QDir(modPath).removeRecursively();
        return false;
    }
    return true;
}

bool ModStore::install(const QString &archivePath,
                       const QString &modName,
                       const std::atomic_bool &cancelled,
                       QString *errorMessage) const
{
    return install(archivePath, modName, QString(), {}, cancelled, errorMessage);
}

bool ModStore::install(const QString &archivePath,
                       const QString &modName,
                       const QString &rootPath,
                       const QSet<QString> &ignoredPaths,
                       const std::atomic_bool &cancelled,
                       QString *errorMessage) const
{
    return installWith(
        modName,
        [&](const QString &extractedPath) {
            return extractArchive(
                archivePath, extractedPath, rootPath, ignoredPaths, cancelled, errorMessage);
        },
        errorMessage);
}

bool ModStore::install(const QString &archivePath,
                       const QString &modName,
                       const FomodInstallPlan &plan,
                       const std::atomic_bool &cancelled,
                       QString *errorMessage) const
{
    return installWith(
        modName,
        [&](const QString &extractedPath) {
            return extractArchiveEntries(archivePath,
                                         extractedPath,
                                         plan.filesToExtract,
                                         plan.foldersToCreate,
                                         cancelled,
                                         errorMessage);
        },
        errorMessage);
}

bool ModStore::update(const QList<Mod> &mods, QString *errorMessage) const
{
    const auto modList = readModList(errorMessage);
    if (!modList)
        return false;

    QList<QJsonObject> remaining;
    for (const QJsonValue &value : *modList)
        remaining.append(value.toObject());

    QJsonArray updated;
    const auto append = [&updated](QJsonObject object) {
        object.insert(priorityKey, static_cast<int>(updated.size()) + 1);
        updated.append(object);
    };
    for (const Mod &mod : mods) {
        const auto found = std::find_if(
            remaining.begin(), remaining.end(), [&mod](const QJsonObject &object) {
                return object.value(QLatin1String("path")).toString() == mod.path;
            });
        if (found == remaining.end())
            continue;
        found->insert(activeKey, mod.active);
        found->insert(targetPathKey, mod.targetPath);
        append(*found);
        remaining.erase(found);
    }

    // Keep mods that are in the file but were not given, after the others.
    for (const QJsonObject &object : std::as_const(remaining))
        append(object);
    return writeModList(updated, errorMessage);
}

bool ModStore::rename(const Mod &mod, const QString &newName, QString *errorMessage) const
{
    const QString name = newName.trimmed();
    if (!Configuration::isValidValue(name.toLower())) {
        *errorMessage = tr("\"%1\" cannot be used as a folder name.").arg(name);
        return false;
    }

    auto modList = readModList(errorMessage);
    if (!modList)
        return false;

    qsizetype index = -1;
    for (qsizetype i = 0; i < modList->size(); ++i) {
        if (modList->at(i).toObject().value(QLatin1String("path")).toString() == mod.path) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        *errorMessage = tr("The mod \"%1\" was not found in modlists.json.").arg(mod.name);
        return false;
    }

    const QString newRelativePath = QStringLiteral("mods/") + name;
    const QDir configurationFolder(m_configurationPath);
    const QString oldFullPath = configurationFolder.filePath(mod.path);
    const QString newFullPath = configurationFolder.filePath(newRelativePath);
    const bool pathChanged = newRelativePath != mod.path;
    bool folderRenamed = false;

    if (pathChanged) {
        const bool caseOnlyChange = newRelativePath.compare(mod.path, Qt::CaseInsensitive) == 0;
        if (!caseOnlyChange && QFileInfo::exists(newFullPath)) {
            *errorMessage = tr("A mod named \"%1\" is already installed.").arg(name);
            return false;
        }
        for (qsizetype i = 0; i < modList->size(); ++i) {
            if (i != index
                && modList->at(i).toObject().value(QLatin1String("path")).toString()
                       .compare(newRelativePath, Qt::CaseInsensitive) == 0) {
                *errorMessage = tr("A mod named \"%1\" is already installed.").arg(name);
                return false;
            }
        }
        if (QFileInfo::exists(oldFullPath)) {
            if (!QDir().rename(oldFullPath, newFullPath)) {
                *errorMessage = tr("Could not rename the folder %1 to %2.")
                                    .arg(QDir::toNativeSeparators(oldFullPath),
                                         QDir::toNativeSeparators(newFullPath));
                return false;
            }
            folderRenamed = true;
        }
    }

    QJsonObject object = modList->at(index).toObject();
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("path"), newRelativePath);
    (*modList)[index] = object;

    if (!writeModList(*modList, errorMessage)) {
        if (folderRenamed)
            QDir().rename(newFullPath, oldFullPath);
        return false;
    }
    return true;
}

bool ModStore::remove(const Mod &mod, QString *errorMessage) const
{
    const auto modList = readModList(errorMessage);
    if (!modList)
        return false;

    const QDir configurationFolder(m_configurationPath);
    const QString modPath = configurationFolder.filePath(mod.path);
    if (QFileInfo::exists(modPath)) {
        const QString canonicalMods =
            QFileInfo(configurationFolder.filePath(QStringLiteral("mods"))).canonicalFilePath();
        const QString canonicalMod = QFileInfo(modPath).canonicalFilePath();
        if (canonicalMods.isEmpty()
            || !canonicalMod.startsWith(canonicalMods + QLatin1Char('/'))) {
            *errorMessage = tr("Refusing to delete a folder outside the mods directory.");
            return false;
        }
        if (!QDir(modPath).removeRecursively()) {
            *errorMessage = tr("Could not delete the folder %1.")
                                .arg(QDir::toNativeSeparators(modPath));
            return false;
        }
    }

    QJsonArray updated;
    for (const QJsonValue &value : *modList) {
        QJsonObject object = value.toObject();
        if (object.value(QLatin1String("path")).toString() == mod.path)
            continue;
        object.insert(priorityKey, static_cast<int>(updated.size()) + 1);
        updated.append(object);
    }
    return writeModList(updated, errorMessage);
}

bool ModStore::replaceTargetPath(const QString &oldTargetPath,
                                 const QString &newTargetPath,
                                 QString *errorMessage) const
{
    if (oldTargetPath.isEmpty() || oldTargetPath == newTargetPath)
        return true;

    auto modList = readModList(errorMessage);
    if (!modList)
        return false;

    bool changed = false;
    for (qsizetype i = 0; i < modList->size(); ++i) {
        QJsonObject object = modList->at(i).toObject();
        if (object.value(targetPathKey).toString() == oldTargetPath) {
            object.insert(targetPathKey, newTargetPath);
            (*modList)[i] = object;
            changed = true;
        }
    }
    return !changed || writeModList(*modList, errorMessage);
}

std::optional<QJsonArray> ModStore::readModList(QString *errorMessage) const
{
    QFile file(modListPath());
    if (!file.exists())
        return QJsonArray();
    if (!file.open(QIODevice::ReadOnly)) {
        *errorMessage = tr("Could not read modlists.json: %1").arg(file.errorString());
        return std::nullopt;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *errorMessage = tr("Could not read modlists.json: %1").arg(parseError.errorString());
        return std::nullopt;
    }
    if (!document.isArray()) {
        *errorMessage = tr("Could not read modlists.json: it does not contain a list.");
        return std::nullopt;
    }
    return sortedByPriority(document.array());
}

bool ModStore::addToModList(const Mod &mod, QString *errorMessage) const
{
    auto modList = readModList(errorMessage);
    if (!modList)
        return false;

    // The list is sorted, so the last mod has the highest priority number.
    const int priority = modList->isEmpty() ? 1 : priorityOf(modList->last()) + 1;
    modList->append(QJsonObject{{QStringLiteral("name"), mod.name},
                                {QStringLiteral("path"), mod.path},
                                {priorityKey, priority},
                                {activeKey, mod.active},
                                {targetPathKey, mod.targetPath}});
    return writeModList(*modList, errorMessage);
}

bool ModStore::writeModList(const QJsonArray &modList, QString *errorMessage) const
{
    QSaveFile file(modListPath());
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(modList).toJson()) < 0
        || !file.commit()) {
        *errorMessage = tr("Could not write modlists.json: %1").arg(file.errorString());
        return false;
    }
    return true;
}

QString ModStore::modListPath() const
{
    return QDir(m_configurationPath).filePath(QStringLiteral("modlists.json"));
}
