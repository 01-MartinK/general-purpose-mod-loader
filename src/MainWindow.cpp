#include "MainWindow.h"

#include "CreateConfigurationDialog.h"

#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

MainWindow::MainWindow(const ConfigurationStore &store, QWidget *parent)
    : QMainWindow(parent)
    , m_store(store)
    , m_configurationList(new QListWidget)
{
    setWindowTitle(tr("General Purpose Mod Loader"));
    resize(320, 320);

    auto *createButton = new QPushButton(tr("Create configuration"));

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->addWidget(m_configurationList, 1);
    layout->addWidget(createButton, 0, Qt::AlignCenter);
    setCentralWidget(content);

    connect(createButton, &QPushButton::clicked, this, &MainWindow::openCreateDialog);
    connect(m_configurationList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        emit configurationSelected(m_configurations.at(m_configurationList->row(item)));
    });

    reloadConfigurations();
}

void MainWindow::openCreateDialog()
{
    CreateConfigurationDialog dialog(m_store, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadConfigurations();
}

void MainWindow::reloadConfigurations()
{
    m_configurationList->clear();
    m_configurations = m_store.loadAll();
    for (const Configuration &configuration : std::as_const(m_configurations)) {
        auto *item = new QListWidgetItem(configuration.name, m_configurationList);
        item->setToolTip(configuration.gamePath);
    }
    m_configurationList->setVisible(!m_configurations.isEmpty());
}
