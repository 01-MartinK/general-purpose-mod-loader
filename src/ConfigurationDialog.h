#pragma once

#include "ConfigurationStore.h"

#include <QDialog>

#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Creates a new configuration, or edits an existing one when given.
class ConfigurationDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ConfigurationDialog(const ConfigurationStore &store, QWidget *parent = nullptr);
    ConfigurationDialog(const ConfigurationStore &store,
                        const Configuration &configuration,
                        QWidget *parent = nullptr);

    // Valid after the dialog is accepted.
    Configuration configuration() const;

private:
    ConfigurationDialog(const ConfigurationStore &store,
                        std::optional<Configuration> existing,
                        QWidget *parent);

    void browseForGamePath();
    void updateState();
    void saveConfiguration();

    const ConfigurationStore &m_store;
    std::optional<QString> m_originalValue;
    Configuration m_configuration;
    QLineEdit *m_nameEdit;
    QLabel *m_valueLabel;
    QLineEdit *m_gamePathEdit;
    QComboBox *m_helperCombo;
    QPushButton *m_saveButton;
};
