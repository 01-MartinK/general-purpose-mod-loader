#include "FomodInstallDialog.h"

#include "Configuration.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSplitter>
#include <QThread>
#include <QVBoxLayout>

namespace {

constexpr int previewMaxWidth = 320;
constexpr int previewMaxHeight = 220;

QString defaultModName(const QString &archivePath,
                       const FomodConfig &config,
                       const std::optional<FomodInfo> &info)
{
    if (info && !info->name.isEmpty())
        return info->name;
    if (!config.moduleName.isEmpty())
        return config.moduleName;
    return QFileInfo(archivePath).completeBaseName().trimmed();
}

QString formatMetadata(const std::optional<FomodInfo> &info)
{
    if (!info)
        return QString();
    QStringList parts;
    if (!info->version.isEmpty())
        parts.append(FomodInstallDialog::tr("Version %1").arg(info->version));
    if (!info->author.isEmpty())
        parts.append(FomodInstallDialog::tr("by %1").arg(info->author));
    return parts.join(QLatin1Char(' '));
}

QString pluginTypeSuffix(FomodPluginType type)
{
    switch (type) {
    case FomodPluginType::Required:
        return FomodInstallDialog::tr(" (Required)");
    case FomodPluginType::Recommended:
        return FomodInstallDialog::tr(" (Recommended)");
    case FomodPluginType::NotUsable:
        return FomodInstallDialog::tr(" (Not usable)");
    case FomodPluginType::CouldBeUsable:
        return FomodInstallDialog::tr(" (May not be compatible)");
    case FomodPluginType::Optional:
        return QString();
    }
    return QString();
}

QString escapeMnemonics(QString text)
{
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

} // namespace

FomodInstallDialog::FomodInstallDialog(const QString &archivePath,
                                       const QList<ArchiveEntry> &entries,
                                       const QString &rootPrefix,
                                       const FomodConfig &config,
                                       const std::optional<FomodInfo> &info,
                                       const QHash<QString, QByteArray> &imageDataByEntry,
                                       const FomodEnvironment &environment,
                                       const ModStore &store,
                                       QWidget *parent)
    : QDialog(parent)
    , m_archivePath(archivePath)
    , m_entries(entries)
    , m_rootPrefix(rootPrefix)
    , m_config(config)
    , m_info(info)
    , m_baseEnv(environment)
    , m_store(store)
    , m_nameEdit(new QLineEdit(defaultModName(archivePath, config, info), this))
    , m_nameErrorLabel(new QLabel(tr("Cannot be used as a folder name."), this))
    , m_stepTitleLabel(new QLabel(this))
    , m_progress(new QProgressBar(this))
{
    for (auto it = imageDataByEntry.cbegin(); it != imageDataByEntry.cend(); ++it) {
        QPixmap pixmap;
        if (pixmap.loadFromData(it.value()))
            m_imagesByEntry.insert(it.key(), pixmap);
    }

    m_selections.resize(m_config.installSteps.size());
    m_stepVisited.fill(false, m_config.installSteps.size());
    for (qsizetype s = 0; s < m_config.installSteps.size(); ++s)
        m_selections[s].resize(m_config.installSteps[s].groups.size());

    const QString title = !m_config.moduleName.isEmpty()
        ? m_config.moduleName
        : (m_info && !m_info->name.isEmpty() ? m_info->name : QString());
    setWindowTitle(title.isEmpty() ? tr("Install mod") : tr("Install mod - %1").arg(title));
    resize(760, 540);

    m_nameEdit->setPlaceholderText(tr("Mod name"));
    m_nameEdit->setAccessibleName(tr("Mod name"));
    m_nameEdit->setToolTip(QDir::toNativeSeparators(archivePath).toHtmlEscaped());

    m_nameErrorLabel->setWordWrap(true);
    m_nameErrorLabel->hide();

    QFont stepFont = m_stepTitleLabel->font();
    stepFont.setBold(true);
    stepFont.setPointSizeF(stepFont.pointSizeF() * 1.1);
    m_stepTitleLabel->setFont(stepFont);
    m_stepTitleLabel->setTextFormat(Qt::PlainText);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_nameEdit);
    layout->addWidget(m_nameErrorLabel);

    const QString metadata = formatMetadata(m_info);
    if (!metadata.isEmpty()) {
        auto *metaLabel = new QLabel(metadata, this);
        metaLabel->setTextFormat(Qt::PlainText);
        metaLabel->setWordWrap(true);
        layout->addWidget(metaLabel);
    }

    layout->addWidget(m_stepTitleLabel);

    const auto firstStep = findFirstVisibleStep();
    if (firstStep) {
        m_groupsScroll = new QScrollArea(this);
        m_groupsScroll->setWidgetResizable(true);
        m_groupsScroll->setFrameShape(QFrame::NoFrame);

        m_groupsContainer = new QWidget(m_groupsScroll);
        m_groupsLayout = new QVBoxLayout(m_groupsContainer);
        m_groupsLayout->setContentsMargins(0, 0, 4, 0);
        m_groupsScroll->setWidget(m_groupsContainer);

        auto *detailsPanel = new QWidget(this);
        auto *detailsLayout = new QVBoxLayout(detailsPanel);
        detailsLayout->setContentsMargins(4, 0, 0, 0);

        m_imageLabel = new QLabel(detailsPanel);
        m_imageLabel->setAlignment(Qt::AlignCenter);
        m_imageLabel->hide();

        m_detailTitleLabel = new QLabel(detailsPanel);
        QFont detailTitleFont = m_detailTitleLabel->font();
        detailTitleFont.setBold(true);
        m_detailTitleLabel->setFont(detailTitleFont);
        m_detailTitleLabel->setTextFormat(Qt::PlainText);
        m_detailTitleLabel->setWordWrap(true);

        m_descriptionEdit = new QPlainTextEdit(detailsPanel);
        m_descriptionEdit->setReadOnly(true);
        m_descriptionEdit->setAccessibleName(tr("Option description"));

        detailsLayout->addWidget(m_imageLabel);
        detailsLayout->addWidget(m_detailTitleLabel);
        detailsLayout->addWidget(m_descriptionEdit, 1);

        auto *splitter = new QSplitter(Qt::Horizontal, this);
        splitter->setChildrenCollapsible(false);
        splitter->addWidget(m_groupsScroll);
        splitter->addWidget(detailsPanel);
        splitter->setSizes({420, 320});
        layout->addWidget(splitter, 1);
    } else {
        m_stepTitleLabel->hide();
        auto *summaryLabel = new QLabel(
            tr("This installer has no configurable options and will install the required files."),
            this);
        summaryLabel->setWordWrap(true);
        layout->addWidget(summaryLabel, 1);
    }

    // An empty range shows a busy indicator.
    m_progress->setRange(0, 0);
    m_progress->hide();
    layout->addWidget(m_progress);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    if (m_config.installSteps.size() > 1) {
        m_backButton = buttons->addButton(tr("Back"), QDialogButtonBox::ActionRole);
        connect(m_backButton, &QPushButton::clicked, this, &FomodInstallDialog::goBack);
    }
    m_nextButton = buttons->addButton(tr("Install"), QDialogButtonBox::AcceptRole);
    m_nextButton->setDefault(true);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &FomodInstallDialog::updateState);
    connect(m_nextButton, &QPushButton::clicked, this, &FomodInstallDialog::goNextOrInstall);
    connect(buttons, &QDialogButtonBox::rejected, this, &FomodInstallDialog::reject);
    layout->addWidget(buttons);

    if (firstStep) {
        m_stepHistory.append(*firstStep);
        showStep(*firstStep);
    } else {
        updateState();
    }
}

FomodInstallDialog::~FomodInstallDialog()
{
    if (m_thread) {
        m_cancelled = true;
        m_thread->wait();
    }
}

void FomodInstallDialog::reject()
{
    // finishInstall() closes the dialog once the worker thread has stopped.
    if (m_thread)
        m_cancelled = true;
    else
        QDialog::reject();
}

bool FomodInstallDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Enter || event->type() == QEvent::FocusIn) {
        if (const auto it = m_buttonTargets.constFind(watched); it != m_buttonTargets.cend())
            showPluginDetails(it->first, it->second);
    }
    return QDialog::eventFilter(watched, event);
}

std::optional<int> FomodInstallDialog::findFirstVisibleStep() const
{
    for (qsizetype s = 0; s < m_config.installSteps.size(); ++s) {
        if (isFomodStepVisible(m_config.installSteps[s], m_baseEnv))
            return static_cast<int>(s);
    }
    return std::nullopt;
}

std::optional<int> FomodInstallDialog::findNextVisibleStep(int afterStep) const
{
    const FomodEnvironment env =
        evaluateFomodEnvironment(m_config, m_selections, m_baseEnv, afterStep + 1);
    for (qsizetype s = afterStep + 1; s < m_config.installSteps.size(); ++s) {
        if (isFomodStepVisible(m_config.installSteps[s], env))
            return static_cast<int>(s);
    }
    return std::nullopt;
}

void FomodInstallDialog::reconcileStepSelections(int stepIndex,
                                                 const FomodEnvironment &stepEnv,
                                                 bool preserveExisting)
{
    const FomodStep &step = m_config.installSteps[stepIndex];
    for (qsizetype g = 0; g < step.groups.size(); ++g) {
        const FomodGroup &group = step.groups[g];
        QList<FomodPluginType> types;
        types.reserve(group.plugins.size());
        for (const FomodPlugin &plugin : group.plugins)
            types.append(resolveFomodPluginType(plugin.typeDescriptor, stepEnv));

        auto findFirstOf = [&](FomodPluginType target) -> int {
            for (qsizetype p = 0; p < types.size(); ++p) {
                if (types[p] == target)
                    return static_cast<int>(p);
            }
            return -1;
        };
        auto findFirstUsable = [&]() -> int {
            for (qsizetype p = 0; p < types.size(); ++p) {
                if (types[p] != FomodPluginType::NotUsable)
                    return static_cast<int>(p);
            }
            return -1;
        };

        QSet<int> selected = preserveExisting ? m_selections[stepIndex][g] : QSet<int>{};
        // Drop any out-of-range or NotUsable plugins.
        selected.removeIf([&](int index) {
            return index < 0 || index >= types.size() || types[index] == FomodPluginType::NotUsable;
        });

        switch (group.type) {
        case FomodGroupType::SelectAll:
            selected.clear();
            for (qsizetype p = 0; p < types.size(); ++p) {
                if (types[p] != FomodPluginType::NotUsable)
                    selected.insert(static_cast<int>(p));
            }
            break;

        case FomodGroupType::SelectExactlyOne: {
            const int req = findFirstOf(FomodPluginType::Required);
            if (req >= 0) {
                selected = {req};
            } else if (!preserveExisting || selected.size() != 1) {
                selected.clear();
                int pick = findFirstOf(FomodPluginType::Recommended);
                if (pick < 0)
                    pick = findFirstUsable();
                if (pick >= 0)
                    selected.insert(pick);
            }
            break;
        }

        case FomodGroupType::SelectAtMostOne: {
            const int req = findFirstOf(FomodPluginType::Required);
            if (req >= 0) {
                selected = {req};
            } else if (!preserveExisting) {
                selected.clear();
                const int rec = findFirstOf(FomodPluginType::Recommended);
                if (rec >= 0)
                    selected.insert(rec);
            } else if (selected.size() > 1) {
                const int first = *selected.cbegin();
                selected = {first};
            }
            break;
        }

        case FomodGroupType::SelectAtLeastOne:
        case FomodGroupType::SelectAny:
            for (qsizetype p = 0; p < types.size(); ++p) {
                if (types[p] == FomodPluginType::Required)
                    selected.insert(static_cast<int>(p));
                else if (!preserveExisting && types[p] == FomodPluginType::Recommended)
                    selected.insert(static_cast<int>(p));
            }
            break;
        }

        m_selections[stepIndex][g] = std::move(selected);
    }
}

void FomodInstallDialog::showStep(int stepIndex)
{
    m_currentStep = stepIndex;
    const FomodEnvironment stepEnv =
        evaluateFomodEnvironment(m_config, m_selections, m_baseEnv, stepIndex);
    reconcileStepSelections(stepIndex, stepEnv, m_stepVisited[stepIndex]);
    m_stepVisited[stepIndex] = true;

    const FomodStep &step = m_config.installSteps[stepIndex];
    m_stepTitleLabel->setText(step.name);
    m_stepTitleLabel->setVisible(!step.name.isEmpty());

    // Clear previous group widgets.
    m_buttonTargets.clear();
    m_groupHintLabels.clear();
    while (QLayoutItem *item = m_groupsLayout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            delete widget;
        delete item;
    }

    int previewGroup = -1;
    int previewPlugin = -1;

    for (qsizetype g = 0; g < step.groups.size(); ++g) {
        const FomodGroup &group = step.groups[g];
        auto *groupBox = new QGroupBox(escapeMnemonics(group.name), m_groupsContainer);
        auto *groupLayout = new QVBoxLayout(groupBox);

        const QSet<int> &selected = m_selections[stepIndex][g];
        const bool isRadio = (group.type == FomodGroupType::SelectExactlyOne
                              || group.type == FomodGroupType::SelectAtMostOne);
        QButtonGroup *buttonGroup = isRadio ? new QButtonGroup(groupBox) : nullptr;
        if (buttonGroup)
            buttonGroup->setExclusive(true);

        bool hasRequired = false;
        QList<FomodPluginType> types;
        types.reserve(group.plugins.size());
        for (const FomodPlugin &plugin : group.plugins) {
            const FomodPluginType type = resolveFomodPluginType(plugin.typeDescriptor, stepEnv);
            types.append(type);
            if (type == FomodPluginType::Required)
                hasRequired = true;
        }

        if (group.type == FomodGroupType::SelectAtMostOne) {
            auto *noneButton = new QRadioButton(tr("None"), groupBox);
            noneButton->setChecked(selected.isEmpty());
            noneButton->setEnabled(!hasRequired);
            buttonGroup->addButton(noneButton, -1);
            groupLayout->addWidget(noneButton);
            connect(noneButton, &QRadioButton::toggled, this,
                    [this, stepIndex, g](bool checked) {
                        if (checked) {
                            m_selections[stepIndex][g].clear();
                            showDefaultDetails();
                            updateState();
                        }
                    });
        }

        for (qsizetype p = 0; p < group.plugins.size(); ++p) {
            const FomodPlugin &plugin = group.plugins[p];
            const FomodPluginType type = types[p];
            const bool isSelected = selected.contains(static_cast<int>(p));
            const QString label = escapeMnemonics(plugin.name + pluginTypeSuffix(type));

            QAbstractButton *button = nullptr;
            if (isRadio) {
                auto *radio = new QRadioButton(label, groupBox);
                radio->setChecked(isSelected);
                if (type == FomodPluginType::NotUsable
                    || (hasRequired && type != FomodPluginType::Required)) {
                    radio->setEnabled(false);
                }
                buttonGroup->addButton(radio, static_cast<int>(p));
                connect(radio, &QRadioButton::toggled, this,
                        [this, stepIndex, g, p](bool checked) {
                            if (checked) {
                                m_selections[stepIndex][g] = {static_cast<int>(p)};
                                showPluginDetails(static_cast<int>(g), static_cast<int>(p));
                                updateState();
                            }
                        });
                button = radio;
            } else {
                auto *check = new QCheckBox(label, groupBox);
                check->setChecked(isSelected);
                if (type == FomodPluginType::NotUsable
                    || type == FomodPluginType::Required
                    || group.type == FomodGroupType::SelectAll) {
                    check->setEnabled(false);
                }
                connect(check, &QCheckBox::toggled, this,
                        [this, stepIndex, g, p](bool checked) {
                            if (checked)
                                m_selections[stepIndex][g].insert(static_cast<int>(p));
                            else
                                m_selections[stepIndex][g].remove(static_cast<int>(p));
                            showPluginDetails(static_cast<int>(g), static_cast<int>(p));
                            updateState();
                        });
                button = check;
            }

            button->installEventFilter(this);
            m_buttonTargets.insert(button, {static_cast<int>(g), static_cast<int>(p)});
            groupLayout->addWidget(button);

            if (previewGroup < 0 && isSelected) {
                previewGroup = static_cast<int>(g);
                previewPlugin = static_cast<int>(p);
            }
        }

        bool hasUsable = false;
        for (FomodPluginType type : types) {
            if (type != FomodPluginType::NotUsable) {
                hasUsable = true;
                break;
            }
        }

        if (group.type == FomodGroupType::SelectAtLeastOne && hasUsable) {
            auto *hint = new QLabel(tr("Select at least one option."), groupBox);
            hint->setWordWrap(true);
            hint->hide();
            groupLayout->addWidget(hint);
            m_groupHintLabels.append(hint);
        } else {
            m_groupHintLabels.append(nullptr);
        }

        m_groupsLayout->addWidget(groupBox);
    }

    m_groupsLayout->addStretch(1);

    if (previewGroup >= 0 && previewPlugin >= 0) {
        showPluginDetails(previewGroup, previewPlugin);
    } else if (!step.groups.isEmpty() && !step.groups.first().plugins.isEmpty()) {
        showPluginDetails(0, 0);
    } else {
        showDefaultDetails();
    }

    updateState();
}

void FomodInstallDialog::showPluginDetails(int groupIndex, int pluginIndex)
{
    if (m_currentStep < 0 || !m_detailTitleLabel || !m_descriptionEdit)
        return;
    const FomodStep &step = m_config.installSteps[m_currentStep];
    if (groupIndex < 0 || groupIndex >= step.groups.size())
        return;
    const FomodGroup &group = step.groups[groupIndex];
    if (pluginIndex < 0 || pluginIndex >= group.plugins.size())
        return;

    const FomodPlugin &plugin = group.plugins[pluginIndex];
    m_detailTitleLabel->setText(plugin.name);
    m_descriptionEdit->setPlainText(plugin.description);
    setPreviewImage(!plugin.imagePath.isEmpty() ? plugin.imagePath : m_config.moduleImagePath);
}

void FomodInstallDialog::showDefaultDetails()
{
    if (!m_detailTitleLabel || !m_descriptionEdit)
        return;
    m_detailTitleLabel->setText(m_config.moduleName);
    m_descriptionEdit->setPlainText(m_info ? m_info->description : QString());
    setPreviewImage(m_config.moduleImagePath);
}

void FomodInstallDialog::setPreviewImage(const QString &fomodImagePath)
{
    if (!m_imageLabel)
        return;
    if (fomodImagePath.trimmed().isEmpty()) {
        m_imageLabel->clear();
        m_imageLabel->hide();
        return;
    }

    const auto entryPath = resolveFomodArchivePath(m_entries, m_rootPrefix, fomodImagePath);
    if (!entryPath) {
        m_imageLabel->clear();
        m_imageLabel->hide();
        return;
    }

    const auto it = m_imagesByEntry.constFind(*entryPath);
    if (it == m_imagesByEntry.cend() || it->isNull()) {
        m_imageLabel->clear();
        m_imageLabel->hide();
        return;
    }

    const QPixmap scaled = it->scaled(
        QSize(previewMaxWidth, previewMaxHeight), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_imageLabel->setPixmap(scaled);
    m_imageLabel->show();
}

bool FomodInstallDialog::currentStepValid() const
{
    if (m_currentStep < 0)
        return true;

    const FomodEnvironment stepEnv =
        evaluateFomodEnvironment(m_config, m_selections, m_baseEnv, m_currentStep);
    const FomodStep &step = m_config.installSteps[m_currentStep];

    for (qsizetype g = 0; g < step.groups.size(); ++g) {
        const FomodGroup &group = step.groups[g];
        bool hasUsable = false;
        for (const FomodPlugin &plugin : group.plugins) {
            if (resolveFomodPluginType(plugin.typeDescriptor, stepEnv) != FomodPluginType::NotUsable) {
                hasUsable = true;
                break;
            }
        }
        if (!hasUsable)
            continue;

        const qsizetype count = m_selections[m_currentStep][g].size();
        if (group.type == FomodGroupType::SelectExactlyOne && count != 1)
            return false;
        if (group.type == FomodGroupType::SelectAtLeastOne && count < 1)
            return false;
        if (group.type == FomodGroupType::SelectAtMostOne && count > 1)
            return false;
    }
    return true;
}

void FomodInstallDialog::updateState()
{
    const QString name = m_nameEdit->text().trimmed();
    const bool validName = Configuration::isValidValue(name.toLower());
    m_nameErrorLabel->setVisible(!name.isEmpty() && !validName);

    if (m_currentStep >= 0) {
        const FomodStep &step = m_config.installSteps[m_currentStep];
        for (qsizetype g = 0; g < step.groups.size() && g < m_groupHintLabels.size(); ++g) {
            if (QLabel *hint = m_groupHintLabels[g])
                hint->setVisible(m_selections[m_currentStep][g].isEmpty());
        }
    }

    const bool hasNext = (m_currentStep >= 0 && findNextVisibleStep(m_currentStep).has_value());
    m_nextButton->setText(hasNext ? tr("Next") : tr("Install"));

    if (m_backButton)
        m_backButton->setEnabled(!m_thread && m_stepHistory.size() > 1);

    const bool canProceed = currentStepValid() && (hasNext || validName);
    m_nextButton->setEnabled(!m_thread && canProceed);
}

void FomodInstallDialog::goBack()
{
    if (m_stepHistory.size() <= 1)
        return;
    m_stepHistory.removeLast();
    showStep(m_stepHistory.last());
}

void FomodInstallDialog::goNextOrInstall()
{
    if (m_currentStep >= 0) {
        if (const auto nextStep = findNextVisibleStep(m_currentStep)) {
            m_stepHistory.append(*nextStep);
            showStep(*nextStep);
            return;
        }
    }
    startInstall();
}

void FomodInstallDialog::startInstall()
{
    QString planError;
    const auto plan = buildFomodInstallPlan(
        m_config, m_entries, m_rootPrefix, m_selections, m_baseEnv, &planError);
    if (!plan) {
        QMessageBox::warning(this, tr("Could not install mod"), planError);
        return;
    }

    const QString modName = m_nameEdit->text().trimmed();
    m_nameEdit->setEnabled(false);
    if (m_groupsScroll)
        m_groupsScroll->setEnabled(false);
    if (m_backButton)
        m_backButton->setEnabled(false);
    m_nextButton->setEnabled(false);
    m_progress->show();

    // Large mods take a while to extract, so keep the window responsive.
    m_thread.reset(QThread::create([this, modName, installPlan = *plan] {
        m_installed = m_store.install(
            m_archivePath, modName, installPlan, m_cancelled, &m_errorMessage);
    }));
    connect(m_thread.get(), &QThread::finished, this, &FomodInstallDialog::finishInstall);
    m_thread->start();
}

void FomodInstallDialog::finishInstall()
{
    m_thread->wait();
    m_thread.release()->deleteLater();

    if (m_installed) {
        accept();
        return;
    }
    if (m_cancelled) {
        QDialog::reject();
        return;
    }

    m_progress->hide();
    m_nameEdit->setEnabled(true);
    if (m_groupsScroll)
        m_groupsScroll->setEnabled(true);
    updateState();
    QMessageBox::warning(this, tr("Could not install mod"), m_errorMessage);
}
