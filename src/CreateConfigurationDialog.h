#pragma once

#include "ConfigurationStore.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

class CreateConfigurationDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CreateConfigurationDialog(const ConfigurationStore &store, QWidget *parent = nullptr);

private:
    void browseForGamePath();
    void updateState();
    void createConfiguration();

    const ConfigurationStore &m_store;
    QLineEdit *m_nameEdit;
    QLabel *m_valueLabel;
    QLineEdit *m_gamePathEdit;
    QPushButton *m_createButton;
};
