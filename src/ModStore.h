#pragma once

#include "Fomod.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QList>
#include <QSet>
#include <QString>

#include <atomic>
#include <optional>

struct Mod
{
    QString name;
    // Relative to the configuration folder, so the folder can be moved.
    QString path;
    int priority = 0;
    bool active = false;
    QString targetPath;
};

// Manages the mods of one configuration. Each mod is extracted into
// <configuration>/mods/<name> and listed in <configuration>/modlists.json.
// Priorities start at 1, which is the top of the list.
class ModStore
{
    Q_DECLARE_TR_FUNCTIONS(ModStore)

public:
    explicit ModStore(const QString &configurationPath);

    QString configurationPath() const;

    // Sorted by priority.
    // Returns nothing and sets errorMessage if the mod list cannot be read.
    std::optional<QList<Mod>> loadAll(QString *errorMessage) const;

    // Nothing is left behind if installing fails or is cancelled.
    // Safe to call from a worker thread.
    bool install(const QString &archivePath,
                 const QString &modName,
                 const std::atomic_bool &cancelled,
                 QString *errorMessage) const;

    // Extracts only the subtree under rootPath (relative to the archive root),
    // skipping any archive-relative paths in ignoredPaths.
    // Nothing is left behind if installing fails or is cancelled.
    // Safe to call from a worker thread.
    bool install(const QString &archivePath,
                 const QString &modName,
                 const QString &rootPath,
                 const QSet<QString> &ignoredPaths,
                 const std::atomic_bool &cancelled,
                 QString *errorMessage) const;

    // Installs the files selected by a FOMOD installer into their mapped destinations.
    // Nothing is left behind if installing fails or is cancelled.
    // Safe to call from a worker thread.
    bool install(const QString &archivePath,
                 const QString &modName,
                 const FomodInstallPlan &plan,
                 const std::atomic_bool &cancelled,
                 QString *errorMessage) const;

    // Saves which mods are active, their target paths, and renumbers the priorities to match the given order.
    bool update(const QList<Mod> &mods, QString *errorMessage) const;

    // Renames the mod folder and updates its entry in modlists.json.
    bool rename(const Mod &mod, const QString &newName, QString *errorMessage) const;

    // Deletes the mod folder and removes its entry from modlists.json.
    bool remove(const Mod &mod, QString *errorMessage) const;

    // Updates every mod whose targetPath matches oldTargetPath (empty newTargetPath clears it).
    bool replaceTargetPath(const QString &oldTargetPath,
                           const QString &newTargetPath,
                           QString *errorMessage) const;

private:
    template <typename ExtractFn>
    bool installWith(const QString &modName,
                     ExtractFn &&extractFn,
                     QString *errorMessage) const;
    std::optional<QJsonArray> readModList(QString *errorMessage) const;
    bool writeModList(const QJsonArray &modList, QString *errorMessage) const;
    bool addToModList(const Mod &mod, QString *errorMessage) const;
    QString modListPath() const;

    QString m_configurationPath;
};
