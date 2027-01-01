#pragma once

#include "ArchiveReader.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

struct FomodArchiveFiles
{
    // Prefix inside the archive where the "fomod" directory resides
    // (empty if "fomod/ModuleConfig.xml" is at the archive root).
    QString rootPrefix;
    // Exact normalized archive entry path for fomod/ModuleConfig.xml.
    QString moduleConfigPath;
    // Exact normalized archive entry path for fomod/info.xml, or empty if absent.
    QString infoPath;
};

struct FomodInfo
{
    QString name;
    QString author;
    QString version;
    QString website;
    QString description;
};

enum class FomodOrder
{
    Ascending,
    Descending,
    Explicit
};

enum class FomodGroupType
{
    SelectExactlyOne,
    SelectAtMostOne,
    SelectAtLeastOne,
    SelectAny,
    SelectAll
};

enum class FomodPluginType
{
    Required,
    Optional,
    Recommended,
    NotUsable,
    CouldBeUsable
};

enum class FomodDependencyOperator
{
    And,
    Or
};

enum class FomodFileState
{
    Active,
    Inactive,
    Missing
};

struct FomodFileDependency
{
    QString file;
    FomodFileState state = FomodFileState::Missing;
};

struct FomodFlagDependency
{
    QString flag;
    QString value;
};

struct FomodDependency
{
    FomodDependencyOperator op = FomodDependencyOperator::And;
    QList<FomodFileDependency> fileDependencies;
    QList<FomodFlagDependency> flagDependencies;
    QStringList gameDependencies;
    QStringList fommDependencies;
    QStringList foseDependencies;
    QList<FomodDependency> nested;

    bool isEmpty() const;
};

struct FomodFileItem
{
    QString source;
    QString destination;
    bool hasDestination = false;
    bool isFolder = false;
    bool alwaysInstall = false;
    bool installIfUsable = false;
    int priority = 0;
};

struct FomodFlagSetter
{
    QString name;
    QString value;
};

struct FomodTypePattern
{
    FomodDependency dependencies;
    FomodPluginType type = FomodPluginType::Optional;
};

struct FomodTypeDescriptor
{
    FomodPluginType defaultType = FomodPluginType::Optional;
    QList<FomodTypePattern> patterns;
};

struct FomodPlugin
{
    QString name;
    QString description;
    QString imagePath;
    QList<FomodFileItem> files;
    QList<FomodFlagSetter> conditionFlags;
    FomodTypeDescriptor typeDescriptor;
};

struct FomodGroup
{
    QString name;
    FomodGroupType type = FomodGroupType::SelectAny;
    FomodOrder pluginsOrder = FomodOrder::Ascending;
    QList<FomodPlugin> plugins;
};

struct FomodStep
{
    QString name;
    std::optional<FomodDependency> visible;
    FomodOrder groupsOrder = FomodOrder::Ascending;
    QList<FomodGroup> groups;
};

struct FomodConditionalPattern
{
    FomodDependency dependencies;
    QList<FomodFileItem> files;
};

struct FomodConfig
{
    QString moduleName;
    QString moduleImagePath;
    std::optional<FomodDependency> moduleDependencies;
    QList<FomodFileItem> requiredInstallFiles;
    FomodOrder stepsOrder = FomodOrder::Ascending;
    QList<FomodStep> installSteps;
    QList<FomodConditionalPattern> conditionalFileInstalls;
};

struct FomodEnvironment
{
    QString gamePath;
    QString gameVersion;
    // Optional explicit file states (lowercased normalized paths) checked before disk.
    QHash<QString, FomodFileState> fileStates;
    QHash<QString, QString> flags;
};

// User selections indexed as selections[stepIndex][groupIndex] = set of selected plugin indices.
using FomodSelections = QList<QList<QSet<int>>>;

struct FomodInstallPlan
{
    // Exact archive entry path -> destination relative path(s) inside the mod folder.
    QHash<QString, QStringList> filesToExtract;
    // Relative folder paths to create inside the mod folder.
    QStringList foldersToCreate;
};

// Detects a FOMOD installer (fomod/ModuleConfig.xml, case-insensitive) in the archive.
std::optional<FomodArchiveFiles> findFomodFiles(const QList<ArchiveEntry> &entries);

// Parses fomod/info.xml. Returns an empty info object on empty input or parse failure.
std::optional<FomodInfo> parseFomodInfo(const QByteArray &xmlData, QString *errorMessage = nullptr);

// Parses fomod/ModuleConfig.xml and applies Ascending/Descending/Explicit ordering.
std::optional<FomodConfig> parseFomodConfig(const QByteArray &xmlData, QString *errorMessage);

// Evaluates a FOMOD dependency expression in the given environment.
bool evaluateFomodDependency(const FomodDependency &dependency, const FomodEnvironment &env);

// Evaluates whether an install step should be displayed.
bool isFomodStepVisible(const FomodStep &step, const FomodEnvironment &env);

// Evaluates a plugin's effective type (Required, Recommended, Optional, NotUsable, CouldBeUsable).
FomodPluginType resolveFomodPluginType(const FomodTypeDescriptor &descriptor,
                                       const FomodEnvironment &env);

// Returns a copy of baseEnv with conditionFlags applied from all visible steps
// strictly before upToStepIndex (or all steps when upToStepIndex >= step count).
FomodEnvironment evaluateFomodEnvironment(const FomodConfig &config,
                                          const FomodSelections &selections,
                                          const FomodEnvironment &baseEnv,
                                          qsizetype upToStepIndex);

// Resolves a FOMOD-relative path (such as an <image path="..."/>) to an exact archive entry path.
std::optional<QString> resolveFomodArchivePath(const QList<ArchiveEntry> &entries,
                                               const QString &rootPrefix,
                                               const QString &fomodRelativePath);

// Collects all exact archive entry paths for images referenced by the FOMOD config.
QSet<QString> collectFomodImageEntryPaths(const FomodConfig &config,
                                          const QList<ArchiveEntry> &entries,
                                          const QString &rootPrefix);

// Builds the final extraction plan for the given FOMOD selections and archive entries.
// Returns nothing and sets errorMessage if a destination path is unsafe.
std::optional<FomodInstallPlan> buildFomodInstallPlan(const FomodConfig &config,
                                                      const QList<ArchiveEntry> &entries,
                                                      const QString &rootPrefix,
                                                      const FomodSelections &selections,
                                                      const FomodEnvironment &baseEnv,
                                                      QString *errorMessage);
