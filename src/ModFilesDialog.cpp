#include "ModFilesDialog.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {

enum Column { NameColumn, SizeColumn, ColumnCount };

// Sorts folders before files, then by name.
class ModFileTreeItem : public QTreeWidgetItem
{
public:
    enum Type { Folder = QTreeWidgetItem::UserType, File };
    enum Role { PathRole = Qt::UserRole, NameRole };

    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<(const QTreeWidgetItem &other) const override
    {
        if (type() != other.type())
            return type() < other.type();
        return data(NameColumn, NameRole)
                   .toString()
                   .compare(other.data(NameColumn, NameRole).toString(), Qt::CaseInsensitive)
            < 0;
    }
};

} // namespace

ModFilesDialog::ModFilesDialog(const QString &modName,
                               const QString &modPath,
                               QWidget *parent)
    : QDialog(parent)
    , m_modPath(modPath)
    , m_rootDir(modPath)
    , m_summaryLabel(new QLabel(this))
    , m_tree(new QTreeWidget(this))
{
    setWindowTitle(tr("Preview files - %1").arg(modName));
    resize(560, 480);

    auto *pathLabel = new QLabel(QDir::toNativeSeparators(m_modPath), this);
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pathLabel->setWordWrap(true);

    m_tree->setColumnCount(ColumnCount);
    m_tree->setHeaderLabels({tr("Name"), tr("Size")});
    m_tree->headerItem()->setTextAlignment(SizeColumn, Qt::AlignRight | Qt::AlignVCenter);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionsMovable(false);
    m_tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(SizeColumn, QHeaderView::ResizeToContents);
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setAccessibleName(tr("Mod files"));
    fillTree();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *openFolderButton =
        buttons->addButton(tr("Open folder"), QDialogButtonBox::ActionRole);
    connect(openFolderButton, &QPushButton::clicked, this, &ModFilesDialog::openModFolder);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(pathLabel);
    layout->addWidget(m_summaryLabel);
    layout->addWidget(m_tree, 1);
    layout->addWidget(buttons);
}

void ModFilesDialog::fillTree()
{
    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon fileIcon = style()->standardIcon(QStyle::SP_FileIcon);

    int fileCount = 0;
    populateDirectory(m_modPath, nullptr, folderIcon, fileIcon, &fileCount);

    m_tree->sortItems(NameColumn, Qt::AscendingOrder);
    m_tree->expandToDepth(0);

    if (m_tree->topLevelItemCount() == 0) {
        m_summaryLabel->setText(tr("This mod folder is empty."));
    } else {
        m_summaryLabel->setText(
            fileCount == 1 ? tr("1 file") : tr("%1 files").arg(fileCount));
    }
}

void ModFilesDialog::populateDirectory(const QString &dirPath,
                                       QTreeWidgetItem *parent,
                                       const QIcon &folderIcon,
                                       const QIcon &fileIcon,
                                       int *fileCount)
{
    const QDir dir(dirPath);
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::System);

    for (const QFileInfo &info : entries) {
        const bool isFolder = info.isDir();
        const int itemType = isFolder ? ModFileTreeItem::Folder : ModFileTreeItem::File;
        auto *item = parent ? new ModFileTreeItem(parent, itemType)
                            : new ModFileTreeItem(m_tree, itemType);

        const QString relativePath = m_rootDir.relativeFilePath(info.filePath());
        item->setData(NameColumn, ModFileTreeItem::PathRole, info.filePath());
        item->setData(NameColumn, ModFileTreeItem::NameRole, info.fileName());
        item->setText(NameColumn, info.fileName());
        item->setIcon(NameColumn, isFolder ? folderIcon : fileIcon);
        item->setToolTip(NameColumn, QDir::toNativeSeparators(relativePath));

        if (isFolder) {
            if (!info.isSymLink())
                populateDirectory(info.filePath(), item, folderIcon, fileIcon, fileCount);
        } else {
            ++(*fileCount);
            item->setText(SizeColumn, m_locale.formattedDataSize(info.size()));
            item->setTextAlignment(SizeColumn, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
}

void ModFilesDialog::openModFolder()
{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(m_modPath))) {
        QMessageBox::warning(
            this,
            tr("Could not open folder"),
            tr("Could not open %1.").arg(QDir::toNativeSeparators(m_modPath)));
    }
}
