#pragma once

#include "PathStore.h"

#include <QDialog>

#include <optional>

class QLineEdit;
class QPushButton;

class CreatePathDialog : public QDialog
{
    Q_OBJECT

public:
    // Browsing for a folder starts in the game folder.
    CreatePathDialog(const PathStore &store,
                     const QString &gamePath,
                     QWidget *parent = nullptr);
    CreatePathDialog(const PathStore &store,
                     const QString &gamePath,
                     const TargetPath &existing,
                     QWidget *parent = nullptr);

    TargetPath targetPath() const;

private:
    CreatePathDialog(const PathStore &store,
                     const QString &gamePath,
                     std::optional<TargetPath> existing,
                     QWidget *parent);

    void browseForPath();
    void updateState();
    void savePath();

    const PathStore &m_store;
    const QString m_gamePath;
    std::optional<QString> m_originalName;
    TargetPath m_targetPath;
    QLineEdit *m_nameEdit;
    QLineEdit *m_pathEdit;
    QPushButton *m_saveButton;
};
