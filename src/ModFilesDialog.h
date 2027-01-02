#pragma once

#include <QDialog>
#include <QDir>
#include <QLocale>
#include <QString>

class QIcon;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

// Shows the installed file and folder tree of a mod.
class ModFilesDialog : public QDialog
{
    Q_OBJECT

public:
    ModFilesDialog(const QString &modName,
                   const QString &modPath,
                   QWidget *parent = nullptr);

private:
    void fillTree();
    void populateDirectory(const QString &dirPath,
                           QTreeWidgetItem *parent,
                           const QIcon &folderIcon,
                           const QIcon &fileIcon,
                           int *fileCount);
    void openModFolder();

    const QString m_modPath;
    const QDir m_rootDir;
    const QLocale m_locale;
    QLabel *m_summaryLabel;
    QTreeWidget *m_tree;
};
