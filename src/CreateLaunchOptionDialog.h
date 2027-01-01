#pragma once

#include "LaunchStore.h"

#include <QDialog>

class QComboBox;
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

private:
    LaunchOption::Type selectedType() const;
    void browseForPath();
    void updateState();
    void createLaunchOption();

    const LaunchStore &m_store;
    const QString m_gamePath;
    QLineEdit *m_nameEdit;
    QComboBox *m_typeCombo;
    QLineEdit *m_pathEdit;
    QPushButton *m_createButton;
};
