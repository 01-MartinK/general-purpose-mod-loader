#pragma once

#include "ModStore.h"
#include "PathStore.h"

#include <QList>
#include <QString>

class QWidget;

struct PreprocessResult
{
    int linkedFiles = 0;
    int removedLinks = 0;
};

struct ClearResult
{
    int removedFiles = 0;
};

struct PreprocessContext
{
    QString configurationPath;
    QString gamePath;
    QList<Mod> mods;
    QList<TargetPath> paths;
    PreprocessResult result;
    QWidget *parentWidget = nullptr;
};

// Listener interface implemented by configuration helpers (and other hooks)
// that need to participate in the preprocess lifecycle.
class PreprocessListener
{
public:
    virtual ~PreprocessListener() = default;

    // Called before mods are hardlinked/unlinked.
    // Return false to abort preprocessing; leave errorMessage empty for user cancellation.
    virtual bool onBeforePreprocess(const PreprocessContext &context, QString *errorMessage)
    {
        Q_UNUSED(context);
        Q_UNUSED(errorMessage);
        return true;
    }

    // Called after mods have been hardlinked/unlinked.
    // Return false and set errorMessage to report failure.
    virtual bool onAfterPreprocess(const PreprocessContext &context, QString *errorMessage)
    {
        Q_UNUSED(context);
        Q_UNUSED(errorMessage);
        return true;
    }
};

// Runs preprocessing and notifies registered PreprocessListeners before and after linking.
class Preprocessor
{
public:
    void addListener(PreprocessListener *listener);
    void removeListener(PreprocessListener *listener);
    void clearListeners();

    bool run(const PreprocessContext &context,
             QString *errorMessage,
             PreprocessResult *result = nullptr) const;

private:
    QList<PreprocessListener *> m_listeners;
};

// Returns the path to base_files.txt inside a configuration folder.
QString baseFilesPath(const QString &configurationPath);

// Hardlinks active mods' folder contents into their assigned target paths
// (higher priority numbers overwrite lower ones), and removes existing hardlinks
// from target paths for inactive mods.
// Creates base_files.txt before modifying target paths if it does not exist yet.
// Returns false and sets errorMessage if any filesystem operation fails.
bool preprocess(const QString &configurationPath,
                const QList<Mod> &mods,
                const QList<TargetPath> &paths,
                QString *errorMessage,
                PreprocessResult *result = nullptr);

// Removes any existing hardlinks in the configured target paths that point to
// files inside the given mod's folder, along with any empty directories left behind.
// Returns false and sets errorMessage if any filesystem operation fails.
bool removeModLinks(const QString &configurationPath,
                    const Mod &mod,
                    const QList<TargetPath> &paths,
                    QString *errorMessage,
                    int *removedLinks = nullptr);

// Removes all files from the configured target paths that are not listed in
// <configuration>/base_files.txt, along with any empty directories left behind.
// Returns false and sets errorMessage if base_files.txt does not exist or any
// filesystem operation fails.
bool clearTargetPaths(const QString &configurationPath,
                      const QList<TargetPath> &paths,
                      QString *errorMessage,
                      ClearResult *result = nullptr);
