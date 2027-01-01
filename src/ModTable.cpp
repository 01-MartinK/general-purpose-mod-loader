#include "ModTable.h"

#include <QHeaderView>
#include <QSignalBlocker>

namespace {

enum Column { NameColumn, PriorityColumn, ColumnCount };

constexpr int pathRole = Qt::UserRole;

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
    setHeaderLabels({tr("Name"), tr("Priority")});
    headerItem()->setTextAlignment(PriorityColumn, Qt::AlignCenter);
    header()->setStretchLastSection(false);
    header()->setSectionsMovable(false);
    header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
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
        item->setText(PriorityColumn, QString::number(mod.priority));
        item->setTextAlignment(PriorityColumn, Qt::AlignCenter);
        // Mods can be dropped between other mods, but not onto them.
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
    }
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
    emit modsChanged();
}

Mod ModTable::modFromItem(const QTreeWidgetItem *item, int row)
{
    return {.name = item->text(NameColumn),
            .path = item->data(NameColumn, pathRole).toString(),
            .priority = row + 1,
            .active = item->checkState(NameColumn) == Qt::Checked};
}

void ModTable::updatePriorities()
{
    const QSignalBlocker blocker(this);
    for (int row = 0; row < topLevelItemCount(); ++row)
        topLevelItem(row)->setText(PriorityColumn, QString::number(row + 1));
}
