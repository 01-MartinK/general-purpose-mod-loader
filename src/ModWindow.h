#pragma once

#include "Configuration.h"

#include <QList>
#include <QMainWindow>

// Shows the mods of one opened configuration.
class ModWindow : public QMainWindow
{
    Q_OBJECT

public:
    ModWindow(const Configuration &configuration,
              const QList<Configuration> &recentConfigurations,
              QWidget *parent = nullptr);

signals:
    void configurationSelected(const Configuration &configuration);
    void showConfigurationsRequested();

private:
    void createMenuBar(const QList<Configuration> &recentConfigurations);
    void createPanels();
};
