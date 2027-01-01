#pragma once

#include <QList>
#include <QString>

#include <atomic>
#include <optional>

struct ArchiveEntry
{
    QString path;
    bool isFolder = false;
};

// Lists the contents of a zip or rar archive without extracting it.
// Returns nothing and sets errorMessage if the archive cannot be read.
std::optional<QList<ArchiveEntry>> readArchiveEntries(const QString &archivePath,
                                                      QString *errorMessage);

// Extracts a zip or rar archive into targetFolder, which is created if needed.
// Returns false and sets errorMessage on failure, which can leave some files extracted.
bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage);
