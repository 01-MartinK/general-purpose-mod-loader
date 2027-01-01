#pragma once

#include "ArchiveReader.h"
#include "Fomod.h"
#include "ModStore.h"

#include <QByteArray>
#include <QDialog>
#include <QHash>
#include <QList>
#include <QPair>
#include <QPixmap>

#include <atomic>
#include <memory>
#include <optional>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QThread;
class QVBoxLayout;

// Guides the user through a FOMOD installer and installs the selected files.
// The dialog is accepted once the mod has been installed.
class FomodInstallDialog : public QDialog
{
    Q_OBJECT

public:
    FomodInstallDialog(const QString &archivePath,
                       const QList<ArchiveEntry> &entries,
                       const QString &rootPrefix,
                       const FomodConfig &config,
                       const std::optional<FomodInfo> &info,
                       const QHash<QString, QByteArray> &imageDataByEntry,
                       const FomodEnvironment &environment,
                       const ModStore &store,
                       QWidget *parent = nullptr);
    ~FomodInstallDialog() override;

    // While installing, this cancels the installation before closing.
    void reject() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    std::optional<int> findFirstVisibleStep() const;
    std::optional<int> findNextVisibleStep(int afterStep) const;
    void reconcileStepSelections(int stepIndex,
                                 const FomodEnvironment &stepEnv,
                                 bool preserveExisting);
    void showStep(int stepIndex);
    void showPluginDetails(int groupIndex, int pluginIndex);
    void showDefaultDetails();
    void setPreviewImage(const QString &fomodImagePath);
    bool currentStepValid() const;
    void updateState();
    void goBack();
    void goNextOrInstall();
    void startInstall();
    void finishInstall();

    const QString m_archivePath;
    const QList<ArchiveEntry> m_entries;
    const QString m_rootPrefix;
    const FomodConfig m_config;
    const std::optional<FomodInfo> m_info;
    const FomodEnvironment m_baseEnv;
    const ModStore m_store;

    QHash<QString, QPixmap> m_imagesByEntry;
    FomodSelections m_selections;
    QList<bool> m_stepVisited;
    QList<int> m_stepHistory;
    int m_currentStep = -1;

    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_nameErrorLabel = nullptr;
    QLabel *m_stepTitleLabel = nullptr;
    QScrollArea *m_groupsScroll = nullptr;
    QWidget *m_groupsContainer = nullptr;
    QVBoxLayout *m_groupsLayout = nullptr;
    QLabel *m_imageLabel = nullptr;
    QLabel *m_detailTitleLabel = nullptr;
    QPlainTextEdit *m_descriptionEdit = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_backButton = nullptr;
    QPushButton *m_nextButton = nullptr;

    // Maps plugin option buttons on the current step to (groupIndex, pluginIndex).
    QHash<QObject *, QPair<int, int>> m_buttonTargets;
    QList<QLabel *> m_groupHintLabels;

    // The worker thread writes the results. Read them only after it has finished.
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancelled = false;
    bool m_installed = false;
    QString m_errorMessage;
};
