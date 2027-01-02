#include "InstallModDialog.h"

#include "Configuration.h"

#include <QAction>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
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
    enum Role { PathRole = Qt::UserRole, NameRole };

    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<(const QTreeWidgetItem &other) const override
    {
        if (type() != other.type())
            return type() < other.type();
        return data(0, NameRole).toString().compare(other.data(0, NameRole).toString(),
                                                    Qt::CaseInsensitive)
            < 0;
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
    , m_rootLabel(new QLabel(this))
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

    m_rootLabel->setToolTip(
        tr("Right-click a folder to set it as the root, or right-click files and folders to ignore them."));

    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setAccessibleName(tr("Archive contents"));
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QWidget::customContextMenuRequested,
            this, &InstallModDialog::showTreeContextMenu);
    fillTree(entries);
    setRootPath(QString());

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
    layout->addWidget(m_rootLabel);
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

QString InstallModDialog::rootPath() const
{
    return m_rootPath;
}

QSet<QString> InstallModDialog::ignoredPaths() const
{
    return m_ignoredPaths;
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
    const QString rootPath = m_rootPath;
    const QSet<QString> ignoredPaths = m_ignoredPaths;
    m_nameEdit->setEnabled(false);
    m_installButton->setEnabled(false);
    m_progress->show();

    // Large mods take a while to extract, so keep the window responsive.
    m_thread.reset(QThread::create([this, modName, rootPath, ignoredPaths] {
        m_installed = m_store.install(
            m_archivePath, modName, rootPath, ignoredPaths, m_cancelled, &m_errorMessage);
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

    auto *rootItem = new ArchiveTreeItem(m_tree, ArchiveTreeItem::Folder);
    rootItem->setData(0, ArchiveTreeItem::PathRole, QString());
    rootItem->setData(0, ArchiveTreeItem::NameRole, QStringLiteral("/"));
    rootItem->setText(0, QStringLiteral("/"));
    rootItem->setIcon(0, folderIcon);

    for (const ArchiveEntry &entry : entries) {
        const QStringList parts = entry.path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QTreeWidgetItem *parent = rootItem;
        QString path;

        // Archives do not always list folders separately, so create any missing ones.
        for (qsizetype i = 0; i < parts.size(); ++i) {
            if (parts[i] == QLatin1String("."))
                continue;

            if (!path.isEmpty())
                path += QLatin1Char('/');
            path += parts[i];
            QTreeWidgetItem *&item = itemsByPath[path];
            if (!item) {
                const bool isFolder = entry.isFolder || i + 1 < parts.size();
                item = new ArchiveTreeItem(
                    parent, isFolder ? ArchiveTreeItem::Folder : ArchiveTreeItem::File);
                item->setData(0, ArchiveTreeItem::PathRole, path);
                item->setData(0, ArchiveTreeItem::NameRole, parts[i]);
                item->setText(0, parts[i]);
                item->setIcon(0, isFolder ? folderIcon : fileIcon);
            }
            parent = item;
        }
    }

    m_tree->sortItems(0, Qt::AscendingOrder);
    m_tree->expandToDepth(1);
}

void InstallModDialog::setRootPath(const QString &rootPath)
{
    m_rootPath = rootPath;
    if (!m_rootPath.isEmpty()) {
        m_ignoredPaths.removeIf([this](const QString &ignored) {
            return m_rootPath == ignored
                || m_rootPath.startsWith(ignored + QLatin1Char('/'));
        });
    }
    updateTreeAppearance();
}

void InstallModDialog::toggleIgnorePath(const QString &path)
{
    if (path.isEmpty())
        return;
    if (m_ignoredPaths.contains(path))
        m_ignoredPaths.remove(path);
    else
        m_ignoredPaths.insert(path);
    updateTreeAppearance();
}

void InstallModDialog::updateTreeAppearance()
{
    m_rootLabel->setText(
        m_rootPath.isEmpty() ? tr("Root: /") : tr("Root: /%1").arg(m_rootPath));

    const QFont baseFont = m_tree->font();
    QFont rootFont = baseFont;
    rootFont.setBold(true);
    QFont ignoredFont = baseFont;
    ignoredFont.setStrikeOut(true);
    const QBrush dimmedBrush = palette().brush(QPalette::Disabled, QPalette::Text);

    auto applyStyle =
        [&](auto &self, QTreeWidgetItem *item, bool insideRoot, bool parentIgnored) -> void {
        const QString itemPath = item->data(0, ArchiveTreeItem::PathRole).toString();
        const QString itemName = item->data(0, ArchiveTreeItem::NameRole).toString();
        const bool isRoot = item->type() == ArchiveTreeItem::Folder && itemPath == m_rootPath;
        const bool includedByRoot = insideRoot || isRoot;
        const bool explicitlyIgnored = !itemPath.isEmpty() && m_ignoredPaths.contains(itemPath);
        const bool ignored = parentIgnored || explicitlyIgnored;

        QString label = itemName;
        if (isRoot)
            label = tr("%1 (root)").arg(itemName);
        else if (explicitlyIgnored)
            label = tr("%1 (ignored)").arg(itemName);

        item->setText(0, label);
        if (isRoot)
            item->setFont(0, rootFont);
        else if (ignored)
            item->setFont(0, ignoredFont);
        else
            item->setFont(0, baseFont);

        const bool willSave = includedByRoot && !ignored;
        item->setData(0, Qt::ForegroundRole, willSave ? QVariant() : QVariant(dimmedBrush));

        if (isRoot)
            item->setExpanded(true);

        for (int i = 0; i < item->childCount(); ++i)
            self(self, item->child(i), includedByRoot, ignored);
    };

    if (QTreeWidgetItem *top = m_tree->topLevelItem(0))
        applyStyle(applyStyle, top, false, false);
}

void InstallModDialog::showTreeContextMenu(const QPoint &pos)
{
    if (m_thread)
        return;

    QTreeWidgetItem *item = m_tree->itemAt(pos);
    if (!item)
        return;

    const QString path = item->data(0, ArchiveTreeItem::PathRole).toString();
    const bool isFolder = item->type() == ArchiveTreeItem::Folder;

    QMenu menu(this);
    QAction *setRootAction = nullptr;
    QAction *resetRootAction = nullptr;
    QAction *toggleIgnoreAction = nullptr;

    if (isFolder) {
        if (path == m_rootPath) {
            if (m_rootPath.isEmpty()) {
                setRootAction = menu.addAction(tr("Set as root"));
                setRootAction->setEnabled(false);
            } else {
                resetRootAction = menu.addAction(tr("Reset root"));
            }
        } else {
            setRootAction = menu.addAction(tr("Set as root"));
            if (!m_rootPath.isEmpty() && !path.isEmpty())
                resetRootAction = menu.addAction(tr("Reset root"));
        }
    }

    if (!path.isEmpty() && (!isFolder || path != m_rootPath)) {
        if (!menu.isEmpty())
            menu.addSeparator();
        const bool isIgnored = m_ignoredPaths.contains(path);
        toggleIgnoreAction = menu.addAction(isIgnored ? tr("Unignore") : tr("Ignore"));
    }

    if (menu.isEmpty())
        return;

    QAction *selected = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (!selected)
        return;
    if (selected == setRootAction)
        setRootPath(path);
    else if (selected == resetRootAction)
        setRootPath(QString());
    else if (selected == toggleIgnoreAction)
        toggleIgnorePath(path);
}
