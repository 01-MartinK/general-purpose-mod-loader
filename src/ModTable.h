#pragma once

#include "ModStore.h"
#include "PathStore.h"

#include <QList>
#include <QTreeWidget>

#include <optional>

class QComboBox;

// Lists mods in priority order, with a checkbox for marking them active
// and a dropdown for choosing a target path.
// This is a tree widget without nesting, because it moves whole rows when
// dragging, while QTableWidget moves single cells.
class ModTable : public QTreeWidget
{
    Q_OBJECT

public:
    explicit ModTable(QWidget *parent = nullptr);

    void setPaths(const QList<TargetPath> &paths);
    void setMods(const QList<Mod> &mods);
    // In the order shown, with matching priorities.
    QList<Mod> mods() const;
    // Returns the mod at the given viewport position, if any.
    std::optional<Mod> modAt(const QPoint &pos) const;

signals:
    // The user reordered the mods, changed which ones are active, or changed a mod's path.
    void modsChanged();

protected:
    void dropEvent(QDropEvent *event) override;

private:
    static Mod modFromItem(const QTreeWidgetItem *item, int row);
    void attachPathCombo(QTreeWidgetItem *item);
    void populatePathCombo(QComboBox *combo, const QString &selectedPath) const;
    void ensurePathCombos();
    QString pathToolTip(const QString &pathName) const;
    void updatePriorities();

    QList<TargetPath> m_paths;
};
