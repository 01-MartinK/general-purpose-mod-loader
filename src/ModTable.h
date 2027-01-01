#pragma once

#include "ModStore.h"

#include <QList>
#include <QTreeWidget>

#include <optional>

// Lists mods in priority order, with a checkbox for marking them active.
// This is a tree widget without nesting, because it moves whole rows when
// dragging, while QTableWidget moves single cells.
class ModTable : public QTreeWidget
{
    Q_OBJECT

public:
    explicit ModTable(QWidget *parent = nullptr);

    void setMods(const QList<Mod> &mods);
    // In the order shown, with matching priorities.
    QList<Mod> mods() const;
    // Returns the mod at the given viewport position, if any.
    std::optional<Mod> modAt(const QPoint &pos) const;

signals:
    // The user reordered the mods or changed which ones are active.
    void modsChanged();

protected:
    void dropEvent(QDropEvent *event) override;

private:
    static Mod modFromItem(const QTreeWidgetItem *item, int row);
    void updatePriorities();
};
