#include "ConfigurationDialog.h"

#include "helpers/Helper.h"

#include <QComboBox>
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

ConfigurationDialog::ConfigurationDialog(const ConfigurationStore &store, QWidget *parent)
    : ConfigurationDialog(store, std::nullopt, parent)
{
}

ConfigurationDialog::ConfigurationDialog(const ConfigurationStore &store,
                                         const Configuration &configuration,
                                         QWidget *parent)
    : ConfigurationDialog(store, std::optional<Configuration>(configuration), parent)
{
}

ConfigurationDialog::ConfigurationDialog(const ConfigurationStore &store,
                                         std::optional<Configuration> existing,
                                         QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_originalValue(existing ? std::optional<QString>(existing->value) : std::nullopt)
    , m_nameEdit(new QLineEdit(this))
    , m_valueLabel(new QLabel(this))
    , m_gamePathEdit(new QLineEdit(this))
    , m_helperCombo(new QComboBox(this))
    , m_saveButton(new QPushButton(existing ? tr("Save") : tr("Create"), this))
{
    setWindowTitle(existing ? tr("Edit configuration") : tr("Create configuration"));
    setMinimumWidth(480);

    m_valueLabel->setTextFormat(Qt::PlainText);
    m_valueLabel->setWordWrap(true);

    m_helperCombo->addItem(QString(), QString());
    for (const QString &helperName : availableHelpers())
        m_helperCombo->addItem(helperName, helperName);

    if (existing) {
        m_nameEdit->setText(existing->name);
        m_gamePathEdit->setText(existing->gamePath);
        if (!existing->helper.isEmpty()) {
            int helperIndex = m_helperCombo->findData(existing->helper);
            if (helperIndex < 0) {
                helperIndex = m_helperCombo->count();
                m_helperCombo->addItem(existing->helper, existing->helper);
            }
            m_helperCombo->setCurrentIndex(helperIndex);
        }
    }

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
    form->addRow(tr("Helper"), m_helperCombo);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_saveButton);

    m_saveButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &ConfigurationDialog::updateState);
    connect(m_gamePathEdit, &QLineEdit::textChanged, this, &ConfigurationDialog::updateState);
    connect(browseButton, &QToolButton::clicked, this, &ConfigurationDialog::browseForGamePath);
    connect(m_saveButton, &QPushButton::clicked, this, &ConfigurationDialog::saveConfiguration);

    updateState();
}

Configuration ConfigurationDialog::configuration() const
{
    return m_configuration;
}

void ConfigurationDialog::browseForGamePath()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Select game folder"), m_gamePathEdit->text());
    if (!path.isEmpty())
        m_gamePathEdit->setText(QDir::toNativeSeparators(path));
}

void ConfigurationDialog::updateState()
{
    const QString value = Configuration::valueFromName(m_nameEdit->text());
    const bool validValue = Configuration::isValidValue(value);

    QString valueText = tr("%1").arg(value);
    if (!value.isEmpty() && !validValue)
        valueText += tr(" (cannot be used as a folder name)");
    m_valueLabel->setText(valueText);

    const QFileInfo gameFolder(m_gamePathEdit->text());
    m_saveButton->setEnabled(validValue && gameFolder.isAbsolute() && gameFolder.isDir());
}

void ConfigurationDialog::saveConfiguration()
{
    const QString name = m_nameEdit->text().trimmed();
    const Configuration configuration{
        name,
        Configuration::valueFromName(name),
        m_gamePathEdit->text(),
        m_helperCombo->currentData().toString()};

    QString errorMessage;
    const bool saved = m_originalValue
        ? m_store.update(*m_originalValue, configuration, &errorMessage)
        : m_store.create(configuration, &errorMessage);
    if (!saved) {
        const QString title = m_originalValue
            ? tr("Could not update configuration")
            : tr("Could not create configuration");
        QMessageBox::warning(this, title, errorMessage);
        return;
    }

    m_configuration = configuration;
    accept();
}
