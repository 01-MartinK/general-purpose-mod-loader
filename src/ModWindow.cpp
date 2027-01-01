#include "ModWindow.h"

#include "ArchiveReader.h"
#include "InstallModDialog.h"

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

QWidget *createPanel(const QString &title, QListWidget *list)
{
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(new QLabel(title));
    layout->addWidget(list);
    list->setAccessibleName(title);
    return panel;
}

} // namespace

ModWindow::ModWindow(const Configuration &configuration,
                     const QList<Configuration> &recentConfigurations,
                     const ModStore &store,
                     QWidget *parent)
    : QMainWindow(parent)
    , m_store(store)
    , m_modList(new QListWidget)
{
    setWindowTitle(tr("%1 - General Purpose Mod Loader").arg(configuration.name));
    resize(1024, 768);

    createMenuBar(recentConfigurations);
    createPanels();
    reloadMods();
}

void ModWindow::createMenuBar(const QList<Configuration> &recentConfigurations)
{
    // The native macOS menu bar sits outside the window and does not show
    // top-level actions that have no submenu, such as "Launch".
    menuBar()->setNativeMenuBar(false);

    QMenu *configurationsMenu = menuBar()->addMenu(tr("Configurations"));

    QMenu *recentMenu = configurationsMenu->addMenu(tr("Open recent"));
    recentMenu->setEnabled(!recentConfigurations.isEmpty());
    for (const Configuration &recent : recentConfigurations) {
        // A single "&" in a menu text marks a shortcut key instead of being shown.
        QString text = recent.name;
        text.replace(QLatin1Char('&'), QStringLiteral("&&"));
        QAction *action = recentMenu->addAction(text);
        connect(action, &QAction::triggered, this,
                [this, recent] { emit configurationSelected(recent); });
    }

    QAction *showAction = configurationsMenu->addAction(tr("Show configuration"));
    connect(showAction, &QAction::triggered, this, &ModWindow::showConfigurationsRequested);

    configurationsMenu->addSeparator();
    QAction *exitAction = configurationsMenu->addAction(tr("Exit"));
    connect(exitAction, &QAction::triggered, qApp, &QApplication::quit);

    QAction *installAction = menuBar()->addAction(tr("Install mod"));
    connect(installAction, &QAction::triggered, this, &ModWindow::selectModArchive);

    // Not implemented yet.
    menuBar()->addAction(tr("Launch"));
}

void ModWindow::createPanels()
{
    m_modList->setDragDropMode(QAbstractItemView::InternalMove);
    // Queued, so that the list has finished handling the drop before it can be reloaded.
    connect(m_modList->model(), &QAbstractItemModel::rowsMoved,
            this, &ModWindow::saveModOrder, Qt::QueuedConnection);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(createPanel(tr("Mod list"), m_modList));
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
    m_modList->clear();

    QString errorMessage;
    const auto mods = m_store.loadAll(&errorMessage);
    if (!mods) {
        statusBar()->showMessage(errorMessage);
        return;
    }
    for (const Mod &mod : *mods) {
        auto *item = new QListWidgetItem(mod.name, m_modList);
        item->setData(Qt::UserRole, mod.path);
        // Mods can be dropped between other mods, but not onto them.
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
    }
}

void ModWindow::saveModOrder()
{
    QStringList paths;
    for (int row = 0; row < m_modList->count(); ++row)
        paths.append(m_modList->item(row)->data(Qt::UserRole).toString());

    QString errorMessage;
    if (!m_store.reorder(paths, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not save the mod order"), errorMessage);
        reloadMods();
    }
}
