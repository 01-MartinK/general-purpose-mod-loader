#include "Fomod.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QVersionNumber>
#include <QXmlStreamReader>

#include <algorithm>
#include <utility>

namespace {

QString translate(const char *text)
{
    return QCoreApplication::translate("Fomod", text);
}

QString normalizeSlashes(QString path)
{
    return path.replace(QLatin1Char('\\'), QLatin1Char('/'));
}

// Normalizes an archive or FOMOD relative path by unifying slashes and removing
// "." and empty segments. Rejects ".." segments.
std::optional<QString> cleanRelativePath(const QString &path, bool allowEmpty)
{
    const QString normalized = normalizeSlashes(path);
    const QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList cleaned;
    cleaned.reserve(parts.size());
    for (const QString &part : parts) {
        if (part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return std::nullopt;
#ifdef Q_OS_WIN
        if (part.contains(QLatin1Char(':')))
            return std::nullopt;
#endif
        cleaned.append(part);
    }
    if (cleaned.isEmpty() && !allowEmpty)
        return std::nullopt;
    return cleaned.join(QLatin1Char('/'));
}

QString joinPath(const QString &prefix, const QString &suffix)
{
    if (prefix.isEmpty())
        return suffix;
    if (suffix.isEmpty())
        return prefix;
    return prefix + QLatin1Char('/') + suffix;
}

FomodOrder parseOrder(QStringView value)
{
    if (value.compare(QLatin1String("Explicit"), Qt::CaseInsensitive) == 0)
        return FomodOrder::Explicit;
    if (value.compare(QLatin1String("Descending"), Qt::CaseInsensitive) == 0)
        return FomodOrder::Descending;
    return FomodOrder::Ascending;
}

FomodGroupType parseGroupType(QStringView value)
{
    if (value.compare(QLatin1String("SelectExactlyOne"), Qt::CaseInsensitive) == 0)
        return FomodGroupType::SelectExactlyOne;
    if (value.compare(QLatin1String("SelectAtMostOne"), Qt::CaseInsensitive) == 0)
        return FomodGroupType::SelectAtMostOne;
    if (value.compare(QLatin1String("SelectAtLeastOne"), Qt::CaseInsensitive) == 0)
        return FomodGroupType::SelectAtLeastOne;
    if (value.compare(QLatin1String("SelectAll"), Qt::CaseInsensitive) == 0)
        return FomodGroupType::SelectAll;
    return FomodGroupType::SelectAny;
}

FomodPluginType parsePluginType(QStringView value)
{
    if (value.compare(QLatin1String("Required"), Qt::CaseInsensitive) == 0)
        return FomodPluginType::Required;
    if (value.compare(QLatin1String("Recommended"), Qt::CaseInsensitive) == 0)
        return FomodPluginType::Recommended;
    if (value.compare(QLatin1String("NotUsable"), Qt::CaseInsensitive) == 0)
        return FomodPluginType::NotUsable;
    if (value.compare(QLatin1String("CouldBeUsable"), Qt::CaseInsensitive) == 0)
        return FomodPluginType::CouldBeUsable;
    return FomodPluginType::Optional;
}

FomodDependencyOperator parseOperator(QStringView value)
{
    if (value.compare(QLatin1String("Or"), Qt::CaseInsensitive) == 0)
        return FomodDependencyOperator::Or;
    return FomodDependencyOperator::And;
}

FomodFileState parseFileState(QStringView value)
{
    if (value.compare(QLatin1String("Active"), Qt::CaseInsensitive) == 0)
        return FomodFileState::Active;
    if (value.compare(QLatin1String("Inactive"), Qt::CaseInsensitive) == 0)
        return FomodFileState::Inactive;
    return FomodFileState::Missing;
}

bool parseBoolAttr(QStringView value)
{
    return value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0
        || value == QLatin1String("1");
}

template <typename T>
void applyOrder(QList<T> &items, FomodOrder order)
{
    if (order == FomodOrder::Explicit)
        return;
    std::stable_sort(items.begin(), items.end(), [order](const T &a, const T &b) {
        const int cmp = a.name.compare(b.name, Qt::CaseInsensitive);
        return order == FomodOrder::Ascending ? cmp < 0 : cmp > 0;
    });
}

FomodDependency parseDependency(QXmlStreamReader &xml)
{
    FomodDependency dep;
    const QXmlStreamAttributes attrs = xml.attributes();
    if (attrs.hasAttribute(QLatin1String("operator")))
        dep.op = parseOperator(attrs.value(QLatin1String("operator")));

    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("fileDependency")) {
            const QXmlStreamAttributes childAttrs = xml.attributes();
            dep.fileDependencies.append(
                {childAttrs.value(QLatin1String("file")).toString(),
                 parseFileState(childAttrs.value(QLatin1String("state")))});
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("flagDependency")) {
            const QXmlStreamAttributes childAttrs = xml.attributes();
            dep.flagDependencies.append(
                {childAttrs.value(QLatin1String("flag")).toString(),
                 childAttrs.value(QLatin1String("value")).toString()});
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("gameDependency")) {
            dep.gameDependencies.append(
                xml.attributes().value(QLatin1String("version")).toString());
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("fommDependency")) {
            dep.fommDependencies.append(
                xml.attributes().value(QLatin1String("version")).toString());
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("foseDependency")) {
            dep.foseDependencies.append(
                xml.attributes().value(QLatin1String("version")).toString());
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("dependencies")) {
            dep.nested.append(parseDependency(xml));
        } else {
            xml.skipCurrentElement();
        }
    }
    return dep;
}

QList<FomodFileItem> parseFileList(QXmlStreamReader &xml)
{
    QList<FomodFileItem> items;
    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("file") || tag == QLatin1String("folder")) {
            const QXmlStreamAttributes attrs = xml.attributes();
            FomodFileItem item;
            item.source = attrs.value(QLatin1String("source")).toString();
            item.hasDestination = attrs.hasAttribute(QLatin1String("destination"));
            if (item.hasDestination)
                item.destination = attrs.value(QLatin1String("destination")).toString();
            item.isFolder = (tag == QLatin1String("folder"));
            item.alwaysInstall = parseBoolAttr(attrs.value(QLatin1String("alwaysInstall")));
            item.installIfUsable = parseBoolAttr(attrs.value(QLatin1String("installIfUsable")));
            item.priority = attrs.value(QLatin1String("priority")).toInt();
            items.append(std::move(item));
            xml.skipCurrentElement();
        } else {
            xml.skipCurrentElement();
        }
    }
    return items;
}

QList<FomodFlagSetter> parseConditionFlags(QXmlStreamReader &xml)
{
    QList<FomodFlagSetter> setters;
    while (xml.readNextStartElement()) {
        if (xml.name() == QLatin1String("flag")) {
            const QString name = xml.attributes().value(QLatin1String("name")).toString();
            const QString value = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            setters.append({name, value});
        } else {
            xml.skipCurrentElement();
        }
    }
    return setters;
}

FomodTypeDescriptor parseTypeDescriptor(QXmlStreamReader &xml)
{
    FomodTypeDescriptor descriptor;
    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("type")) {
            descriptor.defaultType = parsePluginType(xml.attributes().value(QLatin1String("name")));
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("dependencyType")) {
            while (xml.readNextStartElement()) {
                const QStringView inner = xml.name();
                if (inner == QLatin1String("defaultType")) {
                    descriptor.defaultType =
                        parsePluginType(xml.attributes().value(QLatin1String("name")));
                    xml.skipCurrentElement();
                } else if (inner == QLatin1String("patterns")) {
                    while (xml.readNextStartElement()) {
                        if (xml.name() == QLatin1String("pattern")) {
                            FomodTypePattern pattern;
                            while (xml.readNextStartElement()) {
                                if (xml.name() == QLatin1String("dependencies")) {
                                    pattern.dependencies = parseDependency(xml);
                                } else if (xml.name() == QLatin1String("type")) {
                                    pattern.type = parsePluginType(
                                        xml.attributes().value(QLatin1String("name")));
                                    xml.skipCurrentElement();
                                } else {
                                    xml.skipCurrentElement();
                                }
                            }
                            descriptor.patterns.append(std::move(pattern));
                        } else {
                            xml.skipCurrentElement();
                        }
                    }
                } else {
                    xml.skipCurrentElement();
                }
            }
        } else {
            xml.skipCurrentElement();
        }
    }
    return descriptor;
}

FomodPlugin parsePlugin(QXmlStreamReader &xml)
{
    FomodPlugin plugin;
    plugin.name = xml.attributes().value(QLatin1String("name")).toString();

    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("description")) {
            plugin.description = xml.readElementText(QXmlStreamReader::IncludeChildElements);
        } else if (tag == QLatin1String("image")) {
            plugin.imagePath = xml.attributes().value(QLatin1String("path")).toString();
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("files")) {
            plugin.files = parseFileList(xml);
        } else if (tag == QLatin1String("conditionFlags")) {
            plugin.conditionFlags = parseConditionFlags(xml);
        } else if (tag == QLatin1String("typeDescriptor")) {
            plugin.typeDescriptor = parseTypeDescriptor(xml);
        } else {
            xml.skipCurrentElement();
        }
    }
    return plugin;
}

FomodGroup parseGroup(QXmlStreamReader &xml)
{
    FomodGroup group;
    const QXmlStreamAttributes attrs = xml.attributes();
    group.name = attrs.value(QLatin1String("name")).toString();
    group.type = parseGroupType(attrs.value(QLatin1String("type")));

    while (xml.readNextStartElement()) {
        if (xml.name() == QLatin1String("plugins")) {
            if (xml.attributes().hasAttribute(QLatin1String("order")))
                group.pluginsOrder = parseOrder(xml.attributes().value(QLatin1String("order")));
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("plugin"))
                    group.plugins.append(parsePlugin(xml));
                else
                    xml.skipCurrentElement();
            }
        } else {
            xml.skipCurrentElement();
        }
    }
    applyOrder(group.plugins, group.pluginsOrder);
    return group;
}

FomodStep parseStep(QXmlStreamReader &xml)
{
    FomodStep step;
    step.name = xml.attributes().value(QLatin1String("name")).toString();

    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("visible")) {
            step.visible = parseDependency(xml);
        } else if (tag == QLatin1String("optionalFileGroups")) {
            if (xml.attributes().hasAttribute(QLatin1String("order")))
                step.groupsOrder = parseOrder(xml.attributes().value(QLatin1String("order")));
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("group"))
                    step.groups.append(parseGroup(xml));
                else
                    xml.skipCurrentElement();
            }
        } else {
            xml.skipCurrentElement();
        }
    }
    applyOrder(step.groups, step.groupsOrder);
    return step;
}

QList<FomodConditionalPattern> parseConditionalFileInstalls(QXmlStreamReader &xml)
{
    QList<FomodConditionalPattern> patterns;
    while (xml.readNextStartElement()) {
        if (xml.name() == QLatin1String("patterns")) {
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("pattern")) {
                    FomodConditionalPattern pattern;
                    while (xml.readNextStartElement()) {
                        if (xml.name() == QLatin1String("dependencies"))
                            pattern.dependencies = parseDependency(xml);
                        else if (xml.name() == QLatin1String("files"))
                            pattern.files = parseFileList(xml);
                        else
                            xml.skipCurrentElement();
                    }
                    patterns.append(std::move(pattern));
                } else {
                    xml.skipCurrentElement();
                }
            }
        } else {
            xml.skipCurrentElement();
        }
    }
    return patterns;
}

FomodFileState resolveFileState(const QString &file, const FomodEnvironment &env)
{
    const auto cleaned = cleanRelativePath(file, false);
    if (!cleaned)
        return FomodFileState::Missing;

    const QString key = cleaned->toLower();
    if (const auto it = env.fileStates.constFind(key); it != env.fileStates.cend())
        return it.value();

    if (env.gamePath.isEmpty())
        return FomodFileState::Missing;

    const QDir gameDir(env.gamePath);
    if (QFileInfo::exists(gameDir.filePath(*cleaned)))
        return FomodFileState::Active;
    return FomodFileState::Missing;
}

bool matchesVersion(const QString &currentVersion, const QString &requiredVersion)
{
    if (currentVersion.isEmpty() || requiredVersion.isEmpty())
        return false;
    const QVersionNumber current = QVersionNumber::fromString(currentVersion);
    const QVersionNumber required = QVersionNumber::fromString(requiredVersion);
    if (current.isNull() || required.isNull())
        return false;
    return current >= required;
}

bool isUnderFomodMetadata(const QString &relativeToRoot)
{
    const QString lower = relativeToRoot.toLower();
    return lower == QLatin1String("fomod") || lower.startsWith(QLatin1String("fomod/"));
}

struct PlannedFile
{
    QString archiveEntryPath;
    QString destinationPath;
    int priority = 0;
};

} // namespace

bool FomodDependency::isEmpty() const
{
    return fileDependencies.isEmpty()
        && flagDependencies.isEmpty()
        && gameDependencies.isEmpty()
        && fommDependencies.isEmpty()
        && foseDependencies.isEmpty()
        && nested.isEmpty();
}

std::optional<FomodArchiveFiles> findFomodFiles(const QList<ArchiveEntry> &entries)
{
    QString bestModuleConfig;
    QString bestPrefix;
    int bestDepth = -1;

    for (const ArchiveEntry &entry : entries) {
        if (entry.isFolder)
            continue;
        const auto cleaned = cleanRelativePath(entry.path, false);
        if (!cleaned)
            continue;

        const QStringList parts = cleaned->split(QLatin1Char('/'));
        if (parts.size() < 2)
            continue;
        if (parts[parts.size() - 2].compare(QLatin1String("fomod"), Qt::CaseInsensitive) != 0
            || parts[parts.size() - 1].compare(QLatin1String("ModuleConfig.xml"), Qt::CaseInsensitive) != 0) {
            continue;
        }

        const int depth = static_cast<int>(parts.size()) - 2;
        if (bestDepth < 0 || depth < bestDepth) {
            bestDepth = depth;
            bestModuleConfig = entry.path;
            bestPrefix = parts.mid(0, depth).join(QLatin1Char('/'));
        }
    }

    if (bestDepth < 0)
        return std::nullopt;

    FomodArchiveFiles result;
    result.rootPrefix = bestPrefix;
    result.moduleConfigPath = bestModuleConfig;

    const QString targetInfo = joinPath(bestPrefix, QStringLiteral("fomod/info.xml"));
    for (const ArchiveEntry &entry : entries) {
        if (entry.isFolder)
            continue;
        const auto cleaned = cleanRelativePath(entry.path, false);
        if (cleaned && cleaned->compare(targetInfo, Qt::CaseInsensitive) == 0) {
            result.infoPath = entry.path;
            break;
        }
    }

    return result;
}

std::optional<FomodInfo> parseFomodInfo(const QByteArray &xmlData, QString *errorMessage)
{
    QXmlStreamReader xml(xmlData);
    if (!xml.readNextStartElement()) {
        if (errorMessage) {
            *errorMessage = xml.hasError()
                ? xml.errorString()
                : translate("info.xml is empty.");
        }
        return std::nullopt;
    }

    FomodInfo info;
    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag.compare(QLatin1String("Name"), Qt::CaseInsensitive) == 0) {
            info.name = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag.compare(QLatin1String("Author"), Qt::CaseInsensitive) == 0) {
            info.author = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag.compare(QLatin1String("Version"), Qt::CaseInsensitive) == 0) {
            info.version = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag.compare(QLatin1String("Website"), Qt::CaseInsensitive) == 0) {
            info.website = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag.compare(QLatin1String("Description"), Qt::CaseInsensitive) == 0) {
            info.description = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else {
            xml.skipCurrentElement();
        }
    }

    if (xml.hasError()) {
        if (errorMessage)
            *errorMessage = xml.errorString();
        return std::nullopt;
    }
    return info;
}

std::optional<FomodConfig> parseFomodConfig(const QByteArray &xmlData, QString *errorMessage)
{
    QXmlStreamReader xml(xmlData);
    if (!xml.readNextStartElement()) {
        if (errorMessage) {
            *errorMessage = xml.hasError()
                ? xml.errorString()
                : translate("ModuleConfig.xml is empty.");
        }
        return std::nullopt;
    }

    if (xml.name().compare(QLatin1String("config"), Qt::CaseInsensitive) != 0) {
        if (errorMessage) {
            *errorMessage = translate("ModuleConfig.xml does not start with a <config> element.");
        }
        return std::nullopt;
    }

    FomodConfig config;
    while (xml.readNextStartElement()) {
        const QStringView tag = xml.name();
        if (tag == QLatin1String("moduleName")) {
            config.moduleName = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        } else if (tag == QLatin1String("moduleImage")) {
            config.moduleImagePath = xml.attributes().value(QLatin1String("path")).toString();
            xml.skipCurrentElement();
        } else if (tag == QLatin1String("moduleDependencies")) {
            config.moduleDependencies = parseDependency(xml);
        } else if (tag == QLatin1String("requiredInstallFiles")) {
            config.requiredInstallFiles = parseFileList(xml);
        } else if (tag == QLatin1String("installSteps")) {
            if (xml.attributes().hasAttribute(QLatin1String("order")))
                config.stepsOrder = parseOrder(xml.attributes().value(QLatin1String("order")));
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("installStep"))
                    config.installSteps.append(parseStep(xml));
                else
                    xml.skipCurrentElement();
            }
        } else if (tag == QLatin1String("conditionalFileInstalls")) {
            config.conditionalFileInstalls = parseConditionalFileInstalls(xml);
        } else {
            xml.skipCurrentElement();
        }
    }

    if (xml.hasError()) {
        if (errorMessage) {
            *errorMessage = translate("Could not parse ModuleConfig.xml (line %1): %2")
                                .arg(xml.lineNumber())
                                .arg(xml.errorString());
        }
        return std::nullopt;
    }

    applyOrder(config.installSteps, config.stepsOrder);
    return config;
}

bool evaluateFomodDependency(const FomodDependency &dependency, const FomodEnvironment &env)
{
    if (dependency.isEmpty())
        return true;

    const bool isAnd = (dependency.op == FomodDependencyOperator::And);
    auto combine = [&](bool value, bool &shortCircuit) {
        if (isAnd && !value) {
            shortCircuit = true;
            return false;
        }
        if (!isAnd && value) {
            shortCircuit = true;
            return true;
        }
        return value;
    };

    bool shortCircuit = false;
    for (const FomodFileDependency &fileDep : dependency.fileDependencies) {
        const bool ok = resolveFileState(fileDep.file, env) == fileDep.state;
        const bool res = combine(ok, shortCircuit);
        if (shortCircuit)
            return res;
    }
    for (const FomodFlagDependency &flagDep : dependency.flagDependencies) {
        const QString current = env.flags.value(flagDep.flag);
        const bool ok = (current == flagDep.value);
        const bool res = combine(ok, shortCircuit);
        if (shortCircuit)
            return res;
    }
    for (const QString &version : dependency.gameDependencies) {
        const bool ok = matchesVersion(env.gameVersion, version);
        const bool res = combine(ok, shortCircuit);
        if (shortCircuit)
            return res;
    }
    for (const QString &version : dependency.fommDependencies) {
        Q_UNUSED(version);
        const bool res = combine(false, shortCircuit);
        if (shortCircuit)
            return res;
    }
    for (const QString &version : dependency.foseDependencies) {
        Q_UNUSED(version);
        const bool res = combine(false, shortCircuit);
        if (shortCircuit)
            return res;
    }
    for (const FomodDependency &child : dependency.nested) {
        const bool ok = evaluateFomodDependency(child, env);
        const bool res = combine(ok, shortCircuit);
        if (shortCircuit)
            return res;
    }

    return isAnd;
}

bool isFomodStepVisible(const FomodStep &step, const FomodEnvironment &env)
{
    if (!step.visible)
        return true;
    return evaluateFomodDependency(*step.visible, env);
}

FomodPluginType resolveFomodPluginType(const FomodTypeDescriptor &descriptor,
                                       const FomodEnvironment &env)
{
    for (const FomodTypePattern &pattern : descriptor.patterns) {
        if (evaluateFomodDependency(pattern.dependencies, env))
            return pattern.type;
    }
    return descriptor.defaultType;
}

FomodEnvironment evaluateFomodEnvironment(const FomodConfig &config,
                                          const FomodSelections &selections,
                                          const FomodEnvironment &baseEnv,
                                          qsizetype upToStepIndex)
{
    FomodEnvironment env = baseEnv;
    const qsizetype limit = std::min(upToStepIndex, config.installSteps.size());

    for (qsizetype s = 0; s < limit; ++s) {
        const FomodStep &step = config.installSteps[s];
        if (!isFomodStepVisible(step, env))
            continue;
        if (s >= selections.size())
            continue;

        const FomodEnvironment stepEnv = env;
        const QList<QSet<int>> &stepSel = selections[s];
        for (qsizetype g = 0; g < step.groups.size() && g < stepSel.size(); ++g) {
            const FomodGroup &group = step.groups[g];
            const QSet<int> &selectedPlugins = stepSel[g];

            for (qsizetype p = 0; p < group.plugins.size(); ++p) {
                if (!selectedPlugins.contains(static_cast<int>(p)))
                    continue;
                const FomodPlugin &plugin = group.plugins[p];
                if (resolveFomodPluginType(plugin.typeDescriptor, stepEnv) == FomodPluginType::NotUsable)
                    continue;
                for (const FomodFlagSetter &setter : plugin.conditionFlags)
                    env.flags.insert(setter.name, setter.value);
            }
        }
    }

    return env;
}

std::optional<QString> resolveFomodArchivePath(const QList<ArchiveEntry> &entries,
                                               const QString &rootPrefix,
                                               const QString &fomodRelativePath)
{
    const auto cleanedRel = cleanRelativePath(fomodRelativePath, false);
    if (!cleanedRel)
        return std::nullopt;

    const QString target = joinPath(rootPrefix, *cleanedRel);
    for (const ArchiveEntry &entry : entries) {
        if (entry.isFolder)
            continue;
        const auto cleanedEntry = cleanRelativePath(entry.path, false);
        if (cleanedEntry && cleanedEntry->compare(target, Qt::CaseInsensitive) == 0)
            return entry.path;
    }
    return std::nullopt;
}

QSet<QString> collectFomodImageEntryPaths(const FomodConfig &config,
                                          const QList<ArchiveEntry> &entries,
                                          const QString &rootPrefix)
{
    QSet<QString> paths;
    auto addImage = [&](const QString &imagePath) {
        if (imagePath.trimmed().isEmpty())
            return;
        if (const auto resolved = resolveFomodArchivePath(entries, rootPrefix, imagePath))
            paths.insert(*resolved);
    };

    addImage(config.moduleImagePath);
    for (const FomodStep &step : config.installSteps) {
        for (const FomodGroup &group : step.groups) {
            for (const FomodPlugin &plugin : group.plugins)
                addImage(plugin.imagePath);
        }
    }
    return paths;
}

std::optional<FomodInstallPlan> buildFomodInstallPlan(const FomodConfig &config,
                                                      const QList<ArchiveEntry> &entries,
                                                      const QString &rootPrefix,
                                                      const FomodSelections &selections,
                                                      const FomodEnvironment &baseEnv,
                                                      QString *errorMessage)
{
    // Collect all active file items in FOMOD evaluation order:
    // 1. requiredInstallFiles
    // 2. visible steps -> groups -> plugins (selected, or alwaysInstall / installIfUsable)
    // 3. conditionalFileInstalls (all matching patterns)
    QList<FomodFileItem> activeItems = config.requiredInstallFiles;

    FomodEnvironment env = baseEnv;
    for (qsizetype s = 0; s < config.installSteps.size(); ++s) {
        const FomodStep &step = config.installSteps[s];
        if (!isFomodStepVisible(step, env))
            continue;

        const FomodEnvironment stepEnv = env;
        for (qsizetype g = 0; g < step.groups.size(); ++g) {
            const FomodGroup &group = step.groups[g];
            const QSet<int> selectedPlugins =
                (s < selections.size() && g < selections[s].size())
                    ? selections[s][g]
                    : QSet<int>{};

            for (qsizetype p = 0; p < group.plugins.size(); ++p) {
                const FomodPlugin &plugin = group.plugins[p];
                const FomodPluginType type = resolveFomodPluginType(plugin.typeDescriptor, stepEnv);
                const bool usable = (type != FomodPluginType::NotUsable);
                const bool selected = usable && selectedPlugins.contains(static_cast<int>(p));

                if (selected) {
                    for (const FomodFileItem &item : plugin.files)
                        activeItems.append(item);
                    for (const FomodFlagSetter &setter : plugin.conditionFlags)
                        env.flags.insert(setter.name, setter.value);
                } else {
                    for (const FomodFileItem &item : plugin.files) {
                        if (item.alwaysInstall || (item.installIfUsable && usable))
                            activeItems.append(item);
                    }
                }
            }
        }
    }

    for (const FomodConditionalPattern &pattern : config.conditionalFileInstalls) {
        if (evaluateFomodDependency(pattern.dependencies, env)) {
            for (const FomodFileItem &item : pattern.files)
                activeItems.append(item);
        }
    }

    // Pre-clean archive entries once for fast case-insensitive matching.
    struct CleanedEntry
    {
        QString rawPath;
        QString cleanedPath;
        QString lowerPath;
        bool isFolder = false;
    };

    QList<CleanedEntry> cleanedEntries;
    cleanedEntries.reserve(entries.size());
    for (const ArchiveEntry &entry : entries) {
        const auto cleaned = cleanRelativePath(entry.path, false);
        if (!cleaned)
            continue;
        cleanedEntries.append({entry.path, *cleaned, cleaned->toLower(), entry.isFolder});
    }

    const QString cleanedRoot = cleanRelativePath(rootPrefix, true).value_or(QString());

    // Lowercased destination path -> winning file mapping.
    QHash<QString, PlannedFile> plannedByDestLower;
    QHash<QString, QString> foldersByLower;

    auto recordFile = [&](const QString &archiveEntryPath,
                          const QString &destPath,
                          int priority) -> bool {
        const auto safeDest = cleanRelativePath(destPath, false);
        if (!safeDest) {
            if (errorMessage) {
                *errorMessage = translate("The FOMOD installer contains an unsafe destination path: %1")
                                    .arg(destPath);
            }
            return false;
        }
        const QString key = safeDest->toLower();
        const auto it = plannedByDestLower.find(key);
        if (it == plannedByDestLower.end() || priority >= it->priority)
            plannedByDestLower.insert(key, {archiveEntryPath, *safeDest, priority});
        return true;
    };

    auto recordFolder = [&](const QString &destFolder) -> bool {
        const auto safeDest = cleanRelativePath(destFolder, true);
        if (!safeDest) {
            if (errorMessage) {
                *errorMessage = translate("The FOMOD installer contains an unsafe destination path: %1")
                                    .arg(destFolder);
            }
            return false;
        }
        if (!safeDest->isEmpty()) {
            const QString key = safeDest->toLower();
            if (!foldersByLower.contains(key))
                foldersByLower.insert(key, *safeDest);
        }
        return true;
    };

    for (const FomodFileItem &item : activeItems) {
        const auto cleanedSource = cleanRelativePath(item.source, item.isFolder);
        if (!cleanedSource) {
            if (errorMessage) {
                *errorMessage = translate("The FOMOD installer contains an unsafe source path: %1")
                                    .arg(item.source);
            }
            return std::nullopt;
        }

        const QString fullSource = joinPath(cleanedRoot, *cleanedSource);
        const QString fullSourceLower = fullSource.toLower();

        if (item.isFolder) {
            const QString rawDest = item.hasDestination ? item.destination : item.source;
            const auto cleanedDest = cleanRelativePath(rawDest, true);
            if (!cleanedDest) {
                if (errorMessage) {
                    *errorMessage = translate("The FOMOD installer contains an unsafe destination path: %1")
                                        .arg(rawDest);
                }
                return std::nullopt;
            }

            const QString prefixWithSlash =
                fullSourceLower.isEmpty() ? QString() : fullSourceLower + QLatin1Char('/');
            const bool copyingFomodRoot = cleanedSource->isEmpty();

            for (const CleanedEntry &entry : cleanedEntries) {
                QString tail;
                if (prefixWithSlash.isEmpty()) {
                    tail = entry.cleanedPath;
                } else if (entry.lowerPath.startsWith(prefixWithSlash)) {
                    tail = entry.cleanedPath.mid(prefixWithSlash.size());
                } else {
                    continue;
                }

                if (copyingFomodRoot && isUnderFomodMetadata(tail))
                    continue;

                const QString destPath = joinPath(*cleanedDest, tail);
                if (entry.isFolder) {
                    if (!recordFolder(destPath))
                        return std::nullopt;
                } else {
                    if (!recordFile(entry.rawPath, destPath, item.priority))
                        return std::nullopt;
                }
            }
        } else {
            // Single file rule.
            QString destPath;
            if (!item.hasDestination) {
                destPath = *cleanedSource;
            } else {
                const QString normalizedDest = normalizeSlashes(item.destination);
                const auto cleanedDest = cleanRelativePath(normalizedDest, true);
                if (!cleanedDest) {
                    if (errorMessage) {
                        *errorMessage = translate("The FOMOD installer contains an unsafe destination path: %1")
                                            .arg(item.destination);
                    }
                    return std::nullopt;
                }
                const QString fileName = QFileInfo(*cleanedSource).fileName();
                if (cleanedDest->isEmpty()) {
                    destPath = fileName;
                } else if (normalizedDest.endsWith(QLatin1Char('/'))) {
                    destPath = *cleanedDest + QLatin1Char('/') + fileName;
                } else {
                    destPath = *cleanedDest;
                }
            }

            for (const CleanedEntry &entry : cleanedEntries) {
                if (entry.isFolder)
                    continue;
                if (entry.lowerPath == fullSourceLower) {
                    if (!recordFile(entry.rawPath, destPath, item.priority))
                        return std::nullopt;
                    break;
                }
            }
        }
    }

    FomodInstallPlan plan;
    for (auto it = plannedByDestLower.cbegin(); it != plannedByDestLower.cend(); ++it)
        plan.filesToExtract[it.value().archiveEntryPath].append(it.value().destinationPath);

    plan.foldersToCreate = foldersByLower.values();
    return plan;
}
