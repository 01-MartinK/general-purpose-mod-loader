#pragma once

#include "ArchiveReader.h"
#include "ModStore.h"

#include <QDialog>
#include <QList>
#include <QSet>

#include <atomic>
#include <memory>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QThread;
class QTreeWidget;

// Shows the folder tree of a selected mod archive and installs it.
// The dialog is accepted once the mod has been installed.
class InstallModDialog : public QDialog
{
    Q_OBJECT

public:
    InstallModDialog(const QString &archivePath,
                     const QList<ArchiveEntry> &entries,
                     const ModStore &store,
                     QWidget *parent = nullptr);
    ~InstallModDialog() override;

    // While installing, this cancels the installation before closing.
    void reject() override;

    QString rootPath() const;
    QSet<QString> ignoredPaths() const;

private:
    void fillTree(const QList<ArchiveEntry> &entries);
    void setRootPath(const QString &rootPath);
    void toggleIgnorePath(const QString &path);
    void updateTreeAppearance();
    void showTreeContextMenu(const QPoint &pos);
    void updateState();
    void startInstall();
    void finishInstall();

    const QString m_archivePath;
    const ModStore m_store;
    QString m_rootPath;
    QSet<QString> m_ignoredPaths;
    QLineEdit *m_nameEdit;
    QLabel *m_nameErrorLabel;
    QLabel *m_rootLabel;
    QTreeWidget *m_tree;
    QProgressBar *m_progress;
    QPushButton *m_installButton;

    // The worker thread writes the results. Read them only after it has finished.
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancelled = false;
    bool m_installed = false;
    QString m_errorMessage;
};
