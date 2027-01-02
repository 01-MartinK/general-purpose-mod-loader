#include "Preprocess.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct DesiredLink
{
    fs::path sourceFile;
    fs::path destFile;
    fs::path targetRoot;
};

fs::path toFsPath(const QString &path)
{
    return QFileInfo(path).filesystemFilePath();
}

QString fromFsPath(const fs::path &path)
{
    return QDir::toNativeSeparators(QFileInfo(path).filePath());
}

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

fs::path normalizeDirectory(const fs::path &path)
{
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(path, ec);
    return ec ? path.lexically_normal() : canonical;
}

bool pathsEquivalent(const fs::path &a, const fs::path &b)
{
    std::error_code ec;
    const bool same = fs::equivalent(a, b, ec);
    return !ec && same;
}

void removeEmptyParents(const fs::path &startDir, const fs::path &targetRoot)
{
    std::error_code ec;
    fs::path current = startDir;
    while (!current.empty()) {
        if (pathsEquivalent(current, targetRoot))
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

} // namespace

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

    struct ModEntry
    {
        Mod mod;
        fs::path modDir;
        std::vector<fs::path> relativeFiles;
    };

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
                    removeEmptyParents(destFile.parent_path(), targetRoot);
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
