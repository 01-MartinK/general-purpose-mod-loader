#pragma once

#include "ModStore.h"

#include <QList>
#include <QTreeWidget>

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

signals:
    // The user reordered the mods or changed which ones are active.
    void modsChanged();

protected:
    void dropEvent(QDropEvent *event) override;

private:
    void updatePriorities();
};
