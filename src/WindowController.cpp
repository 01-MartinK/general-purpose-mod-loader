#include "WindowController.h"

#include "ConfigurationDialog.h"
#include "MainWindow.h"
#include "ModWindow.h"

WindowController::WindowController(const ConfigurationStore &store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

void WindowController::start()
{
    const QList<Configuration> recent = m_store.loadRecent();
    if (recent.isEmpty())
        showConfigurations();
    else
        openConfiguration(recent.first());
}

void WindowController::showConfigurations()
{
    auto *window = new MainWindow(m_store);
    connect(window, &MainWindow::configurationSelected, this, &WindowController::openConfiguration);
    replaceWindow(WindowPointer(window));
}

void WindowController::openConfiguration(const Configuration &configuration)
{
    m_store.markRecent(configuration);

    QList<Configuration> recent = m_store.loadRecent();
    recent.removeIf([&configuration](const Configuration &other) {
        return other.value == configuration.value;
    });

    const QString folderPath = m_store.folderPath(configuration);
    auto *window = new ModWindow(
        configuration, recent, ModStore(folderPath), LaunchStore(folderPath), PathStore(folderPath));
    connect(window, &ModWindow::configurationSelected, this, &WindowController::openConfiguration);
    connect(window, &ModWindow::showConfigurationsRequested,
            this, &WindowController::showConfigurations);
    connect(window, &ModWindow::editConfigurationRequested, this, [this, window] {
        editConfiguration(window);
    });
    replaceWindow(WindowPointer(window));
}

void WindowController::editConfiguration(ModWindow *window)
{
    ConfigurationDialog dialog(m_store, window->configuration(), window);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const Configuration updated = dialog.configuration();
    const QString folderPath = m_store.folderPath(updated);
    window->setConfiguration(
        updated, ModStore(folderPath), LaunchStore(folderPath), PathStore(folderPath));
}

void WindowController::replaceWindow(WindowPointer window)
{
    // Keep the size and position when switching between two configurations. The
    // configuration window and the mod window each have their own default size.
    if (m_window && m_window->metaObject() == window->metaObject())
        window->setGeometry(m_window->geometry());

    // Show the new window first, because closing the last window quits the application.
    window->show();
    if (m_window)
        m_window->close();
    m_window = std::move(window);
}
