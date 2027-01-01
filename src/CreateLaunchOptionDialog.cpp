#include "CreateLaunchOptionDialog.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

CreateLaunchOptionDialog::CreateLaunchOptionDialog(const LaunchStore &store,
                                                   const QString &gamePath,
                                                   QWidget *parent)
    : CreateLaunchOptionDialog(store, gamePath, std::nullopt, parent)
{
}

CreateLaunchOptionDialog::CreateLaunchOptionDialog(const LaunchStore &store,
                                                   const QString &gamePath,
                                                   const LaunchOption &existing,
                                                   QWidget *parent)
    : CreateLaunchOptionDialog(store, gamePath, std::optional<LaunchOption>(existing), parent)
{
}

CreateLaunchOptionDialog::CreateLaunchOptionDialog(const LaunchStore &store,
                                                   const QString &gamePath,
                                                   std::optional<LaunchOption> existing,
                                                   QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_gamePath(gamePath)
    , m_originalName(existing ? std::optional<QString>(existing->name) : std::nullopt)
    , m_form(new QFormLayout)
    , m_nameEdit(new QLineEdit(this))
    , m_typeCombo(new QComboBox(this))
    , m_argumentsEdit(new QLineEdit(this))
    , m_pathEdit(new QLineEdit(this))
    , m_pathLayout(new QHBoxLayout)
    , m_commandEdit(new QLineEdit(this))
    , m_saveButton(new QPushButton(existing ? tr("Save") : tr("Create"), this))
{
    setWindowTitle(existing ? tr("Edit launch option") : tr("Create launch option"));
    setMinimumWidth(480);

    m_typeCombo->addItem(tr("exe"), QVariant::fromValue(LaunchOption::Type::Executable));
    m_typeCombo->addItem(tr("script"), QVariant::fromValue(LaunchOption::Type::Script));
    m_typeCombo->addItem(tr("command"), QVariant::fromValue(LaunchOption::Type::Command));

    if (existing) {
        m_nameEdit->setText(existing->name);
        const int typeIndex = m_typeCombo->findData(QVariant::fromValue(existing->type));
        if (typeIndex >= 0)
            m_typeCombo->setCurrentIndex(typeIndex);
        m_argumentsEdit->setText(existing->arguments);
        m_pathEdit->setText(existing->path);
        m_commandEdit->setText(existing->command);
    }

    auto *browseButton = new QToolButton(this);
    browseButton->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    browseButton->setToolTip(tr("Select file"));
    browseButton->setAccessibleName(tr("Select file to launch"));

    m_pathLayout->addWidget(m_pathEdit);
    m_pathLayout->addWidget(browseButton);

    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_form->addRow(tr("Name"), m_nameEdit);
    m_form->addRow(tr("Type"), m_typeCombo);
    m_form->addRow(tr("Arguments"), m_argumentsEdit);
    m_form->addRow(tr("Path"), m_pathLayout);
    m_form->addRow(tr("Command"), m_commandEdit);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(m_form);
    layout->addWidget(m_saveButton);

    m_saveButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &CreateLaunchOptionDialog::updateState);
    connect(m_typeCombo, &QComboBox::currentIndexChanged,
            this, &CreateLaunchOptionDialog::updateState);
    connect(m_pathEdit, &QLineEdit::textChanged, this, &CreateLaunchOptionDialog::updateState);
    connect(m_commandEdit, &QLineEdit::textChanged, this, &CreateLaunchOptionDialog::updateState);
    connect(browseButton, &QToolButton::clicked, this, &CreateLaunchOptionDialog::browseForPath);
    connect(m_saveButton, &QPushButton::clicked,
            this, &CreateLaunchOptionDialog::saveLaunchOption);

    updateState();
}

LaunchOption::Type CreateLaunchOptionDialog::selectedType() const
{
    return m_typeCombo->currentData().value<LaunchOption::Type>();
}

void CreateLaunchOptionDialog::browseForPath()
{
    const bool isScript = selectedType() == LaunchOption::Type::Script;
    // Programs and scripts do not need a file extension on every platform.
    const QString filter = isScript
        ? tr("Scripts (*.sh *.command *.bat *.cmd *.ps1 *.py);;All files (*)")
        : tr("Executables (*.exe *.app);;All files (*)");

    const QString path = QFileDialog::getOpenFileName(
        this,
        isScript ? tr("Select script") : tr("Select executable"),
        m_pathEdit->text().isEmpty() ? m_gamePath : m_pathEdit->text(),
        filter);
    if (!path.isEmpty())
        m_pathEdit->setText(QDir::toNativeSeparators(path));
}

void CreateLaunchOptionDialog::updateState()
{
    const bool isCommand = selectedType() == LaunchOption::Type::Command;
    m_form->setRowVisible(m_argumentsEdit, !isCommand);
    m_form->setRowVisible(m_pathLayout, !isCommand);
    m_form->setRowVisible(m_commandEdit, isCommand);

    bool validTarget = false;
    if (isCommand) {
        validTarget = !m_commandEdit->text().trimmed().isEmpty();
    } else {
        // macOS applications are folders that are handled as a single file.
        const QFileInfo file(m_pathEdit->text());
        validTarget = file.isAbsolute() && (file.isFile() || file.isBundle());
    }
    m_saveButton->setEnabled(!m_nameEdit->text().trimmed().isEmpty() && validTarget);
}

void CreateLaunchOptionDialog::saveLaunchOption()
{
    const LaunchOption::Type type = selectedType();
    const bool isCommand = type == LaunchOption::Type::Command;
    const LaunchOption option{
        m_nameEdit->text().trimmed(),
        type,
        isCommand ? QString() : m_pathEdit->text(),
        isCommand ? QString() : m_argumentsEdit->text().trimmed(),
        isCommand ? m_commandEdit->text().trimmed() : QString()};

    QString errorMessage;
    const bool saved = m_originalName
        ? m_store.update(*m_originalName, option, &errorMessage)
        : m_store.add(option, &errorMessage);
    if (!saved) {
        const QString title = m_originalName
            ? tr("Could not update launch option")
            : tr("Could not create launch option");
        QMessageBox::warning(this, title, errorMessage);
        return;
    }
    accept();
}
