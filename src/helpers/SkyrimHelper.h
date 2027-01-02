#pragma once

#include "Helper.h"

#include <QList>
#include <QString>

class SkyrimHelper : public Helper
{
public:
    SkyrimHelper() = default;
    ~SkyrimHelper() override;

    bool onBeforePreprocess(const PreprocessContext &context, QString *errorMessage) override;
    bool onAfterPreprocess(const PreprocessContext &context, QString *errorMessage) override;

    static QString settingsFilePath(const QString &configurationPath);
    static QString loadPluginsPath(const QString &configurationPath);
    static bool savePluginsPath(const QString &configurationPath,
                                const QString &pluginsPath,
                                QString *errorMessage);

    // Updates Skyrim's Plugins.txt so plugins from active mods (with assigned paths)
    // are enabled with a leading '*' in priority order and inactive managed plugins are removed.
    static bool updatePluginsFile(const QString &pluginsPath,
                                  const QString &configurationPath,
                                  const QList<Mod> &mods,
                                  const QList<TargetPath> &paths,
                                  QString *errorMessage);
};
