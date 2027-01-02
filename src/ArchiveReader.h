#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>
#include <optional>

struct ArchiveEntry
{
    QString path;
    bool isFolder = false;
};

// Lists the contents of a zip, rar, or 7z archive without extracting it.
// Returns nothing and sets errorMessage if the archive cannot be read.
std::optional<QList<ArchiveEntry>> readArchiveEntries(const QString &archivePath,
                                                      QString *errorMessage);

// Reads the contents of the requested archive entries (matched by normalized path).
// Missing entries are omitted from the returned map.
// Returns nothing and sets errorMessage if reading fails.
std::optional<QHash<QString, QByteArray>> readArchiveFiles(const QString &archivePath,
                                                           const QSet<QString> &entryPaths,
                                                           QString *errorMessage);

// Extracts a zip, rar, or 7z archive into targetFolder, which is created if needed.
// Returns false and sets errorMessage on failure, which can leave some files extracted.
bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage);

// Extracts only the subtree under rootPath (relative to the archive root) into targetFolder,
// stripping rootPath from the extracted paths. An empty rootPath extracts the full archive.
// Returns false and sets errorMessage on failure, which can leave some files extracted.
bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const QString &rootPath,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage);

// Extracts the subtree under rootPath while skipping any files or folders listed in
// ignoredPaths (relative to the archive root).
// Returns false and sets errorMessage on failure, which can leave some files extracted.
bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const QString &rootPath,
                    const QSet<QString> &ignoredPaths,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage);

// Extracts only the specified entries from an archive to specific relative destination paths
// inside targetFolder, and creates any requested empty folders.
// Returns false and sets errorMessage on failure, which can leave some files extracted.
bool extractArchiveEntries(const QString &archivePath,
                           const QString &targetFolder,
                           const QHash<QString, QStringList> &destinationsByEntry,
                           const QStringList &foldersToCreate,
                           const std::atomic_bool &cancelled,
                           QString *errorMessage);
