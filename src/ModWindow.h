#pragma once

#include "Configuration.h"
#include "LaunchStore.h"
#include "ModStore.h"
#include "PathStore.h"
#include "Preprocess.h"
#include "helpers/Helper.h"

#include <QList>
#include <QMainWindow>

#include <memory>

class ModTable;
class QListWidget;
class QPushButton;
struct ArchiveEntry;
struct FomodArchiveFiles;

// Shows the mods of one opened configuration.
class ModWindow : public QMainWindow
{
    Q_OBJECT

public:
    ModWindow(const Configuration &configuration,
              const QList<Configuration> &recentConfigurations,
              const ModStore &store,
              const LaunchStore &launchStore,
              const PathStore &pathStore,
              QWidget *parent = nullptr);

    const Configuration &configuration() const;
    void setConfiguration(const Configuration &configuration,
                          const ModStore &store,
                          const LaunchStore &launchStore,
                          const PathStore &pathStore);

signals:
    void configurationSelected(const Configuration &configuration);
    void showConfigurationsRequested();
    void editConfigurationRequested();

private:
    void createMenuBar(const QList<Configuration> &recentConfigurations);
    void createPanels();
    void selectModArchive();
    bool installFomodArchive(const QString &archivePath,
                             const QList<ArchiveEntry> &entries,
                             const FomodArchiveFiles &fomodFiles);
    void reloadMods();
    void saveMods();
    void updateHelper();
    void showGamePath();
    void runPreprocess();
    void clearPaths();
    void showModContextMenu(const QPoint &pos);
    void previewModFiles(const Mod &mod);
    void renameMod(const Mod &mod);
    void deleteMod(const Mod &mod);
    void createLaunchOption();
    void reloadLaunchOptions();
    void runLaunchOption(const LaunchOption &option);
    void runSelectedLaunchOption();
    void updateLaunchButtonState();
    void showLaunchContextMenu(const QPoint &pos);
    void editLaunchOption(const LaunchOption &option);
    void deleteLaunchOption(const LaunchOption &option);
    void createPath();
    void reloadPaths();
    void showPathContextMenu(const QPoint &pos);
    void editPath(const TargetPath &entry);
    void deletePath(const TargetPath &entry);

    Configuration m_configuration;
    ModStore m_store;
    LaunchStore m_launchStore;
    PathStore m_pathStore;
    Preprocessor m_preprocessor;
    std::unique_ptr<Helper> m_helper;
    ModTable *m_modTable;
    QList<LaunchOption> m_launchOptions;
    QList<TargetPath> m_paths;
    QListWidget *m_launchList;
    QPushButton *m_launchButton;
    QListWidget *m_pathsList;
};
