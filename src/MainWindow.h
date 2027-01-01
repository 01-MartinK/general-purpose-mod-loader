#pragma once

#include "ConfigurationStore.h"

#include <QMainWindow>

class QListWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const ConfigurationStore &store, QWidget *parent = nullptr);

signals:
    void configurationSelected(const Configuration &configuration);

private:
    void openCreateDialog();
    void reloadConfigurations();

    const ConfigurationStore &m_store;
    QList<Configuration> m_configurations;
    QListWidget *m_configurationList;
};
