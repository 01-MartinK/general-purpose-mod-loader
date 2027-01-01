#pragma once

#include "Configuration.h"
#include "ModStore.h"

#include <QList>
#include <QMainWindow>

class QListWidget;

// Shows the mods of one opened configuration.
class ModWindow : public QMainWindow
{
    Q_OBJECT

public:
    ModWindow(const Configuration &configuration,
              const QList<Configuration> &recentConfigurations,
              const ModStore &store,
              QWidget *parent = nullptr);

signals:
    void configurationSelected(const Configuration &configuration);
    void showConfigurationsRequested();

private:
    void createMenuBar(const QList<Configuration> &recentConfigurations);
    void createPanels();
    void selectModArchive();
    void reloadMods();
    void saveModOrder();

    const ModStore m_store;
    QListWidget *m_modList;
};
