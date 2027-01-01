#pragma once

#include "ArchiveReader.h"
#include "ModStore.h"

#include <QDialog>
#include <QList>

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

private:
    void fillTree(const QList<ArchiveEntry> &entries);
    void updateState();
    void startInstall();
    void finishInstall();

    const QString m_archivePath;
    const ModStore m_store;
    QLineEdit *m_nameEdit;
    QLabel *m_nameErrorLabel;
    QTreeWidget *m_tree;
    QProgressBar *m_progress;
    QPushButton *m_installButton;

    // The worker thread writes the results. Read them only after it has finished.
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancelled = false;
    bool m_installed = false;
    QString m_errorMessage;
};
