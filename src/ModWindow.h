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

signals:
    void configurationSelected(const Configuration &configuration);
    void showConfigurationsRequested();

private:
    void createMenuBar(const QList<Configuration> &recentConfigurations);
    void createPanels();
    void selectModArchive();
    void reloadMods();
    void saveMods();
    void createLaunchOption();
    void reloadLaunchOptions();

    const ModStore m_store;
    const LaunchStore m_launchStore;
    const QString m_gamePath;
    ModTable *m_modTable;
    QMenu *m_launchMenu = nullptr;
    QAction *m_createLaunchOptionAction = nullptr;
};
