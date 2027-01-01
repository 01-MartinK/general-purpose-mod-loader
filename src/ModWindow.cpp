#include "ModWindow.h"

#include <QApplication>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QSplitter>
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
                     QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("%1 - General Purpose Mod Loader").arg(configuration.name));
    resize(1024, 768);

    createMenuBar(recentConfigurations);
    createPanels();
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

    // Not implemented yet.
    menuBar()->addAction(tr("Install mod"));
    menuBar()->addAction(tr("Launch"));
}

void ModWindow::createPanels()
{
    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(createPanel(tr("Mod list"), new QListWidget));
    splitter->addWidget(createPanel(tr("Active packages"), new QListWidget));
    splitter->setSizes({500, 500});

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(splitter);
    setCentralWidget(content);
}
