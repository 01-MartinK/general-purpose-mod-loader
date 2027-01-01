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
    : QDialog(parent)
    , m_store(store)
    , m_gamePath(gamePath)
    , m_nameEdit(new QLineEdit(this))
    , m_typeCombo(new QComboBox(this))
    , m_pathEdit(new QLineEdit(this))
    , m_createButton(new QPushButton(tr("Create"), this))
{
    setWindowTitle(tr("Create launch option"));
    setMinimumWidth(480);

    m_typeCombo->addItem(tr("exe"), QVariant::fromValue(LaunchOption::Type::Executable));
    m_typeCombo->addItem(tr("script"), QVariant::fromValue(LaunchOption::Type::Script));

    auto *browseButton = new QToolButton(this);
    browseButton->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    browseButton->setToolTip(tr("Select file"));
    browseButton->setAccessibleName(tr("Select file to launch"));

    auto *pathLayout = new QHBoxLayout;
    pathLayout->addWidget(m_pathEdit);
    pathLayout->addWidget(browseButton);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Name"), m_nameEdit);
    form->addRow(tr("Type"), m_typeCombo);
    form->addRow(tr("Path"), pathLayout);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_createButton);

    m_createButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &CreateLaunchOptionDialog::updateState);
    connect(m_pathEdit, &QLineEdit::textChanged, this, &CreateLaunchOptionDialog::updateState);
    connect(browseButton, &QToolButton::clicked, this, &CreateLaunchOptionDialog::browseForPath);
    connect(m_createButton, &QPushButton::clicked,
            this, &CreateLaunchOptionDialog::createLaunchOption);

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
    // macOS applications are folders that are handled as a single file.
    const QFileInfo file(m_pathEdit->text());
    const bool validPath = file.isAbsolute() && (file.isFile() || file.isBundle());
    m_createButton->setEnabled(!m_nameEdit->text().trimmed().isEmpty() && validPath);
}

void CreateLaunchOptionDialog::createLaunchOption()
{
    const LaunchOption option{
        m_nameEdit->text().trimmed(), selectedType(), m_pathEdit->text()};

    QString errorMessage;
    if (!m_store.add(option, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not create launch option"), errorMessage);
        return;
    }
    accept();
}
