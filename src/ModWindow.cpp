#include "ModWindow.h"

#include "ArchiveReader.h"
#include "CreateLaunchOptionDialog.h"
#include "CreatePathDialog.h"
#include "Fomod.h"
#include "FomodInstallDialog.h"
#include "InstallModDialog.h"
#include "ModFilesDialog.h"
#include "ModTable.h"
#include "Preprocess.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>

#include <utility>

namespace {

QWidget *createPanel(const QString &title,
                     QAbstractItemView *list,
                     const QList<QWidget *> &headerActions = {},
                     const QList<QWidget *> &leadingHeaderActions = {})
{
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    if (!headerActions.isEmpty() || !leadingHeaderActions.isEmpty()) {
        auto *header = new QHBoxLayout;
        header->setContentsMargins(0, 0, 0, 0);
        for (QWidget *action : leadingHeaderActions)
            header->addWidget(action);
        header->addWidget(new QLabel(title));
        header->addStretch();
        for (QWidget *action : headerActions)
            header->addWidget(action);
        layout->addLayout(header);
    } else {
        layout->addWidget(new QLabel(title));
    }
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
                     const PathStore &pathStore,
                     QWidget *parent)
    : QMainWindow(parent)
    , m_configuration(configuration)
    , m_store(store)
    , m_launchStore(launchStore)
    , m_pathStore(pathStore)
    , m_modTable(new ModTable)
    , m_launchList(new QListWidget)
    , m_launchButton(new QPushButton(tr("Launch")))
    , m_pathsList(new QListWidget)
{
    setWindowTitle(tr("%1 - General Purpose Mod Loader").arg(m_configuration.name));
    resize(1024, 768);

    createMenuBar(recentConfigurations);
    createPanels();
    updateHelper();
    reloadPaths();
    reloadMods();
    reloadLaunchOptions();
}

const Configuration &ModWindow::configuration() const
{
    return m_configuration;
}

void ModWindow::setConfiguration(const Configuration &configuration,
                                 const ModStore &store,
                                 const LaunchStore &launchStore,
                                 const PathStore &pathStore)
{
    m_configuration = configuration;
    m_store = store;
    m_launchStore = launchStore;
    m_pathStore = pathStore;
    updateHelper();
    setWindowTitle(tr("%1 - General Purpose Mod Loader").arg(m_configuration.name));
}

void ModWindow::createMenuBar(const QList<Configuration> &recentConfigurations)
{
    // The native macOS menu bar sits outside the window and does not show
    // top-level actions that have no submenu, such as "Show game path".
    menuBar()->setNativeMenuBar(false);
    // Styling the bar turns off the native look of its items, so they are styled as well.
    menuBar()->setStyleSheet(QStringLiteral(
        "QMenuBar { border-bottom: 1px solid palette(placeholder-text); padding: 4px; }"
        "QMenuBar::item { padding: 4px 10px; background: transparent; }"
        "QMenuBar::item:selected { background: palette(highlight); color: palette(highlighted-text); }"));

    QMenu *configurationsMenu = menuBar()->addMenu(tr("Configurations"));

    QAction *showAction = configurationsMenu->addAction(tr("Open configuration"));
    connect(showAction, &QAction::triggered, this, &ModWindow::showConfigurationsRequested);

    QMenu *recentMenu = configurationsMenu->addMenu(tr("Open recent"));
    recentMenu->setEnabled(!recentConfigurations.isEmpty());
    for (const Configuration &recent : recentConfigurations) {
        QAction *action = recentMenu->addAction(menuText(recent.name));
        connect(action, &QAction::triggered, this,
                [this, recent] { emit configurationSelected(recent); });
    }

    QAction *editAction = configurationsMenu->addAction(tr("Edit configuration"));
    connect(editAction, &QAction::triggered, this, &ModWindow::editConfigurationRequested);

    configurationsMenu->addSeparator();
    QAction *exitAction = configurationsMenu->addAction(tr("Exit"));
    connect(exitAction, &QAction::triggered, qApp, &QApplication::quit);

    QAction *showGamePathAction = menuBar()->addAction(tr("Show game path"));
    connect(showGamePathAction, &QAction::triggered, this, &ModWindow::showGamePath);
}

void ModWindow::createPanels()
{
    // Queued, so that the table has finished handling the change before it can be reloaded.
    connect(m_modTable, &ModTable::modsChanged,
            this, &ModWindow::saveMods, Qt::QueuedConnection);

    m_modTable->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_modTable, &QWidget::customContextMenuRequested,
            this, &ModWindow::showModContextMenu);

    auto *createLaunchButton = new QPushButton(tr("Create launch option"));
    connect(createLaunchButton, &QPushButton::clicked, this, &ModWindow::createLaunchOption);
    connect(m_launchButton, &QPushButton::clicked, this, &ModWindow::runSelectedLaunchOption);
    connect(m_launchList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const int row = m_launchList->row(item);
        if (row >= 0 && row < m_launchOptions.size())
            runLaunchOption(m_launchOptions.at(row));
    });
    connect(m_launchList, &QListWidget::itemSelectionChanged,
            this, &ModWindow::updateLaunchButtonState);
    m_launchList->setFont(m_modTable->font());
    m_launchList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_launchList, &QWidget::customContextMenuRequested,
            this, &ModWindow::showLaunchContextMenu);
    updateLaunchButtonState();

    auto *createPathButton = new QPushButton(tr("Create path"));
    connect(createPathButton, &QPushButton::clicked, this, &ModWindow::createPath);
    m_pathsList->setFont(m_modTable->font());
    m_pathsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_pathsList, &QWidget::customContextMenuRequested,
            this, &ModWindow::showPathContextMenu);

    auto *rightSplitter = new QSplitter(Qt::Vertical);
    rightSplitter->setChildrenCollapsible(false);
    rightSplitter->addWidget(
        createPanel(tr("Launch"), m_launchList, {createLaunchButton, m_launchButton}));
    rightSplitter->addWidget(createPanel(tr("Paths"), m_pathsList, {createPathButton}));

    auto *preprocessButton = new QPushButton(tr("Preprocess"));
    connect(preprocessButton, &QPushButton::clicked, this, &ModWindow::runPreprocess);

    auto *clearButton = new QPushButton(tr("Clear"));
    connect(clearButton, &QPushButton::clicked, this, &ModWindow::clearPaths);

    auto *installButton = new QPushButton(tr("Install mod"));
    connect(installButton, &QPushButton::clicked, this, &ModWindow::selectModArchive);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(
        createPanel(tr("Mod list"), m_modTable, {preprocessButton, clearButton, installButton}));
    splitter->addWidget(rightSplitter);
    splitter->setSizes({500, 500});

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(splitter);
    setCentralWidget(content);
}

void ModWindow::selectModArchive()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select mod archive"), QString(), tr("Mod archives (*.zip *.rar *.7z)"));
    if (path.isEmpty())
        return;

    // Some file dialogs accept a typed file name that does not match the filter.
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QLatin1String("zip") && suffix != QLatin1String("rar")
        && suffix != QLatin1String("7z")) {
        QMessageBox::warning(this, tr("Unsupported file"),
                             tr("Only zip, rar, and 7z files can be installed."));
        return;
    }

    QString errorMessage;
    const auto entries = readArchiveEntries(path, &errorMessage);
    if (!entries) {
        QMessageBox::warning(this, tr("Could not open archive"), errorMessage);
        return;
    }

    if (const auto fomodFiles = findFomodFiles(*entries)) {
        if (installFomodArchive(path, *entries, *fomodFiles))
            return;
    }

    InstallModDialog dialog(path, *entries, m_store, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadMods();
}

bool ModWindow::installFomodArchive(const QString &archivePath,
                                    const QList<ArchiveEntry> &entries,
                                    const FomodArchiveFiles &fomodFiles)
{
    QSet<QString> xmlPaths{fomodFiles.moduleConfigPath};
    if (!fomodFiles.infoPath.isEmpty())
        xmlPaths.insert(fomodFiles.infoPath);

    QString errorMessage;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto xmlFiles = readArchiveFiles(archivePath, xmlPaths, &errorMessage);
    QApplication::restoreOverrideCursor();

    std::optional<FomodConfig> config;
    if (xmlFiles && xmlFiles->contains(fomodFiles.moduleConfigPath))
        config = parseFomodConfig(xmlFiles->value(fomodFiles.moduleConfigPath), &errorMessage);
    else if (errorMessage.isEmpty())
        errorMessage = tr("Could not read ModuleConfig.xml from the archive.");

    if (!config) {
        const auto answer = QMessageBox::question(
            this,
            tr("Could not read FOMOD installer"),
            tr("%1\n\nInstall the archive without the FOMOD installer instead?").arg(errorMessage),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        return answer != QMessageBox::Yes;
    }

    std::optional<FomodInfo> info;
    if (xmlFiles && !fomodFiles.infoPath.isEmpty() && xmlFiles->contains(fomodFiles.infoPath))
        info = parseFomodInfo(xmlFiles->value(fomodFiles.infoPath));

    QHash<QString, QByteArray> imageData;
    const QSet<QString> imagePaths =
        collectFomodImageEntryPaths(*config, entries, fomodFiles.rootPrefix);
    if (!imagePaths.isEmpty()) {
        QString imageError;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        if (const auto loaded = readArchiveFiles(archivePath, imagePaths, &imageError))
            imageData = *loaded;
        QApplication::restoreOverrideCursor();
    }

    FomodEnvironment env;
    env.gamePath = m_configuration.gamePath;

    FomodInstallDialog dialog(
        archivePath, entries, fomodFiles.rootPrefix, *config, info, imageData, env, m_store, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadMods();
    return true;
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

void ModWindow::updateHelper()
{
    m_preprocessor.clearListeners();
    m_helper = createHelper(m_configuration.helper);
    if (m_helper)
        m_preprocessor.addListener(m_helper.get());
}

void ModWindow::showGamePath()
{
    const QString path = m_configuration.gamePath.trimmed();
    if (path.isEmpty() || !QFileInfo(path).isDir()) {
        QMessageBox::warning(
            this,
            tr("Game path not found"),
            path.isEmpty()
                ? tr("No game path is configured.")
                : tr("The game path does not exist: %1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        QMessageBox::warning(
            this,
            tr("Could not open game path"),
            tr("Could not open %1 in the file explorer.").arg(QDir::toNativeSeparators(path)));
    }
}

void ModWindow::runPreprocess()
{
    QString errorMessage;
    PreprocessResult result;
    PreprocessContext context;
    context.configurationPath = m_store.configurationPath();
    context.gamePath = m_configuration.gamePath;
    context.mods = m_modTable->mods();
    context.paths = m_paths;
    context.parentWidget = this;

    const bool ok = m_preprocessor.run(context, &errorMessage, &result);
    if (!ok) {
        if (!errorMessage.isEmpty())
            QMessageBox::warning(this, tr("Preprocess failed"), errorMessage);
        return;
    }
    statusBar()->showMessage(
        tr("Preprocess complete: %1 linked, %2 removed")
            .arg(result.linkedFiles)
            .arg(result.removedLinks),
        5000);
}

void ModWindow::clearPaths()
{
    QString errorMessage;
    ClearResult result;
    if (!clearTargetPaths(m_store.configurationPath(), m_paths, &errorMessage, &result)) {
        if (!errorMessage.isEmpty())
            QMessageBox::warning(this, tr("Clear failed"), errorMessage);
        return;
    }
    statusBar()->showMessage(
        tr("Clear complete: %1 removed").arg(result.removedFiles),
        5000);
}

void ModWindow::showModContextMenu(const QPoint &pos)
{
    const auto mod = m_modTable->modAt(pos);
    if (!mod)
        return;

    QMenu menu(this);
    QAction *previewFilesAction = menu.addAction(tr("Preview files"));
    QAction *renameAction = menu.addAction(tr("Rename"));
    QAction *deleteAction = menu.addAction(tr("Delete"));
    QAction *selected = menu.exec(m_modTable->viewport()->mapToGlobal(pos));
    if (selected == previewFilesAction)
        previewModFiles(*mod);
    else if (selected == renameAction)
        renameMod(*mod);
    else if (selected == deleteAction)
        deleteMod(*mod);
}

void ModWindow::previewModFiles(const Mod &mod)
{
    const QString modPath = mod.path.isEmpty()
        ? QString()
        : QDir(m_store.configurationPath()).filePath(mod.path);
    if (modPath.isEmpty() || !QFileInfo(modPath).isDir()) {
        QMessageBox::warning(
            this,
            tr("Mod folder not found"),
            tr("The folder for \"%1\" does not exist.").arg(mod.name));
        return;
    }

    ModFilesDialog dialog(mod.name, modPath, this);
    dialog.exec();
}

void ModWindow::renameMod(const Mod &mod)
{
    bool accepted = false;
    const QString newName = QInputDialog::getText(
        this, tr("Rename mod"), tr("Name"), QLineEdit::Normal, mod.name, &accepted).trimmed();
    if (!accepted || newName == mod.name)
        return;

    QString errorMessage;
    if (!m_store.rename(mod, newName, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not rename mod"), errorMessage);
        return;
    }
    reloadMods();
}

void ModWindow::deleteMod(const Mod &mod)
{
    const auto answer = QMessageBox::question(
        this,
        tr("Delete mod"),
        tr("Delete \"%1\"? This removes the installed mod files.").arg(mod.name),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    QString errorMessage;
    if (!removeModLinks(m_store.configurationPath(), mod, m_paths, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not delete mod"), errorMessage);
        return;
    }
    if (!m_store.remove(mod, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not delete mod"), errorMessage);
        return;
    }
    reloadMods();
}

void ModWindow::createLaunchOption()
{
    CreateLaunchOptionDialog dialog(m_launchStore, m_configuration.gamePath, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadLaunchOptions();
}

void ModWindow::reloadLaunchOptions()
{
    QString errorMessage;
    const auto options = m_launchStore.loadAll(&errorMessage);
    if (!options)
        statusBar()->showMessage(errorMessage);

    m_launchOptions = options.value_or(QList<LaunchOption>());

    m_launchList->clear();
    for (const LaunchOption &option : std::as_const(m_launchOptions)) {
        auto *item = new QListWidgetItem(option.name, m_launchList);
        const QString toolTip = option.type == LaunchOption::Type::Command
            ? option.command
            : (option.arguments.isEmpty()
                   ? option.path
                   : option.path + QLatin1Char(' ') + option.arguments);
        item->setToolTip(toolTip);
    }
    updateLaunchButtonState();
}

void ModWindow::runLaunchOption(const LaunchOption &option)
{
    QString errorMessage;
    if (!startLaunchOption(option, &errorMessage, m_configuration.gamePath)) {
        QMessageBox::warning(this, tr("Could not launch \"%1\"").arg(option.name), errorMessage);
        return;
    }
    statusBar()->showMessage(tr("Launched %1").arg(option.name), 5000);
}

void ModWindow::runSelectedLaunchOption()
{
    const auto selected = m_launchList->selectedItems();
    if (selected.isEmpty())
        return;
    const int row = m_launchList->row(selected.first());
    if (row >= 0 && row < m_launchOptions.size())
        runLaunchOption(m_launchOptions.at(row));
}

void ModWindow::updateLaunchButtonState()
{
    const auto selected = m_launchList->selectedItems();
    const int row = selected.isEmpty() ? -1 : m_launchList->row(selected.first());
    m_launchButton->setEnabled(row >= 0 && row < m_launchOptions.size());
}

void ModWindow::showLaunchContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_launchList->itemAt(pos);
    if (!item)
        return;
    const int row = m_launchList->row(item);
    if (row < 0 || row >= m_launchOptions.size())
        return;

    const LaunchOption option = m_launchOptions.at(row);
    QMenu menu(this);
    QAction *editAction = menu.addAction(tr("Edit"));
    QAction *deleteAction = menu.addAction(tr("Delete"));
    QAction *selected = menu.exec(m_launchList->viewport()->mapToGlobal(pos));
    if (selected == editAction)
        editLaunchOption(option);
    else if (selected == deleteAction)
        deleteLaunchOption(option);
}

void ModWindow::editLaunchOption(const LaunchOption &option)
{
    CreateLaunchOptionDialog dialog(m_launchStore, m_configuration.gamePath, option, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadLaunchOptions();
}

void ModWindow::deleteLaunchOption(const LaunchOption &option)
{
    const auto answer = QMessageBox::question(
        this,
        tr("Delete launch option"),
        tr("Delete \"%1\"?").arg(option.name),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    QString errorMessage;
    if (!m_launchStore.remove(option, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not delete launch option"), errorMessage);
        return;
    }
    reloadLaunchOptions();
}

void ModWindow::createPath()
{
    CreatePathDialog dialog(m_pathStore, m_configuration.gamePath, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadPaths();
}

void ModWindow::reloadPaths()
{
    QString errorMessage;
    const auto paths = m_pathStore.loadAll(&errorMessage);
    if (!paths)
        statusBar()->showMessage(errorMessage);

    m_paths = paths.value_or(QList<TargetPath>());

    m_pathsList->clear();
    for (const TargetPath &entry : std::as_const(m_paths)) {
        auto *item = new QListWidgetItem(entry.name, m_pathsList);
        item->setToolTip(entry.path);
    }

    m_modTable->setPaths(m_paths);
}

void ModWindow::showPathContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_pathsList->itemAt(pos);
    if (!item)
        return;
    const int row = m_pathsList->row(item);
    if (row < 0 || row >= m_paths.size())
        return;

    const TargetPath entry = m_paths.at(row);
    QMenu menu(this);
    QAction *editAction = menu.addAction(tr("Edit"));
    QAction *deleteAction = menu.addAction(tr("Delete"));
    QAction *selected = menu.exec(m_pathsList->viewport()->mapToGlobal(pos));
    if (selected == editAction)
        editPath(entry);
    else if (selected == deleteAction)
        deletePath(entry);
}

void ModWindow::editPath(const TargetPath &entry)
{
    CreatePathDialog dialog(m_pathStore, m_configuration.gamePath, entry, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const TargetPath updated = dialog.targetPath();
    if (updated.name != entry.name) {
        QString errorMessage;
        if (!m_store.replaceTargetPath(entry.name, updated.name, &errorMessage))
            QMessageBox::warning(this, tr("Could not update mod paths"), errorMessage);
    }
    reloadPaths();
    reloadMods();
}

void ModWindow::deletePath(const TargetPath &entry)
{
    const auto answer = QMessageBox::question(
        this,
        tr("Delete path"),
        tr("Delete \"%1\"?").arg(entry.name),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    QString errorMessage;
    if (!m_pathStore.remove(entry, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not delete path"), errorMessage);
        return;
    }
    if (!m_store.replaceTargetPath(entry.name, QString(), &errorMessage))
        QMessageBox::warning(this, tr("Could not update mod paths"), errorMessage);
    reloadPaths();
    reloadMods();
}
