#include "ArchiveReader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <archive.h>
#include <archive_entry.h>

#include <array>
#include <memory>

namespace {

constexpr size_t blockSize = 64 * 1024;

using ReaderPointer = std::unique_ptr<archive, decltype(&archive_read_free)>;

ReaderPointer createReader()
{
    ReaderPointer reader(archive_read_new(), &archive_read_free);
    archive_read_support_format_zip(reader.get());
    archive_read_support_format_rar(reader.get());
    archive_read_support_format_rar5(reader.get());
    archive_read_support_format_7zip(reader.get());
    return reader;
}

QString translate(const char *text)
{
    return QCoreApplication::translate("ArchiveReader", text);
}

QString readerError(archive *reader)
{
    const char *details = archive_error_string(reader);
    return details ? QString::fromLocal8Bit(details)
                   : translate("The archive could not be read.");
}

QString entryPath(archive_entry *entry)
{
    QString path;
    if (const char *utf8 = archive_entry_pathname_utf8(entry))
        path = QString::fromUtf8(utf8);
    else if (const char *raw = archive_entry_pathname(entry))
        path = QString::fromLocal8Bit(raw);

    // Some Windows tools write backslashes as folder separators.
    return path.replace(QLatin1Char('\\'), QLatin1Char('/'));
}

int openArchive(archive *reader, const QString &path)
{
#ifdef Q_OS_WIN
    return archive_read_open_filename_w(reader, path.toStdWString().c_str(), blockSize);
#else
    return archive_read_open_filename(reader, QFile::encodeName(path).constData(), blockSize);
#endif
}

// Turns an entry path into a path relative to the target folder. Returns nothing
// if the path is empty or would end up outside that folder.
std::optional<QString> safeRelativePath(const QString &path)
{
    QStringList safeParts;
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return std::nullopt;
#ifdef Q_OS_WIN
        // A colon selects a drive or an alternate data stream.
        if (part.contains(QLatin1Char(':')))
            return std::nullopt;
#endif
        safeParts.append(part);
    }
    if (safeParts.isEmpty())
        return std::nullopt;
    return safeParts.join(QLatin1Char('/'));
}

bool isSafeRegularFile(archive_entry *entry)
{
    return archive_entry_filetype(entry) == AE_IFREG
        && !archive_entry_hardlink(entry)
        && !archive_entry_symlink(entry);
}

std::optional<QByteArray> readFileData(archive *reader, QString *errorMessage)
{
    QByteArray data;
    std::array<char, blockSize> buffer;
    while (true) {
        const la_ssize_t size = archive_read_data(reader, buffer.data(), buffer.size());
        if (size < 0) {
            *errorMessage = readerError(reader);
            return std::nullopt;
        }
        if (size == 0)
            return data;
        data.append(buffer.data(), static_cast<qsizetype>(size));
    }
}

bool extractFile(archive *reader, const QString &filePath,
                 const std::atomic_bool &cancelled, QString *errorMessage)
{
    QFile file(filePath);
    if (!QDir().mkpath(QFileInfo(filePath).path()) || !file.open(QIODevice::WriteOnly)) {
        *errorMessage = translate("Could not create the file %1.").arg(filePath);
        return false;
    }

    std::array<char, blockSize> buffer;
    while (!cancelled) {
        const la_ssize_t size = archive_read_data(reader, buffer.data(), buffer.size());
        if (size < 0) {
            *errorMessage = readerError(reader);
            return false;
        }
        if (size > 0 && file.write(buffer.data(), size) == size)
            continue;
        if (size == 0 && file.flush())
            return true;

        *errorMessage = translate("Could not write the file %1: %2")
                            .arg(filePath, file.errorString());
        return false;
    }
    *errorMessage = translate("Cancelled.");
    return false;
}

} // namespace

std::optional<QList<ArchiveEntry>> readArchiveEntries(const QString &archivePath,
                                                      QString *errorMessage)
{
    const ReaderPointer reader = createReader();

    QList<ArchiveEntry> entries;
    int result = openArchive(reader.get(), archivePath);
    while (result >= ARCHIVE_WARN && result != ARCHIVE_EOF) {
        archive_entry *entry = nullptr;
        result = archive_read_next_header(reader.get(), &entry);
        if (result >= ARCHIVE_WARN && result != ARCHIVE_EOF)
            entries.append({entryPath(entry), archive_entry_filetype(entry) == AE_IFDIR});
    }

    if (result != ARCHIVE_EOF) {
        *errorMessage = readerError(reader.get());
        return std::nullopt;
    }
    if (entries.isEmpty()) {
        *errorMessage = translate("The archive is empty.");
        return std::nullopt;
    }
    return entries;
}

std::optional<QHash<QString, QByteArray>> readArchiveFiles(const QString &archivePath,
                                                           const QSet<QString> &entryPaths,
                                                           QString *errorMessage)
{
    QHash<QString, QByteArray> files;
    if (entryPaths.isEmpty())
        return files;

    const ReaderPointer reader = createReader();
    if (openArchive(reader.get(), archivePath) < ARCHIVE_WARN) {
        *errorMessage = readerError(reader.get());
        return std::nullopt;
    }

    QSet<QString> remaining = entryPaths;
    while (!remaining.isEmpty()) {
        archive_entry *entry = nullptr;
        const int result = archive_read_next_header(reader.get(), &entry);
        if (result == ARCHIVE_EOF)
            break;
        if (result < ARCHIVE_WARN) {
            *errorMessage = readerError(reader.get());
            return std::nullopt;
        }

        const QString path = entryPath(entry);
        if (!remaining.contains(path))
            continue;

        if (!isSafeRegularFile(entry)) {
            *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                .arg(path);
            return std::nullopt;
        }

        const auto data = readFileData(reader.get(), errorMessage);
        if (!data)
            return std::nullopt;

        files.insert(path, *data);
        remaining.remove(path);
    }

    return files;
}

bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage)
{
    return extractArchive(archivePath, targetFolder, QString(), {}, cancelled, errorMessage);
}

bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const QString &rootPath,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage)
{
    return extractArchive(archivePath, targetFolder, rootPath, {}, cancelled, errorMessage);
}

bool extractArchive(const QString &archivePath,
                    const QString &targetFolder,
                    const QString &rootPath,
                    const QSet<QString> &ignoredPaths,
                    const std::atomic_bool &cancelled,
                    QString *errorMessage)
{
    QString normalizedRoot;
    QString rootPrefix;
    if (!rootPath.trimmed().isEmpty()) {
        QString slashRoot = rootPath;
        slashRoot.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const auto safeRoot = safeRelativePath(slashRoot);
        if (!safeRoot) {
            if (slashRoot.contains(QLatin1String(".."))) {
                *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                    .arg(rootPath);
                return false;
            }
        } else {
            normalizedRoot = *safeRoot;
            rootPrefix = normalizedRoot + QLatin1Char('/');
        }
    }

    QSet<QString> normalizedIgnored;
    QStringList ignoredPrefixes;
    for (const QString &ignored : ignoredPaths) {
        QString slashIgnored = ignored;
        slashIgnored.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (const auto safe = safeRelativePath(slashIgnored)) {
            normalizedIgnored.insert(*safe);
            ignoredPrefixes.append(*safe + QLatin1Char('/'));
        }
    }
    const auto isIgnored = [&](const QString &entryRelPath) {
        if (normalizedIgnored.contains(entryRelPath))
            return true;
        for (const QString &prefix : std::as_const(ignoredPrefixes)) {
            if (entryRelPath.startsWith(prefix))
                return true;
        }
        return false;
    };

    const QDir target(targetFolder);
    if (!target.mkpath(QStringLiteral("."))) {
        *errorMessage = translate("Could not create the folder %1.").arg(targetFolder);
        return false;
    }

    const ReaderPointer reader = createReader();
    if (openArchive(reader.get(), archivePath) < ARCHIVE_WARN) {
        *errorMessage = readerError(reader.get());
        return false;
    }

    while (!cancelled) {
        archive_entry *entry = nullptr;
        const int result = archive_read_next_header(reader.get(), &entry);
        if (result == ARCHIVE_EOF)
            return true;
        if (result < ARCHIVE_WARN) {
            *errorMessage = readerError(reader.get());
            return false;
        }

        const QString path = entryPath(entry);
        const auto type = archive_entry_filetype(entry);
        const auto relativePath = safeRelativePath(path);
        if (!relativePath) {
            // The root folder itself is sometimes listed as "./".
            if (type == AE_IFDIR && !path.contains(QLatin1String("..")))
                continue;
            if (!normalizedRoot.isEmpty())
                continue;
            *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                .arg(path);
            return false;
        }

        if (isIgnored(*relativePath))
            continue;

        QString destinationPath = *relativePath;
        if (!normalizedRoot.isEmpty()) {
            if (destinationPath == normalizedRoot)
                continue;
            if (!destinationPath.startsWith(rootPrefix))
                continue;
            destinationPath = destinationPath.mid(rootPrefix.size());
        }

        if (type == AE_IFDIR) {
            if (target.mkpath(destinationPath))
                continue;
            *errorMessage = translate("Could not create the folder %1.").arg(path);
            return false;
        }

        // Links could point outside the target folder.
        if (!isSafeRegularFile(entry)) {
            *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                .arg(path);
            return false;
        }
        if (!extractFile(reader.get(), target.filePath(destinationPath), cancelled, errorMessage))
            return false;
    }
    *errorMessage = translate("Cancelled.");
    return false;
}

bool extractArchiveEntries(const QString &archivePath,
                           const QString &targetFolder,
                           const QHash<QString, QStringList> &destinationsByEntry,
                           const QStringList &foldersToCreate,
                           const std::atomic_bool &cancelled,
                           QString *errorMessage)
{
    QStringList safeFolders;
    safeFolders.reserve(foldersToCreate.size());
    for (const QString &folder : foldersToCreate) {
        const auto safe = safeRelativePath(folder);
        if (!safe) {
            *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                .arg(folder);
            return false;
        }
        safeFolders.append(*safe);
    }

    QHash<QString, QStringList> safeDestinations;
    safeDestinations.reserve(destinationsByEntry.size());
    for (auto it = destinationsByEntry.cbegin(); it != destinationsByEntry.cend(); ++it) {
        if (it.value().isEmpty())
            continue;
        QStringList destinations;
        destinations.reserve(it.value().size());
        for (const QString &destination : it.value()) {
            const auto safe = safeRelativePath(destination);
            if (!safe) {
                *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                    .arg(destination);
                return false;
            }
            destinations.append(*safe);
        }
        safeDestinations.insert(it.key(), std::move(destinations));
    }

    const QDir target(targetFolder);
    if (!target.mkpath(QStringLiteral("."))) {
        *errorMessage = translate("Could not create the folder %1.").arg(targetFolder);
        return false;
    }
    for (const QString &folder : std::as_const(safeFolders)) {
        if (!target.mkpath(folder)) {
            *errorMessage = translate("Could not create the folder %1.").arg(folder);
            return false;
        }
    }

    if (safeDestinations.isEmpty())
        return true;

    const ReaderPointer reader = createReader();
    if (openArchive(reader.get(), archivePath) < ARCHIVE_WARN) {
        *errorMessage = readerError(reader.get());
        return false;
    }

    QSet<QString> remaining;
    remaining.reserve(safeDestinations.size());
    for (auto it = safeDestinations.cbegin(); it != safeDestinations.cend(); ++it)
        remaining.insert(it.key());

    while (!cancelled && !remaining.isEmpty()) {
        archive_entry *entry = nullptr;
        const int result = archive_read_next_header(reader.get(), &entry);
        if (result == ARCHIVE_EOF)
            break;
        if (result < ARCHIVE_WARN) {
            *errorMessage = readerError(reader.get());
            return false;
        }

        const QString path = entryPath(entry);
        if (!remaining.contains(path))
            continue;

        if (!isSafeRegularFile(entry)) {
            *errorMessage = translate("The archive contains an unsafe or unsupported entry: %1")
                                .arg(path);
            return false;
        }

        const QStringList &destinations = safeDestinations.value(path);
        const QString firstPath = target.filePath(destinations.first());
        if (!extractFile(reader.get(), firstPath, cancelled, errorMessage))
            return false;

        for (qsizetype i = 1; i < destinations.size(); ++i) {
            if (cancelled) {
                *errorMessage = translate("Cancelled.");
                return false;
            }
            const QString copyPath = target.filePath(destinations[i]);
            if (!QDir().mkpath(QFileInfo(copyPath).path())) {
                *errorMessage = translate("Could not create the file %1.").arg(copyPath);
                return false;
            }
            if (QFileInfo::exists(copyPath) && !QFile::remove(copyPath)) {
                *errorMessage = translate("Could not write the file %1.").arg(copyPath);
                return false;
            }
            if (!QFile::copy(firstPath, copyPath)) {
                *errorMessage = translate("Could not write the file %1.").arg(copyPath);
                return false;
            }
        }

        remaining.remove(path);
    }

    if (cancelled) {
        *errorMessage = translate("Cancelled.");
        return false;
    }
    if (!remaining.isEmpty()) {
        *errorMessage = translate("The archive is missing the expected file: %1")
                            .arg(*remaining.cbegin());
        return false;
    }
    return true;
}
