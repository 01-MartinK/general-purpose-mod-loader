#include "CreatePathDialog.h"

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

CreatePathDialog::CreatePathDialog(const PathStore &store,
                                   const QString &gamePath,
                                   QWidget *parent)
    : CreatePathDialog(store, gamePath, std::nullopt, parent)
{
}

CreatePathDialog::CreatePathDialog(const PathStore &store,
                                   const QString &gamePath,
                                   const TargetPath &existing,
                                   QWidget *parent)
    : CreatePathDialog(store, gamePath, std::optional<TargetPath>(existing), parent)
{
}

CreatePathDialog::CreatePathDialog(const PathStore &store,
                                   const QString &gamePath,
                                   std::optional<TargetPath> existing,
                                   QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_gamePath(gamePath)
    , m_originalName(existing ? std::optional<QString>(existing->name) : std::nullopt)
    , m_nameEdit(new QLineEdit(this))
    , m_pathEdit(new QLineEdit(this))
    , m_saveButton(new QPushButton(existing ? tr("Save") : tr("Create"), this))
{
    setWindowTitle(existing ? tr("Edit path") : tr("Create path"));
    setMinimumWidth(480);

    if (existing) {
        m_nameEdit->setText(existing->name);
        m_pathEdit->setText(existing->path);
    }

    auto *browseButton = new QToolButton(this);
    browseButton->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    browseButton->setToolTip(tr("Select folder"));
    browseButton->setAccessibleName(tr("Select path folder"));

    auto *pathLayout = new QHBoxLayout;
    pathLayout->addWidget(m_pathEdit);
    pathLayout->addWidget(browseButton);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Name"), m_nameEdit);
    form->addRow(tr("Path"), pathLayout);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_saveButton);

    m_saveButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &CreatePathDialog::updateState);
    connect(m_pathEdit, &QLineEdit::textChanged, this, &CreatePathDialog::updateState);
    connect(browseButton, &QToolButton::clicked, this, &CreatePathDialog::browseForPath);
    connect(m_saveButton, &QPushButton::clicked, this, &CreatePathDialog::savePath);

    updateState();
}

TargetPath CreatePathDialog::targetPath() const
{
    return m_targetPath;
}

void CreatePathDialog::browseForPath()
{
    const QString path = QFileDialog::getExistingDirectory(
        this,
        tr("Select folder"),
        m_pathEdit->text().isEmpty() ? m_gamePath : m_pathEdit->text());
    if (!path.isEmpty())
        m_pathEdit->setText(QDir::toNativeSeparators(path));
}

void CreatePathDialog::updateState()
{
    const QFileInfo folder(m_pathEdit->text());
    const bool validPath = folder.isAbsolute() && folder.isDir();
    m_saveButton->setEnabled(!m_nameEdit->text().trimmed().isEmpty() && validPath);
}

void CreatePathDialog::savePath()
{
    const TargetPath entry{m_nameEdit->text().trimmed(), m_pathEdit->text()};

    QString errorMessage;
    const bool saved = m_originalName
        ? m_store.update(*m_originalName, entry, &errorMessage)
        : m_store.add(entry, &errorMessage);
    if (!saved) {
        const QString title = m_originalName
            ? tr("Could not update path")
            : tr("Could not create path");
        QMessageBox::warning(this, title, errorMessage);
        return;
    }

    m_targetPath = entry;
    accept();
}
