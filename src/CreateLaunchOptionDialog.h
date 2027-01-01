#pragma once

#include "LaunchStore.h"

#include <QDialog>

#include <optional>

class QComboBox;
class QFormLayout;
class QHBoxLayout;
class QLineEdit;
class QPushButton;

class CreateLaunchOptionDialog : public QDialog
{
    Q_OBJECT

public:
    // Browsing for a file starts in the game folder.
    CreateLaunchOptionDialog(const LaunchStore &store,
                             const QString &gamePath,
                             QWidget *parent = nullptr);
    CreateLaunchOptionDialog(const LaunchStore &store,
                             const QString &gamePath,
                             const LaunchOption &existing,
                             QWidget *parent = nullptr);

private:
    CreateLaunchOptionDialog(const LaunchStore &store,
                             const QString &gamePath,
                             std::optional<LaunchOption> existing,
                             QWidget *parent);

    LaunchOption::Type selectedType() const;
    void browseForPath();
    void updateState();
    void saveLaunchOption();

    const LaunchStore &m_store;
    const QString m_gamePath;
    std::optional<QString> m_originalName;
    QFormLayout *m_form;
    QLineEdit *m_nameEdit;
    QComboBox *m_typeCombo;
    QLineEdit *m_argumentsEdit;
    QLineEdit *m_pathEdit;
    QHBoxLayout *m_pathLayout;
    QLineEdit *m_commandEdit;
    QPushButton *m_saveButton;
};
