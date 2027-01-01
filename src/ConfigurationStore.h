#pragma once

#include "Configuration.h"

#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QStringList>

// Stores each configuration in <root>/<value>/configuration.txt
// and the recently opened values in <root>/recent.txt.
class ConfigurationStore
{
    Q_DECLARE_TR_FUNCTIONS(ConfigurationStore)

public:
    explicit ConfigurationStore(const QString &rootPath);

    QList<Configuration> loadAll() const;
    bool exists(const QString &value) const;
    QString folderPath(const Configuration &configuration) const;

    // Returns false and sets errorMessage if the configuration was not created.
    bool create(const Configuration &configuration, QString *errorMessage) const;

    // Recently opened configurations, latest first. Deleted ones are left out.
    QList<Configuration> loadRecent() const;
    void markRecent(const Configuration &configuration) const;

private:
    QString recentFilePath() const;
    QStringList readRecentValues() const;

    QString m_rootPath;
};
