#include "ModWindow.h"

#include "ArchiveReader.h"
#include "CreateLaunchOptionDialog.h"
#include "InstallModDialog.h"
#include "ModTable.h"

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>

namespace {

QWidget *createPanel(const QString &title, QAbstractItemView *list)
{
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(new QLabel(title));
    layout->addWidget(list);
    list->setAccessibleName(title);
    return panel;
}

// A single "&" in a menu text marks a shortcut key instead of being shown.
QString menuText(QString text)
{
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

} // namespace

ModWindow::ModWindow(const Configuration &configuration,
                     const QList<Configuration> &recentConfigurations,
                     const ModStore &store,
                     const LaunchStore &launchStore,
                     QWidget *parent)
    : QMainWindow(parent)
    , m_store(store)
    , m_launchStore(launchStore)
    , m_gamePath(configuration.gamePath)
    , m_modTable(new ModTable)
{
    setWindowTitle(tr("%1 - General Purpose Mod Loader").arg(configuration.name));
    resize(1024, 768);

    createMenuBar(recentConfigurations);
    createPanels();
    reloadMods();
    reloadLaunchOptions();
}

void ModWindow::createMenuBar(const QList<Configuration> &recentConfigurations)
{
    // The native macOS menu bar sits outside the window and does not show
    // top-level actions that have no submenu, such as "Install mod".
    menuBar()->setNativeMenuBar(false);
    // Styling the bar turns off the native look of its items, so they are styled as well.
    menuBar()->setStyleSheet(QStringLiteral(
        "QMenuBar { border-bottom: 1px solid palette(placeholder-text); padding: 4px; }"
        "QMenuBar::item { padding: 4px 10px; background: transparent; }"
        "QMenuBar::item:selected { background: palette(highlight); color: palette(highlighted-text); }"));

    QMenu *configurationsMenu = menuBar()->addMenu(tr("Configurations"));

    QMenu *recentMenu = configurationsMenu->addMenu(tr("Open recent"));
    recentMenu->setEnabled(!recentConfigurations.isEmpty());
    for (const Configuration &recent : recentConfigurations) {
        QAction *action = recentMenu->addAction(menuText(recent.name));
        connect(action, &QAction::triggered, this,
                [this, recent] { emit configurationSelected(recent); });
    }

    QAction *showAction = configurationsMenu->addAction(tr("Open configuration"));
    connect(showAction, &QAction::triggered, this, &ModWindow::showConfigurationsRequested);

    configurationsMenu->addSeparator();
    QAction *exitAction = configurationsMenu->addAction(tr("Exit"));
    connect(exitAction, &QAction::triggered, qApp, &QApplication::quit);

    QAction *installAction = menuBar()->addAction(tr("Install mod"));
    connect(installAction, &QAction::triggered, this, &ModWindow::selectModArchive);

    m_launchMenu = menuBar()->addMenu(tr("Launch"));
    // Owned by the window, so that clearing the menu does not delete it.
    m_createLaunchOptionAction = new QAction(tr("Create launch option"), this);
    connect(m_createLaunchOptionAction, &QAction::triggered, this, &ModWindow::createLaunchOption);
}

void ModWindow::createPanels()
{
    // Queued, so that the table has finished handling the change before it can be reloaded.
    connect(m_modTable, &ModTable::modsChanged,
            this, &ModWindow::saveMods, Qt::QueuedConnection);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(createPanel(tr("Mod list"), m_modTable));
    splitter->addWidget(createPanel(tr("Active packages"), new QListWidget));
    splitter->setSizes({500, 500});

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(splitter);
    setCentralWidget(content);
}

void ModWindow::selectModArchive()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select mod archive"), QString(), tr("Mod archives (*.zip *.rar)"));
    if (path.isEmpty())
        return;

    // Some file dialogs accept a typed file name that does not match the filter.
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("zip") && suffix != QLatin1String("rar")) {
        QMessageBox::warning(this, tr("Unsupported file"),
                             tr("Only zip and rar files can be installed."));
        return;
    }

    QString errorMessage;
    const auto entries = readArchiveEntries(path, &errorMessage);
    if (!entries) {
        QMessageBox::warning(this, tr("Could not open archive"), errorMessage);
        return;
    }

    InstallModDialog dialog(path, *entries, m_store, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadMods();
}

void ModWindow::reloadMods()
{
    QString errorMessage;
    const auto mods = m_store.loadAll(&errorMessage);
    if (!mods)
        statusBar()->showMessage(errorMessage);
    m_modTable->setMods(mods.value_or(QList<Mod>()));
}

void ModWindow::saveMods()
{
    QString errorMessage;
    if (!m_store.update(m_modTable->mods(), &errorMessage)) {
        QMessageBox::warning(this, tr("Could not save the mod list"), errorMessage);
        reloadMods();
    }
}

void ModWindow::createLaunchOption()
{
    CreateLaunchOptionDialog dialog(m_launchStore, m_gamePath, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadLaunchOptions();
}

void ModWindow::reloadLaunchOptions()
{
    QString errorMessage;
    const auto options = m_launchStore.loadAll(&errorMessage);
    if (!options)
        statusBar()->showMessage(errorMessage);

    m_launchMenu->clear();
    // Starting a launch option is not implemented yet.
    for (const LaunchOption &option : options.value_or(QList<LaunchOption>()))
        m_launchMenu->addAction(menuText(option.name));
    m_launchMenu->addSeparator();
    m_launchMenu->addAction(m_createLaunchOptionAction);
}
