#include "InstallModDialog.h"

#include "Configuration.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// Sorts folders before files, then by name.
class ArchiveTreeItem : public QTreeWidgetItem
{
public:
    enum Type { Folder = QTreeWidgetItem::UserType, File };

    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<(const QTreeWidgetItem &other) const override
    {
        if (type() != other.type())
            return type() < other.type();
        return text(0).compare(other.text(0), Qt::CaseInsensitive) < 0;
    }
};

} // namespace

InstallModDialog::InstallModDialog(const QString &archivePath,
                                   const QList<ArchiveEntry> &entries,
                                   const ModStore &store,
                                   QWidget *parent)
    : QDialog(parent)
    , m_archivePath(archivePath)
    , m_store(store)
    , m_nameEdit(new QLineEdit(QFileInfo(archivePath).completeBaseName().trimmed(), this))
    , m_nameErrorLabel(new QLabel(tr("Cannot be used as a folder name."), this))
    , m_tree(new QTreeWidget(this))
    , m_progress(new QProgressBar(this))
{
    setWindowTitle(tr("Install mod"));
    resize(560, 480);

    m_nameEdit->setPlaceholderText(tr("Mod name"));
    m_nameEdit->setAccessibleName(tr("Mod name"));
    m_nameEdit->setToolTip(QDir::toNativeSeparators(archivePath).toHtmlEscaped());

    m_nameErrorLabel->setWordWrap(true);
    m_nameErrorLabel->hide();

    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setAccessibleName(tr("Archive contents"));
    fillTree(entries);

    // An empty range shows a busy indicator.
    m_progress->setRange(0, 0);
    m_progress->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_installButton = buttons->addButton(tr("Install"), QDialogButtonBox::AcceptRole);
    m_installButton->setDefault(true);
    connect(m_nameEdit, &QLineEdit::textChanged, this, &InstallModDialog::updateState);
    connect(buttons, &QDialogButtonBox::accepted, this, &InstallModDialog::startInstall);
    connect(buttons, &QDialogButtonBox::rejected, this, &InstallModDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_nameEdit);
    layout->addWidget(m_nameErrorLabel);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_progress);
    layout->addWidget(buttons);

    updateState();
}

InstallModDialog::~InstallModDialog()
{
    if (m_thread) {
        m_cancelled = true;
        m_thread->wait();
    }
}

void InstallModDialog::reject()
{
    // finishInstall() closes the dialog once the worker thread has stopped.
    if (m_thread)
        m_cancelled = true;
    else
        QDialog::reject();
}

void InstallModDialog::updateState()
{
    const QString name = m_nameEdit->text().trimmed();
    const bool valid = Configuration::isValidValue(name.toLower());
    m_nameErrorLabel->setVisible(!name.isEmpty() && !valid);
    m_installButton->setEnabled(!m_thread && valid);
}

void InstallModDialog::startInstall()
{
    const QString modName = m_nameEdit->text().trimmed();
    m_nameEdit->setEnabled(false);
    m_installButton->setEnabled(false);
    m_progress->show();

    // Large mods take a while to extract, so keep the window responsive.
    m_thread.reset(QThread::create([this, modName] {
        m_installed = m_store.install(m_archivePath, modName, m_cancelled, &m_errorMessage);
    }));
    connect(m_thread.get(), &QThread::finished, this, &InstallModDialog::finishInstall);
    m_thread->start();
}

void InstallModDialog::finishInstall()
{
    m_thread->wait();
    m_thread.release()->deleteLater();

    if (m_installed) {
        accept();
        return;
    }
    if (m_cancelled) {
        QDialog::reject();
        return;
    }

    m_progress->hide();
    m_nameEdit->setEnabled(true);
    updateState();
    QMessageBox::warning(this, tr("Could not install mod"), m_errorMessage);
}

void InstallModDialog::fillTree(const QList<ArchiveEntry> &entries)
{
    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon fileIcon = style()->standardIcon(QStyle::SP_FileIcon);
    QHash<QString, QTreeWidgetItem *> itemsByPath;

    for (const ArchiveEntry &entry : entries) {
        const QStringList parts = entry.path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QTreeWidgetItem *parent = m_tree->invisibleRootItem();
        QString path;

        // Archives do not always list folders separately, so create any missing ones.
        for (qsizetype i = 0; i < parts.size(); ++i) {
            if (parts[i] == QLatin1String("."))
                continue;

            path += QLatin1Char('/') + parts[i];
            QTreeWidgetItem *&item = itemsByPath[path];
            if (!item) {
                const bool isFolder = entry.isFolder || i + 1 < parts.size();
                item = new ArchiveTreeItem(
                    parent, isFolder ? ArchiveTreeItem::Folder : ArchiveTreeItem::File);
                item->setText(0, parts[i]);
                item->setIcon(0, isFolder ? folderIcon : fileIcon);
            }
            parent = item;
        }
    }

    m_tree->sortItems(0, Qt::AscendingOrder);
    m_tree->expandToDepth(0);
}
