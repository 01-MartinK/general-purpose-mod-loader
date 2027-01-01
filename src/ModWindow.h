#pragma once

#include "Configuration.h"
#include "LaunchStore.h"
#include "ModStore.h"

#include <QList>
#include <QMainWindow>

class ModTable;
class QAction;
class QMenu;

// Shows the mods of one opened configuration.
class ModWindow : public QMainWindow
{
    Q_OBJECT

public:
    ModWindow(const Configuration &configuration,
              const QList<Configuration> &recentConfigurations,
              const ModStore &store,
              const LaunchStore &launchStore,
              QWidget *parent = nullptr);

    const Configuration &configuration() const;
    void setConfiguration(const Configuration &configuration,
                          const ModStore &store,
                          const LaunchStore &launchStore);

signals:
    void configurationSelected(const Configuration &configuration);
    void showConfigurationsRequested();
    void editConfigurationRequested();

private:
    void createMenuBar(const QList<Configuration> &recentConfigurations);
    void createPanels();
    void selectModArchive();
    void reloadMods();
    void saveMods();
    void showModContextMenu(const QPoint &pos);
    void renameMod(const Mod &mod);
    void deleteMod(const Mod &mod);
    void createLaunchOption();
    void reloadLaunchOptions();

    Configuration m_configuration;
    ModStore m_store;
    LaunchStore m_launchStore;
    ModTable *m_modTable;
    QMenu *m_launchMenu = nullptr;
    QAction *m_createLaunchOptionAction = nullptr;
};
