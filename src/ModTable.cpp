#include "ModTable.h"

#include <QComboBox>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QWheelEvent>

namespace {

enum Column { NameColumn, PathColumn, PriorityColumn, ColumnCount };

constexpr int pathRole = Qt::UserRole;
constexpr int targetPathRole = Qt::UserRole + 1;

// Ignores mouse wheel events unless focused so scrolling the mod list
// does not accidentally change a mod's selected path.
class PathComboBox : public QComboBox
{
public:
    explicit PathComboBox(QWidget *parent = nullptr)
        : QComboBox(parent)
    {
        setFocusPolicy(Qt::StrongFocus);
        setSizeAdjustPolicy(QComboBox::AdjustToContents);
        setMaximumWidth(250);
    }

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        if (hasFocus())
            QComboBox::wheelEvent(event);
        else
            event->ignore();
    }
};

} // namespace

ModTable::ModTable(QWidget *parent)
    : QTreeWidget(parent)
{
    // The native macOS header has a fixed height and would clip larger text.
    // Setting the size explicitly stops the header from inheriting the larger one.
    QFont headerFont = font();
    headerFont.setPointSizeF(headerFont.pointSizeF());
    header()->setFont(headerFont);

    QFont modFont = font();
    modFont.setPointSizeF(modFont.pointSizeF() * 1.25);
    setFont(modFont);

    setColumnCount(ColumnCount);
    setHeaderLabels({tr("Name"), tr("Path"), tr("Priority")});
    headerItem()->setTextAlignment(PriorityColumn, Qt::AlignCenter);
    header()->setStretchLastSection(false);
    header()->setSectionsMovable(false);
    header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    header()->setSectionResizeMode(PathColumn, QHeaderView::ResizeToContents);
    header()->setSectionResizeMode(PriorityColumn, QHeaderView::ResizeToContents);

    setRootIsDecorated(false);
    setUniformRowHeights(true);
    setAlternatingRowColors(true);
    setDragDropMode(QAbstractItemView::InternalMove);

    connect(this, &QTreeWidget::itemChanged, this, [this] {
        updatePriorities();
        emit modsChanged();
    });
}

void ModTable::setPaths(const QList<TargetPath> &paths)
{
    m_paths = paths;
    const QSignalBlocker blocker(this);
    for (int row = 0; row < topLevelItemCount(); ++row) {
        QTreeWidgetItem *item = topLevelItem(row);
        auto *combo = qobject_cast<QComboBox *>(itemWidget(item, PathColumn));
        if (!combo) {
            attachPathCombo(item);
        } else {
            populatePathCombo(combo, item->data(PathColumn, targetPathRole).toString());
            item->setSizeHint(PathColumn, combo->sizeHint());
        }
    }
    resizeColumnToContents(PathColumn);
}

void ModTable::setMods(const QList<Mod> &mods)
{
    // Filling the table is not a change made by the user.
    const QSignalBlocker blocker(this);
    clear();
    for (const Mod &mod : mods) {
        auto *item = new QTreeWidgetItem(this);
        item->setText(NameColumn, mod.name);
        item->setToolTip(NameColumn, mod.name.toHtmlEscaped());
        item->setData(NameColumn, pathRole, mod.path);
        item->setCheckState(NameColumn, mod.active ? Qt::Checked : Qt::Unchecked);
        item->setData(PathColumn, targetPathRole, mod.targetPath);
        item->setText(PriorityColumn, QString::number(mod.priority));
        item->setTextAlignment(PriorityColumn, Qt::AlignCenter);
        // Mods can be dropped between other mods, but not onto them.
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
        attachPathCombo(item);
    }
    resizeColumnToContents(PathColumn);
}

QList<Mod> ModTable::mods() const
{
    QList<Mod> mods;
    for (int row = 0; row < topLevelItemCount(); ++row)
        mods.append(modFromItem(topLevelItem(row), row));
    return mods;
}

std::optional<Mod> ModTable::modAt(const QPoint &pos) const
{
    QTreeWidgetItem *item = itemAt(pos);
    if (!item)
        return std::nullopt;
    return modFromItem(item, indexOfTopLevelItem(item));
}

void ModTable::dropEvent(QDropEvent *event)
{
    QTreeWidget::dropEvent(event);
    updatePriorities();
    ensurePathCombos();
    emit modsChanged();
}

Mod ModTable::modFromItem(const QTreeWidgetItem *item, int row)
{
    return {.name = item->text(NameColumn),
            .path = item->data(NameColumn, pathRole).toString(),
            .priority = row + 1,
            .active = item->checkState(NameColumn) == Qt::Checked,
            .targetPath = item->data(PathColumn, targetPathRole).toString()};
}

void ModTable::attachPathCombo(QTreeWidgetItem *item)
{
    auto *combo = new PathComboBox(viewport());
    populatePathCombo(combo, item->data(PathColumn, targetPathRole).toString());
    combo->setAccessibleName(tr("Path for %1").arg(item->text(NameColumn)));

    connect(combo, &QComboBox::currentIndexChanged, this, [this, item, combo](int index) {
        const QString selected = combo->itemData(index).toString();
        combo->setToolTip(pathToolTip(selected));
        {
            const QSignalBlocker blocker(this);
            item->setData(PathColumn, targetPathRole, selected);
        }
        emit modsChanged();
    });

    setItemWidget(item, PathColumn, combo);
    item->setSizeHint(PathColumn, combo->sizeHint());
}

void ModTable::populatePathCombo(QComboBox *combo, const QString &selectedPath) const
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(QString(), QString());

    int selectedIndex = 0;
    for (const TargetPath &entry : m_paths) {
        const int index = combo->count();
        combo->addItem(entry.name, entry.name);
        combo->setItemData(index, entry.path, Qt::ToolTipRole);
        if (!selectedPath.isEmpty() && entry.name == selectedPath)
            selectedIndex = index;
    }

    if (!selectedPath.isEmpty() && selectedIndex == 0) {
        selectedIndex = combo->count();
        combo->addItem(selectedPath, selectedPath);
    }

    combo->setCurrentIndex(selectedIndex);
    combo->setToolTip(pathToolTip(selectedPath));
}

void ModTable::ensurePathCombos()
{
    const QSignalBlocker blocker(this);
    for (int row = 0; row < topLevelItemCount(); ++row) {
        QTreeWidgetItem *item = topLevelItem(row);
        if (!itemWidget(item, PathColumn))
            attachPathCombo(item);
    }
}

QString ModTable::pathToolTip(const QString &pathName) const
{
    for (const TargetPath &entry : m_paths) {
        if (entry.name == pathName)
            return entry.path;
    }
    return {};
}

void ModTable::updatePriorities()
{
    const QSignalBlocker blocker(this);
    for (int row = 0; row < topLevelItemCount(); ++row)
        topLevelItem(row)->setText(PriorityColumn, QString::number(row + 1));
}
