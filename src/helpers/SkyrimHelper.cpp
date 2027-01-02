#include "SkyrimHelper.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSet>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

const QString settingsFileName = QStringLiteral("skyrim_helper.json");
const QString pluginsPathKey = QStringLiteral("pluginsPath");
const QString defaultHeaderComment =
    QStringLiteral("# This file is used by Skyrim to keep track of your downloaded content.");

void setError(QString *errorMessage, const QString &message)
{
    if (errorMessage)
        *errorMessage = message;
}

int pluginExtensionRank(const QString &fileName)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (suffix == QLatin1String("esm"))
        return 0;
    if (suffix == QLatin1String("esl"))
        return 1;
    if (suffix == QLatin1String("esp"))
        return 2;
    return -1;
}

void collectPluginsInDirectory(const QDir &dir, QStringList *out)
{
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : entries) {
        if (pluginExtensionRank(info.fileName()) >= 0)
            out->append(info.fileName());
    }
}

QStringList collectModPlugins(const QString &modDirPath)
{
    const QDir modDir(modDirPath);
    if (!modDir.exists())
        return {};

    QStringList plugins;
    collectPluginsInDirectory(modDir, &plugins);

    // Also pick up plugins placed in a top-level Data/ folder inside the mod.
    const QFileInfoList subdirs = modDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &subdir : subdirs) {
        if (subdir.fileName().compare(QLatin1String("Data"), Qt::CaseInsensitive) == 0)
            collectPluginsInDirectory(QDir(subdir.filePath()), &plugins);
    }

    std::sort(plugins.begin(), plugins.end(), [](const QString &a, const QString &b) {
        const int rankA = pluginExtensionRank(a);
        const int rankB = pluginExtensionRank(b);
        if (rankA != rankB)
            return rankA < rankB;
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });

    // Deduplicate case-insensitively within the same mod.
    QStringList unique;
    QSet<QString> seenLower;
    for (const QString &plugin : std::as_const(plugins)) {
        const QString lower = plugin.toLower();
        if (!seenLower.contains(lower)) {
            seenLower.insert(lower);
            unique.append(plugin);
        }
    }
    return unique;
}

bool isValidPluginsPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
        return false;
    const QFileInfo info(trimmed);
    if (!info.isAbsolute() || info.isDir())
        return false;
    return QFileInfo(info.absolutePath()).isDir();
}

class SkyrimPluginsPathDialog : public QDialog
{
public:
    explicit SkyrimPluginsPathDialog(const QString &initialDir, QWidget *parent = nullptr)
        : QDialog(parent)
        , m_pathEdit(new QLineEdit(this))
    {
        setWindowTitle(QCoreApplication::translate("SkyrimHelper", "Skyrim Plugins.txt"));
        setMinimumWidth(500);

        auto *description = new QLabel(
            QCoreApplication::translate(
                "SkyrimHelper",
                "Select the Plugins.txt file that Skyrim uses to load plugins and determine load order."),
            this);
        description->setWordWrap(true);

        auto *browseButton = new QToolButton(this);
        browseButton->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
        browseButton->setToolTip(QCoreApplication::translate("SkyrimHelper", "Select Plugins.txt"));
        browseButton->setAccessibleName(
            QCoreApplication::translate("SkyrimHelper", "Select Plugins.txt"));

        auto *pathLayout = new QHBoxLayout;
        pathLayout->addWidget(m_pathEdit);
        pathLayout->addWidget(browseButton);

        auto *form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->addRow(QCoreApplication::translate("SkyrimHelper", "Plugins.txt"), pathLayout);

        auto *buttons =
            new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        m_saveButton = buttons->button(QDialogButtonBox::Save);
        m_saveButton->setDefault(true);

        auto *layout = new QVBoxLayout(this);
        layout->addWidget(description);
        layout->addLayout(form);
        layout->addWidget(buttons);

        const auto updateSaveState = [this] {
            m_saveButton->setEnabled(isValidPluginsPath(m_pathEdit->text()));
        };

        connect(m_pathEdit, &QLineEdit::textChanged, this, updateSaveState);
        connect(browseButton, &QToolButton::clicked, this, [this, initialDir] {
            const QString startDir = m_pathEdit->text().trimmed().isEmpty()
                ? (initialDir.isEmpty() ? QDir::homePath() : initialDir)
                : QFileInfo(m_pathEdit->text().trimmed()).absolutePath();
            const QString selected = QFileDialog::getOpenFileName(
                this,
                QCoreApplication::translate("SkyrimHelper", "Select Plugins.txt"),
                startDir,
                QCoreApplication::translate(
                    "SkyrimHelper", "Plugins.txt (Plugins.txt plugins.txt);;Text files (*.txt);;All files (*)"));
            if (!selected.isEmpty())
                m_pathEdit->setText(QDir::toNativeSeparators(selected));
        });
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        updateSaveState();
    }

    QString pluginsPath() const { return m_pathEdit->text().trimmed(); }

private:
    QLineEdit *m_pathEdit;
    QPushButton *m_saveButton = nullptr;
};

} // namespace

SkyrimHelper::~SkyrimHelper() = default;

QString SkyrimHelper::settingsFilePath(const QString &configurationPath)
{
    return QDir(configurationPath).filePath(settingsFileName);
}

QString SkyrimHelper::loadPluginsPath(const QString &configurationPath)
{
    QFile file(settingsFilePath(configurationPath));
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return {};

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return {};

    return document.object().value(pluginsPathKey).toString().trimmed();
}

bool SkyrimHelper::savePluginsPath(const QString &configurationPath,
                                   const QString &pluginsPath,
                                   QString *errorMessage)
{
    const QJsonObject object{{pluginsPathKey, pluginsPath.trimmed()}};
    QSaveFile file(settingsFilePath(configurationPath));
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(object).toJson()) < 0
        || !file.commit()) {
        setError(errorMessage,
                 QCoreApplication::translate("SkyrimHelper",
                                             "Could not save skyrim_helper.json: %1")
                     .arg(file.errorString()));
        return false;
    }
    return true;
}

bool SkyrimHelper::onBeforePreprocess(const PreprocessContext &context, QString *errorMessage)
{
    const QString existingPath = loadPluginsPath(context.configurationPath);
    if (!existingPath.isEmpty())
        return true;

    if (!context.parentWidget) {
        setError(errorMessage,
                 QCoreApplication::translate("SkyrimHelper",
                                             "No Plugins.txt path is configured for Skyrim."));
        return false;
    }

    SkyrimPluginsPathDialog dialog(context.gamePath, context.parentWidget);
    if (dialog.exec() != QDialog::Accepted) {
        if (errorMessage)
            errorMessage->clear();
        return false;
    }

    return savePluginsPath(context.configurationPath, dialog.pluginsPath(), errorMessage);
}

bool SkyrimHelper::onAfterPreprocess(const PreprocessContext &context, QString *errorMessage)
{
    const QString pluginsPath = loadPluginsPath(context.configurationPath);
    if (pluginsPath.isEmpty()) {
        setError(errorMessage,
                 QCoreApplication::translate("SkyrimHelper",
                                             "No Plugins.txt path is configured for Skyrim."));
        return false;
    }

    return updatePluginsFile(
        pluginsPath, context.configurationPath, context.mods, context.paths, errorMessage);
}

bool SkyrimHelper::updatePluginsFile(const QString &pluginsPath,
                                     const QString &configurationPath,
                                     const QList<Mod> &mods,
                                     const QList<TargetPath> &paths,
                                     QString *errorMessage)
{
    if (!isValidPluginsPath(pluginsPath)) {
        setError(errorMessage,
                 QCoreApplication::translate("SkyrimHelper",
                                             "Invalid Plugins.txt path: %1")
                     .arg(QDir::toNativeSeparators(pluginsPath)));
        return false;
    }

    QSet<QString> validTargetPaths;
    for (const TargetPath &entry : paths) {
        if (!entry.name.isEmpty() && !entry.path.isEmpty())
            validTargetPaths.insert(entry.name);
    }

    QList<Mod> sortedMods = mods;
    std::stable_sort(sortedMods.begin(), sortedMods.end(), [](const Mod &a, const Mod &b) {
        return a.priority < b.priority;
    });

    const QDir configDir(configurationPath);
    QSet<QString> managedPluginsLower;
    QStringList activePlugins;

    for (const Mod &mod : std::as_const(sortedMods)) {
        if (mod.path.isEmpty())
            continue;

        const QStringList modPlugins = collectModPlugins(configDir.filePath(mod.path));
        if (modPlugins.isEmpty())
            continue;

        for (const QString &plugin : modPlugins)
            managedPluginsLower.insert(plugin.toLower());

        const bool shouldEnable = mod.active
            && !mod.targetPath.isEmpty()
            && validTargetPaths.contains(mod.targetPath);
        if (!shouldEnable)
            continue;

        for (const QString &plugin : modPlugins) {
            const QString lower = plugin.toLower();
            activePlugins.removeIf([&lower](const QString &existing) {
                return existing.compare(lower, Qt::CaseInsensitive) == 0;
            });
            activePlugins.append(plugin);
        }
    }

    QStringList preservedLines;
    bool hadExistingFile = false;
    QFile existingFile(pluginsPath);
    if (existingFile.exists()) {
        if (!existingFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            setError(errorMessage,
                     QCoreApplication::translate("SkyrimHelper",
                                                 "Could not read Plugins.txt: %1")
                         .arg(existingFile.errorString()));
            return false;
        }
        hadExistingFile = true;
        const QStringList lines =
            QString::fromUtf8(existingFile.readAll()).split(QLatin1Char('\n'));
        for (QString line : lines) {
            if (line.endsWith(QLatin1Char('\r')))
                line.chop(1);
            const QString trimmed = line.trimmed();
            if (trimmed.isEmpty())
                continue;
            if (trimmed.startsWith(QLatin1Char('#'))) {
                preservedLines.append(line);
                continue;
            }
            const QString pluginName =
                trimmed.startsWith(QLatin1Char('*')) ? trimmed.mid(1).trimmed() : trimmed;
            if (!managedPluginsLower.contains(pluginName.toLower()))
                preservedLines.append(line);
        }
    }

    if (!hadExistingFile || preservedLines.isEmpty())
        preservedLines.prepend(defaultHeaderComment);

    QStringList outputLines = preservedLines;
    for (const QString &plugin : std::as_const(activePlugins))
        outputLines.append(QLatin1Char('*') + plugin);

    const QByteArray payload = (outputLines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
    QSaveFile outFile(pluginsPath);
    if (!outFile.open(QIODevice::WriteOnly)
        || outFile.write(payload) < 0
        || !outFile.commit()) {
        setError(errorMessage,
                 QCoreApplication::translate("SkyrimHelper",
                                             "Could not write Plugins.txt: %1")
                     .arg(outFile.errorString()));
        return false;
    }
    return true;
}
