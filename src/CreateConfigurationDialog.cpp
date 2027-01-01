#include "CreateConfigurationDialog.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

CreateConfigurationDialog::CreateConfigurationDialog(const ConfigurationStore &store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_nameEdit(new QLineEdit(this))
    , m_valueLabel(new QLabel(this))
    , m_gamePathEdit(new QLineEdit(this))
    , m_createButton(new QPushButton(tr("Create"), this))
{
    setWindowTitle(tr("Create configuration"));
    setMinimumWidth(480);

    m_valueLabel->setTextFormat(Qt::PlainText);
    m_valueLabel->setWordWrap(true);

    auto *browseButton = new QToolButton(this);
    browseButton->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    browseButton->setToolTip(tr("Select folder"));
    browseButton->setAccessibleName(tr("Select game folder"));

    auto *gamePathLayout = new QHBoxLayout;
    gamePathLayout->addWidget(m_gamePathEdit);
    gamePathLayout->addWidget(browseButton);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Name"), m_nameEdit);
    form->addRow(QString(), m_valueLabel);
    form->addRow(tr("Game path"), gamePathLayout);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_createButton);

    m_createButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &CreateConfigurationDialog::updateState);
    connect(m_gamePathEdit, &QLineEdit::textChanged, this, &CreateConfigurationDialog::updateState);
    connect(browseButton, &QToolButton::clicked, this, &CreateConfigurationDialog::browseForGamePath);
    connect(m_createButton, &QPushButton::clicked, this, &CreateConfigurationDialog::createConfiguration);

    updateState();
}

void CreateConfigurationDialog::browseForGamePath()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Select game folder"), m_gamePathEdit->text());
    if (!path.isEmpty())
        m_gamePathEdit->setText(QDir::toNativeSeparators(path));
}

void CreateConfigurationDialog::updateState()
{
    const QString value = Configuration::valueFromName(m_nameEdit->text());
    const bool validValue = Configuration::isValidValue(value);

    QString valueText = tr("%1").arg(value);
    if (!value.isEmpty() && !validValue)
        valueText += tr(" (cannot be used as a folder name)");
    m_valueLabel->setText(valueText);

    const QFileInfo gameFolder(m_gamePathEdit->text());
    m_createButton->setEnabled(validValue && gameFolder.isAbsolute() && gameFolder.isDir());
}

void CreateConfigurationDialog::createConfiguration()
{
    const QString name = m_nameEdit->text().trimmed();
    const Configuration configuration{
        name, Configuration::valueFromName(name), m_gamePathEdit->text()};

    QString errorMessage;
    if (!m_store.create(configuration, &errorMessage)) {
        QMessageBox::warning(this, tr("Could not create configuration"), errorMessage);
        return;
    }
    accept();
}
