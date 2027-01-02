#include "Preprocess.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

const QString baseFilesFileName = QStringLiteral("base_files.txt");
const QString pathHeaderPrefix = QStringLiteral("# path: ");

struct DesiredLink
{
    fs::path sourceFile;
    fs::path destFile;
    fs::path targetRoot;
};

struct ModEntry
{
    Mod mod;
    fs::path modDir;
    std::vector<fs::path> relativeFiles;
};

struct BaseFilesData
{
    std::set<fs::path> recordedRoots;
    std::set<fs::path> baseFiles;
    std::set<fs::path> unscopedRelativeFiles;
    QString rawText;
};

fs::path toFsPath(const QString &path)
{
    return QFileInfo(path).filesystemFilePath();
}

QString fromFsPath(const fs::path &path)
{
    return QDir::toNativeSeparators(QFileInfo(path).filePath());
}

QString genericFsPath(const fs::path &path)
{
    return QFileInfo(path).filePath();
}

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

fs::path stripTrailingSeparator(fs::path path)
{
    path = path.lexically_normal();
    while (path != path.root_path()
           && (path.filename().empty() || path.filename() == ".")) {
        const fs::path parent = path.parent_path();
        if (parent == path)
            break;
        path = parent;
    }
    return path;
}

fs::path normalizeDirectory(const fs::path &path)
{
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    return stripTrailingSeparator(ec ? path : canonical);
}

bool pathsEquivalent(const fs::path &a, const fs::path &b)
{
    std::error_code ec;
    const bool same = fs::equivalent(a, b, ec);
    return !ec && same;
}

bool isSameOrSubpath(const fs::path &path, const fs::path &root)
{
    auto rootIt = root.begin();
    auto pathIt = path.begin();
    for (; rootIt != root.end(); ++rootIt, ++pathIt) {
        if (pathIt == path.end() || *rootIt != *pathIt)
            return false;
    }
    return true;
}

bool isPathCovered(const fs::path &path, const std::set<fs::path> &recordedRoots)
{
    for (const fs::path &root : recordedRoots) {
        if (isSameOrSubpath(path, root))
            return true;
    }
    return false;
}

bool isAnyTargetRoot(const fs::path &dir, const std::set<fs::path> &targetRoots)
{
    for (const fs::path &root : targetRoots) {
        if (pathsEquivalent(dir, root))
            return true;
    }
    return false;
}

std::set<fs::path> collectExistingTargetRoots(const QList<TargetPath> &paths)
{
    std::set<fs::path> existingTargetRoots;
    for (const TargetPath &entry : paths) {
        if (entry.name.isEmpty() || entry.path.isEmpty())
            continue;
        const fs::path targetDir = normalizeDirectory(toFsPath(entry.path));
        std::error_code ec;
        if (fs::is_directory(targetDir, ec) && !ec)
            existingTargetRoots.insert(targetDir);
    }
    return existingTargetRoots;
}

void removeEmptyParents(const fs::path &startDir, const std::set<fs::path> &targetRoots)
{
    std::error_code ec;
    fs::path current = startDir;
    while (!current.empty()) {
        if (isAnyTargetRoot(current, targetRoots))
            break;
        if (!fs::is_directory(current, ec) || ec)
            break;
        if (!fs::is_empty(current, ec) || ec)
            break;
        if (!fs::remove(current, ec) || ec)
            break;
        const fs::path parent = current.parent_path();
        if (parent == current)
            break;
        current = parent;
    }
}

bool collectModFiles(const fs::path &modDir,
                     std::vector<fs::path> *relativeFiles,
                     QString *errorMessage)
{
    std::error_code ec;
    fs::recursive_directory_iterator it(modDir, ec);
    if (ec) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not read mod folder %1: %2")
                     .arg(fromFsPath(modDir), QString::fromStdString(ec.message())));
        return false;
    }

    const fs::recursive_directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess", "Could not read mod folder %1: %2")
                         .arg(fromFsPath(modDir), QString::fromStdString(ec.message())));
            return false;
        }
        std::error_code statusEc;
        const fs::file_status status = it->symlink_status(statusEc);
        if (statusEc) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess", "Could not inspect %1: %2")
                         .arg(fromFsPath(it->path()), QString::fromStdString(statusEc.message())));
            return false;
        }
        if (fs::is_directory(status))
            continue;
        relativeFiles->push_back(it->path().lexically_relative(modDir));
    }
    if (ec) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not read mod folder %1: %2")
                     .arg(fromFsPath(modDir), QString::fromStdString(ec.message())));
        return false;
    }
    return true;
}

bool collectDirectoryBaseFiles(const fs::path &rootDir,
                               const std::set<fs::path> &skipRoots,
                               const std::set<fs::path> &excludedFiles,
                               std::vector<fs::path> *relativeFiles,
                               QString *errorMessage)
{
    std::error_code ec;
    fs::recursive_directory_iterator it(rootDir, ec);
    if (ec) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not read target folder %1: %2")
                     .arg(fromFsPath(rootDir), QString::fromStdString(ec.message())));
        return false;
    }

    const fs::recursive_directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess", "Could not read target folder %1: %2")
                         .arg(fromFsPath(rootDir), QString::fromStdString(ec.message())));
            return false;
        }
        std::error_code statusEc;
        const fs::file_status status = it->symlink_status(statusEc);
        if (statusEc) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess", "Could not inspect %1: %2")
                         .arg(fromFsPath(it->path()), QString::fromStdString(statusEc.message())));
            return false;
        }
        if (fs::is_directory(status)) {
            if (!skipRoots.empty() && skipRoots.contains(normalizeDirectory(it->path())))
                it.disable_recursion_pending();
            continue;
        }
        const fs::path rel = it->path().lexically_relative(rootDir).lexically_normal();
        const fs::path normalizedFull = (rootDir / rel).lexically_normal();
        if (!excludedFiles.contains(normalizedFull))
            relativeFiles->push_back(rel);
    }
    if (ec) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not read target folder %1: %2")
                     .arg(fromFsPath(rootDir), QString::fromStdString(ec.message())));
        return false;
    }

    std::sort(relativeFiles->begin(),
              relativeFiles->end(),
              [](const fs::path &a, const fs::path &b) {
                  return genericFsPath(a) < genericFsPath(b);
              });
    return true;
}

bool readBaseFiles(const QString &filePath, BaseFilesData *out, QString *errorMessage)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not read base_files.txt: %1")
                     .arg(file.errorString()));
        return false;
    }

    out->rawText = QString::fromUtf8(file.readAll());
    const QStringList lines = out->rawText.split(QLatin1Char('\n'));
    std::optional<fs::path> currentRoot;

    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;
        if (line.startsWith(pathHeaderPrefix)) {
            const QString rootStr = line.mid(pathHeaderPrefix.size()).trimmed();
            if (!rootStr.isEmpty()) {
                const fs::path root = normalizeDirectory(toFsPath(rootStr));
                out->recordedRoots.insert(root);
                currentRoot = root;
            }
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('#')))
            continue;

        const fs::path entryPath = toFsPath(line);
        if (entryPath.is_absolute()) {
            out->baseFiles.insert(stripTrailingSeparator(entryPath));
        } else if (currentRoot.has_value()) {
            out->baseFiles.insert((*currentRoot / entryPath).lexically_normal());
        } else {
            out->unscopedRelativeFiles.insert(entryPath.lexically_normal());
        }
    }
    return true;
}

std::set<fs::path> collectKnownModLinks(const std::vector<ModEntry> &modEntries,
                                        const std::set<fs::path> &targetRoots)
{
    std::set<fs::path> knownModLinks;
    for (const ModEntry &entry : modEntries) {
        for (const fs::path &targetRoot : targetRoots) {
            for (const fs::path &rel : entry.relativeFiles) {
                const fs::path srcFile = entry.modDir / rel;
                const fs::path destFile = (targetRoot / rel).lexically_normal();
                std::error_code statusEc;
                const fs::file_status destStatus = fs::symlink_status(destFile, statusEc);
                if (statusEc || !fs::exists(destStatus) || fs::is_directory(destStatus))
                    continue;
                if (pathsEquivalent(srcFile, destFile))
                    knownModLinks.insert(destFile);
            }
        }
    }
    return knownModLinks;
}

bool ensureBaseFilesRecorded(const QString &configurationPath,
                             const std::set<fs::path> &existingTargetRoots,
                             const std::vector<ModEntry> &modEntries,
                             QString *errorMessage)
{
    const QString filePath = baseFilesPath(configurationPath);
    const bool fileExists = QFileInfo::exists(filePath);

    BaseFilesData existing;
    if (fileExists) {
        if (!readBaseFiles(filePath, &existing, errorMessage))
            return false;
    }

    std::set<fs::path> rootsToRecord;
    if (!fileExists) {
        rootsToRecord = existingTargetRoots;
    } else {
        // Respect a manually created plain-list base_files.txt without # path: headers.
        if (existing.recordedRoots.empty()
            && (!existing.baseFiles.empty() || !existing.unscopedRelativeFiles.empty())) {
            return true;
        }
        for (const fs::path &root : existingTargetRoots) {
            if (!isPathCovered(root, existing.recordedRoots))
                rootsToRecord.insert(root);
        }
        if (rootsToRecord.empty())
            return true;
    }

    const std::set<fs::path> knownModLinks = collectKnownModLinks(modEntries, rootsToRecord);
    std::set<fs::path> allSkipRoots = existing.recordedRoots;
    allSkipRoots.insert(rootsToRecord.begin(), rootsToRecord.end());

    QStringList newLines;
    for (const fs::path &root : rootsToRecord) {
        std::set<fs::path> skipForRoot = allSkipRoots;
        skipForRoot.erase(root);

        std::vector<fs::path> relativeFiles;
        if (!collectDirectoryBaseFiles(
                root, skipForRoot, knownModLinks, &relativeFiles, errorMessage)) {
            return false;
        }

        newLines.append(pathHeaderPrefix + genericFsPath(root));
        for (const fs::path &rel : relativeFiles)
            newLines.append(genericFsPath(rel));
    }

    if (!QDir().mkpath(QFileInfo(filePath).absolutePath())) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess",
                                             "Could not create configuration directory for base_files.txt."));
        return false;
    }

    QString content;
    if (fileExists && !existing.rawText.isEmpty()) {
        content = existing.rawText;
        if (!content.endsWith(QLatin1Char('\n')))
            content.append(QLatin1Char('\n'));
    }
    if (!newLines.isEmpty())
        content.append(newLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));

    QSaveFile outFile(filePath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)
        || outFile.write(content.toUtf8()) < 0
        || !outFile.commit()) {
        setError(errorMessage,
                 QCoreApplication::translate("Preprocess", "Could not write base_files.txt: %1")
                     .arg(outFile.errorString()));
        return false;
    }
    return true;
}

} // namespace

QString baseFilesPath(const QString &configurationPath)
{
    return QDir(configurationPath).filePath(baseFilesFileName);
}

bool preprocess(const QString &configurationPath,
                const QList<Mod> &mods,
                const QList<TargetPath> &paths,
                QString *errorMessage,
                PreprocessResult *result)
{
    if (result)
        *result = {};

    QHash<QString, fs::path> targetDirsByName;
    std::set<fs::path> existingTargetRoots;
    for (const TargetPath &entry : paths) {
        if (entry.name.isEmpty() || entry.path.isEmpty())
            continue;
        const fs::path targetDir = normalizeDirectory(toFsPath(entry.path));
        targetDirsByName.insert(entry.name, targetDir);
        std::error_code ec;
        if (fs::is_directory(targetDir, ec) && !ec)
            existingTargetRoots.insert(targetDir);
    }

    QList<Mod> sortedMods = mods;
    std::stable_sort(sortedMods.begin(), sortedMods.end(), [](const Mod &a, const Mod &b) {
        return a.priority < b.priority;
    });

    const QDir configDir(configurationPath);

    std::vector<ModEntry> modEntries;
    modEntries.reserve(static_cast<size_t>(sortedMods.size()));

    // Higher priority numbers come later and overwrite lower ones in desiredLinks.
    std::map<fs::path, DesiredLink> desiredLinks;

    for (const Mod &mod : sortedMods) {
        if (mod.path.isEmpty())
            continue;

        const fs::path modDir = toFsPath(configDir.filePath(mod.path));
        std::error_code dirEc;
        const bool modDirExists = fs::is_directory(modDir, dirEc) && !dirEc;

        const auto targetIt = mod.targetPath.isEmpty()
            ? targetDirsByName.constEnd()
            : targetDirsByName.constFind(mod.targetPath);
        const bool hasAssignedPath = targetIt != targetDirsByName.constEnd();

        if (mod.active && hasAssignedPath) {
            if (!modDirExists) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess",
                                                     "Mod folder for \"%1\" does not exist: %2")
                             .arg(mod.name, fromFsPath(modDir)));
                return false;
            }
            const fs::path &targetRoot = targetIt.value();
            std::error_code targetEc;
            if (!fs::is_directory(targetRoot, targetEc) || targetEc) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess",
                                                     "Target path \"%1\" does not exist: %2")
                             .arg(mod.targetPath, fromFsPath(targetRoot)));
                return false;
            }
        }

        if (!modDirExists)
            continue;

        std::vector<fs::path> relativeFiles;
        if (!collectModFiles(modDir, &relativeFiles, errorMessage))
            return false;

        if (mod.active && hasAssignedPath) {
            const fs::path &targetRoot = targetIt.value();
            for (const fs::path &rel : relativeFiles) {
                const fs::path destFile = targetRoot / rel;
                desiredLinks[destFile] = {modDir / rel, destFile, targetRoot};
            }
        }

        modEntries.push_back({mod, modDir, std::move(relativeFiles)});
    }

    if (!ensureBaseFilesRecorded(configurationPath, existingTargetRoots, modEntries, errorMessage))
        return false;

    int removedLinks = 0;
    int linkedFiles = 0;

    // Pass 1: Remove links belonging to inactive mods and any links that will be
    // replaced by a higher-priority mod or moved to another target path.
    for (const ModEntry &entry : modEntries) {
        for (const fs::path &targetRoot : existingTargetRoots) {
            for (const fs::path &rel : entry.relativeFiles) {
                const fs::path srcFile = entry.modDir / rel;
                const fs::path destFile = targetRoot / rel;

                const auto desiredIt = desiredLinks.find(destFile);
                if (desiredIt != desiredLinks.end()
                    && pathsEquivalent(desiredIt->second.sourceFile, srcFile)) {
                    continue;
                }

                std::error_code statusEc;
                const fs::file_status destStatus = fs::symlink_status(destFile, statusEc);
                if (statusEc || !fs::exists(destStatus) || fs::is_directory(destStatus))
                    continue;

                if (!pathsEquivalent(srcFile, destFile))
                    continue;

                std::error_code removeEc;
                if (!fs::remove(destFile, removeEc) || removeEc) {
                    setError(errorMessage,
                             QCoreApplication::translate("Preprocess",
                                                         "Could not remove link %1: %2")
                                 .arg(fromFsPath(destFile),
                                      QString::fromStdString(removeEc.message())));
                    return false;
                }
                ++removedLinks;

                if (desiredIt == desiredLinks.end())
                    removeEmptyParents(destFile.parent_path(), existingTargetRoots);
            }
        }
    }

    // Pass 2: Create hardlinks for all winning active mod files.
    for (const auto &[destKey, link] : desiredLinks) {
        std::error_code statusEc;
        const fs::file_status destStatus = fs::symlink_status(link.destFile, statusEc);
        if (!statusEc && fs::exists(destStatus)) {
            if (!fs::is_directory(destStatus) && pathsEquivalent(link.sourceFile, link.destFile))
                continue;

            setError(errorMessage,
                     QCoreApplication::translate("Preprocess",
                                                 "Cannot link %1: %2 already exists.")
                         .arg(fromFsPath(link.sourceFile), fromFsPath(link.destFile)));
            return false;
        }

        const fs::path parentDir = link.destFile.parent_path();
        if (!parentDir.empty()) {
            std::error_code mkdirEc;
            fs::create_directories(parentDir, mkdirEc);
            if (mkdirEc) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess",
                                                     "Could not create directory %1: %2")
                             .arg(fromFsPath(parentDir),
                                  QString::fromStdString(mkdirEc.message())));
                return false;
            }
        }

        std::error_code linkEc;
        fs::create_hard_link(link.sourceFile, link.destFile, linkEc);
        if (linkEc) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess",
                                                 "Could not hardlink %1 to %2: %3")
                         .arg(fromFsPath(link.sourceFile),
                              fromFsPath(link.destFile),
                              QString::fromStdString(linkEc.message())));
            return false;
        }
        ++linkedFiles;
    }

    if (result) {
        result->linkedFiles = linkedFiles;
        result->removedLinks = removedLinks;
    }
    return true;
}

bool removeModLinks(const QString &configurationPath,
                    const Mod &mod,
                    const QList<TargetPath> &paths,
                    QString *errorMessage,
                    int *removedLinks)
{
    if (removedLinks)
        *removedLinks = 0;

    if (mod.path.isEmpty())
        return true;

    const fs::path modDir = toFsPath(QDir(configurationPath).filePath(mod.path));
    std::error_code dirEc;
    if (!fs::is_directory(modDir, dirEc) || dirEc)
        return true;

    const std::set<fs::path> existingTargetRoots = collectExistingTargetRoots(paths);
    if (existingTargetRoots.empty())
        return true;

    std::vector<fs::path> relativeFiles;
    if (!collectModFiles(modDir, &relativeFiles, errorMessage))
        return false;

    int removed = 0;
    for (const fs::path &targetRoot : existingTargetRoots) {
        for (const fs::path &rel : relativeFiles) {
            const fs::path srcFile = modDir / rel;
            const fs::path destFile = targetRoot / rel;

            std::error_code statusEc;
            const fs::file_status destStatus = fs::symlink_status(destFile, statusEc);
            if (statusEc || !fs::exists(destStatus) || fs::is_directory(destStatus))
                continue;

            if (!pathsEquivalent(srcFile, destFile))
                continue;

            std::error_code removeEc;
            if (!fs::remove(destFile, removeEc) || removeEc) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess",
                                                     "Could not remove link %1: %2")
                             .arg(fromFsPath(destFile),
                                  QString::fromStdString(removeEc.message())));
                return false;
            }
            ++removed;
            removeEmptyParents(destFile.parent_path(), existingTargetRoots);
        }
    }

    if (removedLinks)
        *removedLinks = removed;
    return true;
}

bool clearTargetPaths(const QString &configurationPath,
                      const QList<TargetPath> &paths,
                      QString *errorMessage,
                      ClearResult *result)
{
    if (result)
        *result = {};

    const QString filePath = baseFilesPath(configurationPath);
    if (!QFileInfo::exists(filePath)) {
        setError(errorMessage,
                 QCoreApplication::translate(
                     "Preprocess",
                     "base_files.txt does not exist. Run Preprocess first to record the base files."));
        return false;
    }

    BaseFilesData baseData;
    if (!readBaseFiles(filePath, &baseData, errorMessage))
        return false;

    const std::set<fs::path> existingTargetRoots = collectExistingTargetRoots(paths);
    const bool hasRecordedRoots = !baseData.recordedRoots.empty();
    const bool hasUnscopedEntries =
        !baseData.baseFiles.empty() || !baseData.unscopedRelativeFiles.empty();
    if (!hasRecordedRoots && !hasUnscopedEntries)
        return true;

    std::set<fs::path> filesToRemove;
    for (const fs::path &targetRoot : existingTargetRoots) {
        if (hasRecordedRoots && !isPathCovered(targetRoot, baseData.recordedRoots))
            continue;

        std::error_code ec;
        fs::recursive_directory_iterator it(targetRoot, ec);
        if (ec) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess",
                                                 "Could not read target folder %1: %2")
                         .arg(fromFsPath(targetRoot), QString::fromStdString(ec.message())));
            return false;
        }

        const fs::recursive_directory_iterator end;
        for (; it != end; it.increment(ec)) {
            if (ec) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess",
                                                     "Could not read target folder %1: %2")
                             .arg(fromFsPath(targetRoot), QString::fromStdString(ec.message())));
                return false;
            }
            std::error_code statusEc;
            const fs::file_status status = it->symlink_status(statusEc);
            if (statusEc) {
                setError(errorMessage,
                         QCoreApplication::translate("Preprocess", "Could not inspect %1: %2")
                             .arg(fromFsPath(it->path()),
                                  QString::fromStdString(statusEc.message())));
                return false;
            }
            if (fs::is_directory(status))
                continue;

            const fs::path rel = it->path().lexically_relative(targetRoot).lexically_normal();
            const fs::path normalizedFile = (targetRoot / rel).lexically_normal();
            if (baseData.baseFiles.contains(normalizedFile)
                || baseData.unscopedRelativeFiles.contains(rel)) {
                continue;
            }
            filesToRemove.insert(normalizedFile);
        }
        if (ec) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess",
                                                 "Could not read target folder %1: %2")
                         .arg(fromFsPath(targetRoot), QString::fromStdString(ec.message())));
            return false;
        }
    }

    int removedFiles = 0;
    for (const fs::path &file : filesToRemove) {
        std::error_code statusEc;
        const fs::file_status status = fs::symlink_status(file, statusEc);
        if (statusEc || !fs::exists(status))
            continue;

        std::error_code removeEc;
        if (!fs::remove(file, removeEc) || removeEc) {
            setError(errorMessage,
                     QCoreApplication::translate("Preprocess", "Could not remove file %1: %2")
                         .arg(fromFsPath(file), QString::fromStdString(removeEc.message())));
            return false;
        }
        ++removedFiles;
        removeEmptyParents(file.parent_path(), existingTargetRoots);
    }

    if (result)
        result->removedFiles = removedFiles;
    return true;
}

void Preprocessor::addListener(PreprocessListener *listener)
{
    if (listener && !m_listeners.contains(listener))
        m_listeners.append(listener);
}

void Preprocessor::removeListener(PreprocessListener *listener)
{
    m_listeners.removeAll(listener);
}

void Preprocessor::clearListeners()
{
    m_listeners.clear();
}

bool Preprocessor::run(const PreprocessContext &context,
                       QString *errorMessage,
                       PreprocessResult *result) const
{
    if (errorMessage)
        errorMessage->clear();

    PreprocessContext activeContext = context;
    for (PreprocessListener *listener : m_listeners) {
        if (!listener->onBeforePreprocess(activeContext, errorMessage))
            return false;
    }

    if (!preprocess(activeContext.configurationPath,
                    activeContext.mods,
                    activeContext.paths,
                    errorMessage,
                    &activeContext.result)) {
        return false;
    }

    for (PreprocessListener *listener : m_listeners) {
        if (!listener->onAfterPreprocess(activeContext, errorMessage))
            return false;
    }

    if (result)
        *result = activeContext.result;
    return true;
}
