#include "sims4settings.h"
#include "graphicsrulesmaker/sims4optionsini.h"
#include "sgrutils.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QVariantMap>
#include <QtCore/QSignalBlocker>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtGui/QIntValidator>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <limits>

namespace {
constexpr auto EaDefaultToken = "__EA_DEFAULT__";

struct SgrOption {
    QStringList values;
    QMap<QString, QString> numericValues;
    QString defaultValue;
    bool integer = false;
};

static QString readTextFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(file.readAll());
}

static QMap<QString, SgrOption> parseOptions(
    const QString& source,
    const QMap<QString, int>& enumConstants)
{
    const QStringList lines = source.split('\n', Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\S+)"));
    const QRegularExpression integerRx(QStringLiteral("^\\s*integer\\s+-?\\d+\\s*$"));
    const QRegularExpression setOptionRx(QStringLiteral("^\\s*setOption\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+(\\S+)"));

    // Only unconditional setOption directives are treated as literal EA defaults.
    // Conditional hardware/game selection remains untouched unless the user edits it.
    QMap<QString, QString> defaults;
    int conditionalDepth = 0;
    for (const QString& rawLine : lines) {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        const auto defaultMatch = setOptionRx.match(line);
        if (conditionalDepth == 0 && defaultMatch.hasMatch()) {
            defaults[defaultMatch.captured(1)] = defaultMatch.captured(2);
        }
        if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
            ++conditionalDepth;
        } else if (trimmed == QStringLiteral("endif") && conditionalDepth > 0) {
            --conditionalDepth;
        }
    }

    QMap<QString, SgrOption> result;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const auto optionMatch = optionRx.match(line);
        if (!optionMatch.hasMatch()) continue;

        const QString name = optionMatch.captured(1);
        SgrOption option;
        int nestedIf = 0;
        for (int j = i + 1; j < lines.size(); ++j) {
            QString body = lines.at(j);
            if (body.endsWith(QLatin1Char('\r'))) body.chop(1);
            const QString trimmed = body.trimmed();

            const auto settingMatch = settingRx.match(body);
            if (settingMatch.hasMatch()) {
                const QString value = settingMatch.captured(1);
                if (!option.values.contains(value)) option.values.append(value);
            }
            if (integerRx.match(body).hasMatch()) {
                option.integer = true;
            }

            if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
                ++nestedIf;
            } else if (trimmed == QStringLiteral("endif") && nestedIf > 0) {
                --nestedIf;
            } else if (trimmed == QStringLiteral("end") && nestedIf == 0) {
                i = j;
                break;
            }
        }

        option.defaultValue = defaults.value(name);
        option.numericValues =
            Sims4OptionsIni::numericValuesForSettings(option.values, enumConstants);
        if (!option.values.isEmpty() || option.integer) {
            result.insert(name, option);
        }
    }
    return result;
}

static QString displayName(const QString& option)
{
    QString value = option;
    value.replace(QRegularExpression(QStringLiteral("([a-z0-9])([A-Z])")), QStringLiteral("\\1 \\2"));
    return value;
}

static QString settingDisplayName(const QString& option, const QString& token)
{
    QString value = token;
    if (value.startsWith(QLatin1Char('$'))) value.remove(0, 1);

    if (option == QStringLiteral("VisualQuality")) {
        static const QMap<QString, QString> presetNames = {
            {QStringLiteral("VisualQualityCustom"), QStringLiteral("Custom")},
            {QStringLiteral("VisualQualityLow"), QStringLiteral("Low")},
            {QStringLiteral("VisualQualityLowMedium"), QStringLiteral("Low-Medium")},
            {QStringLiteral("VisualQualityMedium"), QStringLiteral("Medium")},
            {QStringLiteral("VisualQualityHigh"), QStringLiteral("High")},
            {QStringLiteral("visualQualityUltra"), QStringLiteral("Ultra")}
        };
        if (presetNames.contains(value)) return presetNames.value(value);
    } else if (option == QStringLiteral("ColorAssistType")) {
        static const QMap<QString, QString> assistNames = {
            {QStringLiteral("NoColorVisionAssist"), QStringLiteral("None")},
            {QStringLiteral("ProtanopiaAssist"), QStringLiteral("Protanopia")},
            {QStringLiteral("DeuteranopiaAssist"), QStringLiteral("Deuteranopia")},
            {QStringLiteral("TritanopiaAssist"), QStringLiteral("Tritanopia")}
        };
        if (assistNames.contains(value)) return assistNames.value(value);
    }

    value.replace(QRegularExpression(QStringLiteral("([a-z0-9])([A-Z])")),
                  QStringLiteral("\\1 \\2"));
    return value;
}
}

Sims4SettingsWidget::Sims4SettingsWidget(const QDir& gameDirectory, QWidget* parent)
    : AbstractSettingsWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    auto* intro = new QLabel(
        tr("Controls are generated from the installed EA SGR option blocks. "
           "The editor separates quality, display, rendering, accessibility and environment controls. "
           "Options.ini numbers are shown only when an unambiguous seti mapping exists in the EA scripts. "
           "Leave integer fields blank to preserve EA/game defaults and conditional logic."),
        this);
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto* tabs = new QTabWidget(this);
    root->addWidget(tabs, 1);

    const QDir binDirectory(gameDirectory.absoluteFilePath(QStringLiteral("Game/Bin")));
    const QString graphicsPath = binDirectory.filePath(QStringLiteral("GraphicsRules.sgr"));
    const QString commonPath = binDirectory.filePath(QStringLiteral("Ts4CommonRules.sgr"));
    QFile graphicsFile(graphicsPath);
    QFile commonFile(commonPath);
    QByteArray graphicsBytes;
    QByteArray commonBytes;
    if (graphicsFile.open(QIODevice::ReadOnly)) graphicsBytes = graphicsFile.readAll();
    if (commonFile.open(QIODevice::ReadOnly)) commonBytes = commonFile.readAll();
    const QMap<QString, int> declaredEnums =
        Sims4OptionsIni::parseEnumConstants(graphicsBytes, commonBytes);

    addOptionsPage(tabs, tr("Quality"), QStringLiteral("graphics"), graphicsPath,
                   QStringList() << QStringLiteral("VisualQuality")
                                 << QStringLiteral("LightingQuality")
                                 << QStringLiteral("GeneralReflections")
                                 << QStringLiteral("ObjectQuality")
                                 << QStringLiteral("VisualEffects")
                                 << QStringLiteral("PostProcessing")
                                 << QStringLiteral("UseUncompressedTextures")
                                 << QStringLiteral("TerrainQuality")
                                 << QStringLiteral("EdgeSmoothing")
                                 << QStringLiteral("SimQuality")
                                 << QStringLiteral("ViewDistance")
                                 << QStringLiteral("SceneResolution"),
                   declaredEnums);

    addQualityProfilesPage(tabs, graphicsBytes, commonBytes, declaredEnums);

    addOptionsPage(tabs, tr("Display"), QStringLiteral("graphics"), graphicsPath,
                   QStringList() << QStringLiteral("FullScreen")
                                 << QStringLiteral("ResolutionWidth")
                                 << QStringLiteral("ResolutionHeight")
                                 << QStringLiteral("ResolutionRefresh")
                                 << QStringLiteral("UiScale")
                                 << QStringLiteral("UseHiDpi")
                                 << QStringLiteral("UseOSDpi"),
                   declaredEnums);

    addOptionsPage(tabs, tr("Rendering"), QStringLiteral("graphics"), graphicsPath,
                   QStringList() << QStringLiteral("AdvancedRendering"),
                   declaredEnums);

    addOptionsPage(tabs, tr("Accessibility"), QStringLiteral("graphics"), graphicsPath,
                   QStringList() << QStringLiteral("ColorAssistType")
                                 << QStringLiteral("ColorAssistContrast")
                                 << QStringLiteral("ColorAssistBrightness"),
                   declaredEnums);

    addOptionsPage(tabs, tr("Environment and extras"), QStringLiteral("graphics"), graphicsPath,
                   QStringList() << QStringLiteral("ThunderSnowStorms")
                                 << QStringLiteral("IcyConditions")
                                 << QStringLiteral("DynamicKeyboardLightingEnabled")
                                 << QStringLiteral("RazerOptionEnabled")
                                 << QStringLiteral("NPCCivicVoting")
                                 << QStringLiteral("EcoFootprintGameplay")
                                 << QStringLiteral("BuildEcoEffects")
                                 << QStringLiteral("LifestylesEffects")
                                 << QStringLiteral("DustSystem")
                                 << QStringLiteral("CreatureAging")
                                 << QStringLiteral("StoryProgressionEffects"),
                   declaredEnums);

    addOptionsPage(tabs, tr("Display and engine"), QStringLiteral("common"), commonPath,
                   QStringList() << QStringLiteral("TerrainSlopeScaling")
                                 << QStringLiteral("ForceDX9")
                                 << QStringLiteral("VerticalSync")
                                 << QStringLiteral("WindowedFullScreen")
                                 << QStringLiteral("FrameRateLimit")
                                 << QStringLiteral("DisableScreensaverInFullscreenMode"),
                   declaredEnums);

    if (m_controls.isEmpty()) {
        auto* warning = new QLabel(tr("No editable EA SGR options were found. Verify the selected game folder and its Game/Bin files."), this);
        warning->setWordWrap(true);
        root->addWidget(warning);
    }
}


void Sims4SettingsWidget::addQualityProfilesPage(QTabWidget* tabs,
                                                 const QByteArray& graphicsRules,
                                                 const QByteArray& commonRules,
                                                 const QMap<QString, int>& enumConstants)
{
    const QVariantMap profiles = Sims4Sgr::parseQualityProfiles(graphicsRules);
    if (profiles.isEmpty()) return;

    QByteArray allOptionRules = graphicsRules;
    if (!commonRules.isEmpty()) allOptionRules.append("\n").append(commonRules);
    const QMap<QString, SgrOption> options =
        parseOptions(QString::fromUtf8(allOptionRules), enumConstants);

    const QStringList profileOrder = {
        QStringLiteral("VisualQualityCustom"),
        QStringLiteral("VisualQualityLow"),
        QStringLiteral("VisualQualityLowMedium"),
        QStringLiteral("VisualQualityMedium"),
        QStringLiteral("VisualQualityHigh"),
        QStringLiteral("visualQualityUltra")
    };

    QStringList profileOptionNames;
    for (const QString& profileName : profileOrder) {
        const QVariantMap profile = profiles.value(profileName).toMap();
        for (auto it = profile.cbegin(); it != profile.cend(); ++it) {
            if (!profileOptionNames.contains(it.key())) profileOptionNames.append(it.key());
        }
    }
    if (profileOptionNames.isEmpty()) return;

    auto* profileTabs = new QTabWidget(tabs);
    for (const QString& profileName : profileOrder) {
        if (!profiles.contains(profileName)) continue;

        auto* scroll = new QScrollArea(profileTabs);
        scroll->setWidgetResizable(true);
        auto* page = new QWidget(scroll);
        auto* form = new QFormLayout(page);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        auto* note = new QLabel(
            tr("These are the settings owned by this EA quality profile. "
               "Keep “EA profile default” selected to preserve the original value or hardware-dependent branch. "
               "An explicit choice overrides only this profile."),
            page);
        note->setWordWrap(true);
        form->addRow(note);

        const QVariantMap profile = profiles.value(profileName).toMap();
        for (const QString& optionName : profileOptionNames) {
            const auto optionIt = options.constFind(optionName);
            if (optionIt == options.cend() || optionIt.value().values.isEmpty()) continue;

            const SgrOption& option = optionIt.value();
            const QVariantList profileEntries = profile.value(optionName).toList();
            QString defaultDescription = tr("no assignment in this profile");
            if (profileEntries.size() == 1) {
                const QVariantMap entry = profileEntries.first().toMap();
                if (entry.value(QStringLiteral("condition")).toString().isEmpty()) {
                    defaultDescription = tr("EA default: %1")
                        .arg(settingDisplayName(optionName, entry.value(QStringLiteral("value")).toString()));
                } else {
                    defaultDescription = tr("EA default: conditional");
                }
            } else if (!profileEntries.isEmpty()) {
                defaultDescription = tr("EA default: hardware / condition dependent");
            }

            auto* combo = new QComboBox(page);
            combo->addItem(tr("EA profile default — %1").arg(defaultDescription),
                           QString::fromLatin1(EaDefaultToken));

            QStringList tooltipLines;
            tooltipLines << tr("Profile: %1").arg(settingDisplayName(
                QStringLiteral("VisualQuality"), QLatin1Char('
                                         const QString& title,
                                         const QString& group,
                                         const QString& filePath,
                                         const QStringList& allowList,
                                         const QMap<QString, int>& enumConstants)
{
    const QString source = readTextFile(filePath);
    if (source.isEmpty()) return;

    const QMap<QString, SgrOption> options = parseOptions(source, enumConstants);
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    auto* page = new QWidget(scroll);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // Preserve the category order authored by the UI: the master VisualQuality
    // preset appears before the individual options it can supply defaults for.
    for (const QString& optionName : allowList) {
        const auto it = options.constFind(optionName);
        if (it == options.cend()) continue;

        const SgrOption& option = it.value();
        QString optionLabel = displayName(optionName);
        if (optionName == QStringLiteral("VisualQuality")) {
            optionLabel = tr("Graphics Quality preset");
        }
        const QString label = optionLabel + QStringLiteral("  [") + optionName + QStringLiteral("]");

        Control control;
        control.group = group;
        control.option = optionName;

        if (option.integer) {
            auto* edit = new QLineEdit(page);
            edit->setValidator(new QIntValidator(0, std::numeric_limits<int>::max(), edit));
            edit->setMaxLength(10);
            edit->setPlaceholderText(tr("EA / game default (unchanged)"));
            connect(edit, &QLineEdit::textEdited, this, [this](const QString&) { emit settingsChanged(); });
            edit->setToolTip(tr("EA SGR integer option: %1. Leave blank to avoid an override. "
                                "Options.ini values are imported only when they fit the supported integer range.")
                                 .arg(optionName));
            if (!option.defaultValue.isEmpty()) edit->setText(option.defaultValue);
            control.initialValue = option.defaultValue;
            control.integerEdit = edit;
            form->addRow(label + tr("  (integer)"), edit);
        } else {
            auto* combo = new QComboBox(page);
            combo->addItem(tr("EA / game default (unchanged)"), QString::fromLatin1(EaDefaultToken));
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { emit settingsChanged(); });

            QStringList tooltipLines;
            tooltipLines << tr("EA SGR option: %1").arg(it.key());
            for (const QString& token : option.values) {
                QString display = settingDisplayName(optionName, token);
                if (option.numericValues.contains(token)) {
                    const QString numericValue = option.numericValues.value(token);
                    display += tr("  (Options.ini: %1)").arg(numericValue);
                    tooltipLines << QStringLiteral("%1 = %2").arg(token, numericValue);
                }
                combo->addItem(display, token);
            }

            const QString initialValue = option.values.contains(option.defaultValue)
                ? option.defaultValue
                : QString::fromLatin1(EaDefaultToken);
            const int selected = combo->findData(initialValue);
            if (selected < 0) continue;
            combo->setCurrentIndex(selected);
            combo->setToolTip(tooltipLines.join(QLatin1Char('\n')));
            control.initialValue = initialValue;
            control.combo = combo;
            form->addRow(label, combo);
        }

        m_controls.append(control);
    }

    if (form->rowCount() == 0) {
        delete scroll;
        return;
    }
    scroll->setWidget(page);
    tabs->addTab(scroll, title);
}

QVariantMap Sims4SettingsWidget::settings() const
{
    QVariantMap result;
    QVariantMap graphics;
    QVariantMap common;
    QVariantMap qualityProfiles;

    for (const Control& control : m_controls) {
        QString selected;
        if (control.integerEdit) {
            selected = control.integerEdit->text().trimmed();
            if (selected.isEmpty() || selected == control.initialValue) continue;
        } else if (control.combo) {
            selected = control.combo->currentData().toString();
            if (selected == QString::fromLatin1(EaDefaultToken) || selected == control.initialValue) continue;
        } else {
            continue;
        }

        if (!control.profile.isEmpty()) {
            QVariantMap profileValues = qualityProfiles.value(control.profile).toMap();
            profileValues.insert(control.option, selected);
            qualityProfiles.insert(control.profile, profileValues);
        } else if (control.group == QStringLiteral("graphics")) {
            graphics.insert(control.option, selected);
        } else if (control.group == QStringLiteral("common")) {
            common.insert(control.option, selected);
        }
    }

    if (!graphics.isEmpty()) result.insert(QStringLiteral("graphics"), graphics);
    if (!common.isEmpty()) result.insert(QStringLiteral("common"), common);
    if (!qualityProfiles.isEmpty()) result.insert(QStringLiteral("qualityProfiles"), qualityProfiles);
    return result;
}

void Sims4SettingsWidget::setSettings(const QVariantMap& settings)
{
    const QVariantMap graphics = settings.value(QStringLiteral("graphics")).toMap();
    const QVariantMap common = settings.value(QStringLiteral("common")).toMap();
    const QVariantMap qualityProfiles = settings.value(QStringLiteral("qualityProfiles")).toMap();

    for (const Control& control : m_controls) {
        const QVariantMap group = !control.profile.isEmpty()
            ? qualityProfiles.value(control.profile).toMap()
            : (control.group == QStringLiteral("graphics") ? graphics : common);
        if (control.integerEdit) {
            const QSignalBlocker blocker(control.integerEdit);
            control.integerEdit->setText(control.initialValue);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            bool converted = false;
            const qlonglong numeric = value.toLongLong(&converted, 10);
            if (converted && numeric >= 0 && numeric <= std::numeric_limits<int>::max()) {
                control.integerEdit->setText(value);
            }
        } else if (control.combo) {
            const QSignalBlocker blocker(control.combo);
            const int initialIndex = control.combo->findData(control.initialValue);
            if (initialIndex >= 0) control.combo->setCurrentIndex(initialIndex);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            const int index = control.combo->findData(value);
            if (index >= 0) control.combo->setCurrentIndex(index);
        }
    }
}

#include "moc_sims4settings.cpp"
) + profileName));
            tooltipLines << tr("Option: %1").arg(optionName);
            tooltipLines << tr("The EA profile behavior is preserved unless you choose an explicit override.");
            for (const QVariant& rawEntry : profileEntries) {
                const QVariantMap entry = rawEntry.toMap();
                QString description = settingDisplayName(optionName, entry.value(QStringLiteral("value")).toString());
                const QString condition = entry.value(QStringLiteral("condition")).toString();
                if (!condition.isEmpty()) description += tr(" when %1").arg(condition);
                else description += tr(" (unconditional)");
                tooltipLines << description;
            }

            for (const QString& token : option.values) {
                QString display = settingDisplayName(optionName, token);
                if (option.numericValues.contains(token)) {
                    display += tr("  (Options.ini: %1)").arg(option.numericValues.value(token));
                }
                combo->addItem(display, token);
            }
            combo->setCurrentIndex(0);
            combo->setToolTip(tooltipLines.join(QLatin1Char('\n')));
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { emit settingsChanged(); });

            Control control;
            control.group = QStringLiteral("qualityProfiles");
            control.profile = profileName;
            control.option = optionName;
            control.initialValue = QString::fromLatin1(EaDefaultToken);
            control.combo = combo;
            m_controls.append(control);

            form->addRow(displayName(optionName) + QStringLiteral("  [") + optionName + QStringLiteral("]"),
                         combo);
        }

        if (form->rowCount() <= 1) {
            delete scroll;
            continue;
        }
        scroll->setWidget(page);
        profileTabs->addTab(scroll, settingDisplayName(
            QStringLiteral("VisualQuality"), QLatin1Char('
                                         const QString& title,
                                         const QString& group,
                                         const QString& filePath,
                                         const QStringList& allowList,
                                         const QMap<QString, int>& enumConstants)
{
    const QString source = readTextFile(filePath);
    if (source.isEmpty()) return;

    const QMap<QString, SgrOption> options = parseOptions(source, enumConstants);
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    auto* page = new QWidget(scroll);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // Preserve the category order authored by the UI: the master VisualQuality
    // preset appears before the individual options it can supply defaults for.
    for (const QString& optionName : allowList) {
        const auto it = options.constFind(optionName);
        if (it == options.cend()) continue;

        const SgrOption& option = it.value();
        QString optionLabel = displayName(optionName);
        if (optionName == QStringLiteral("VisualQuality")) {
            optionLabel = tr("Graphics Quality preset");
        }
        const QString label = optionLabel + QStringLiteral("  [") + optionName + QStringLiteral("]");

        Control control;
        control.group = group;
        control.option = optionName;

        if (option.integer) {
            auto* edit = new QLineEdit(page);
            edit->setValidator(new QIntValidator(0, std::numeric_limits<int>::max(), edit));
            edit->setMaxLength(10);
            edit->setPlaceholderText(tr("EA / game default (unchanged)"));
            connect(edit, &QLineEdit::textEdited, this, [this](const QString&) { emit settingsChanged(); });
            edit->setToolTip(tr("EA SGR integer option: %1. Leave blank to avoid an override. "
                                "Options.ini values are imported only when they fit the supported integer range.")
                                 .arg(optionName));
            if (!option.defaultValue.isEmpty()) edit->setText(option.defaultValue);
            control.initialValue = option.defaultValue;
            control.integerEdit = edit;
            form->addRow(label + tr("  (integer)"), edit);
        } else {
            auto* combo = new QComboBox(page);
            combo->addItem(tr("EA / game default (unchanged)"), QString::fromLatin1(EaDefaultToken));
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { emit settingsChanged(); });

            QStringList tooltipLines;
            tooltipLines << tr("EA SGR option: %1").arg(it.key());
            for (const QString& token : option.values) {
                QString display = settingDisplayName(optionName, token);
                if (option.numericValues.contains(token)) {
                    const QString numericValue = option.numericValues.value(token);
                    display += tr("  (Options.ini: %1)").arg(numericValue);
                    tooltipLines << QStringLiteral("%1 = %2").arg(token, numericValue);
                }
                combo->addItem(display, token);
            }

            const QString initialValue = option.values.contains(option.defaultValue)
                ? option.defaultValue
                : QString::fromLatin1(EaDefaultToken);
            const int selected = combo->findData(initialValue);
            if (selected < 0) continue;
            combo->setCurrentIndex(selected);
            combo->setToolTip(tooltipLines.join(QLatin1Char('\n')));
            control.initialValue = initialValue;
            control.combo = combo;
            form->addRow(label, combo);
        }

        m_controls.append(control);
    }

    if (form->rowCount() == 0) {
        delete scroll;
        return;
    }
    scroll->setWidget(page);
    tabs->addTab(scroll, title);
}

QVariantMap Sims4SettingsWidget::settings() const
{
    QVariantMap result;
    QVariantMap graphics;
    QVariantMap common;

    for (const Control& control : m_controls) {
        QString selected;
        if (control.integerEdit) {
            selected = control.integerEdit->text().trimmed();
            if (selected.isEmpty() || selected == control.initialValue) continue;
        } else if (control.combo) {
            selected = control.combo->currentData().toString();
            if (selected == QString::fromLatin1(EaDefaultToken) || selected == control.initialValue) continue;
        } else {
            continue;
        }

        if (control.group == QStringLiteral("graphics")) graphics.insert(control.option, selected);
        else if (control.group == QStringLiteral("common")) common.insert(control.option, selected);
    }

    if (!graphics.isEmpty()) result.insert(QStringLiteral("graphics"), graphics);
    if (!common.isEmpty()) result.insert(QStringLiteral("common"), common);
    return result;
}

void Sims4SettingsWidget::setSettings(const QVariantMap& settings)
{
    const QVariantMap graphics = settings.value(QStringLiteral("graphics")).toMap();
    const QVariantMap common = settings.value(QStringLiteral("common")).toMap();

    for (const Control& control : m_controls) {
        const QVariantMap group = control.group == QStringLiteral("graphics") ? graphics : common;
        if (control.integerEdit) {
            const QSignalBlocker blocker(control.integerEdit);
            control.integerEdit->setText(control.initialValue);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            bool converted = false;
            const qlonglong numeric = value.toLongLong(&converted, 10);
            if (converted && numeric >= 0 && numeric <= std::numeric_limits<int>::max()) {
                control.integerEdit->setText(value);
            }
        } else if (control.combo) {
            const QSignalBlocker blocker(control.combo);
            const int initialIndex = control.combo->findData(control.initialValue);
            if (initialIndex >= 0) control.combo->setCurrentIndex(initialIndex);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            const int index = control.combo->findData(value);
            if (index >= 0) control.combo->setCurrentIndex(index);
        }
    }
}

#include "moc_sims4settings.cpp"
) + profileName));
    }

    if (profileTabs->count() > 0) tabs->addTab(profileTabs, tr("Quality profiles"));
    else delete profileTabs;
}

void Sims4SettingsWidget::addOptionsPage(QTabWidget* tabs,
                                         const QString& title,
                                         const QString& group,
                                         const QString& filePath,
                                         const QStringList& allowList,
                                         const QMap<QString, int>& enumConstants)
{
    const QString source = readTextFile(filePath);
    if (source.isEmpty()) return;

    const QMap<QString, SgrOption> options = parseOptions(source, enumConstants);
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    auto* page = new QWidget(scroll);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // Preserve the category order authored by the UI: the master VisualQuality
    // preset appears before the individual options it can supply defaults for.
    for (const QString& optionName : allowList) {
        const auto it = options.constFind(optionName);
        if (it == options.cend()) continue;

        const SgrOption& option = it.value();
        QString optionLabel = displayName(optionName);
        if (optionName == QStringLiteral("VisualQuality")) {
            optionLabel = tr("Graphics Quality preset");
        }
        const QString label = optionLabel + QStringLiteral("  [") + optionName + QStringLiteral("]");

        Control control;
        control.group = group;
        control.option = optionName;

        if (option.integer) {
            auto* edit = new QLineEdit(page);
            edit->setValidator(new QIntValidator(0, std::numeric_limits<int>::max(), edit));
            edit->setMaxLength(10);
            edit->setPlaceholderText(tr("EA / game default (unchanged)"));
            connect(edit, &QLineEdit::textEdited, this, [this](const QString&) { emit settingsChanged(); });
            edit->setToolTip(tr("EA SGR integer option: %1. Leave blank to avoid an override. "
                                "Options.ini values are imported only when they fit the supported integer range.")
                                 .arg(optionName));
            if (!option.defaultValue.isEmpty()) edit->setText(option.defaultValue);
            control.initialValue = option.defaultValue;
            control.integerEdit = edit;
            form->addRow(label + tr("  (integer)"), edit);
        } else {
            auto* combo = new QComboBox(page);
            combo->addItem(tr("EA / game default (unchanged)"), QString::fromLatin1(EaDefaultToken));
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { emit settingsChanged(); });

            QStringList tooltipLines;
            tooltipLines << tr("EA SGR option: %1").arg(it.key());
            for (const QString& token : option.values) {
                QString display = settingDisplayName(optionName, token);
                if (option.numericValues.contains(token)) {
                    const QString numericValue = option.numericValues.value(token);
                    display += tr("  (Options.ini: %1)").arg(numericValue);
                    tooltipLines << QStringLiteral("%1 = %2").arg(token, numericValue);
                }
                combo->addItem(display, token);
            }

            const QString initialValue = option.values.contains(option.defaultValue)
                ? option.defaultValue
                : QString::fromLatin1(EaDefaultToken);
            const int selected = combo->findData(initialValue);
            if (selected < 0) continue;
            combo->setCurrentIndex(selected);
            combo->setToolTip(tooltipLines.join(QLatin1Char('\n')));
            control.initialValue = initialValue;
            control.combo = combo;
            form->addRow(label, combo);
        }

        m_controls.append(control);
    }

    if (form->rowCount() == 0) {
        delete scroll;
        return;
    }
    scroll->setWidget(page);
    tabs->addTab(scroll, title);
}

QVariantMap Sims4SettingsWidget::settings() const
{
    QVariantMap result;
    QVariantMap graphics;
    QVariantMap common;

    for (const Control& control : m_controls) {
        QString selected;
        if (control.integerEdit) {
            selected = control.integerEdit->text().trimmed();
            if (selected.isEmpty() || selected == control.initialValue) continue;
        } else if (control.combo) {
            selected = control.combo->currentData().toString();
            if (selected == QString::fromLatin1(EaDefaultToken) || selected == control.initialValue) continue;
        } else {
            continue;
        }

        if (control.group == QStringLiteral("graphics")) graphics.insert(control.option, selected);
        else if (control.group == QStringLiteral("common")) common.insert(control.option, selected);
    }

    if (!graphics.isEmpty()) result.insert(QStringLiteral("graphics"), graphics);
    if (!common.isEmpty()) result.insert(QStringLiteral("common"), common);
    return result;
}

void Sims4SettingsWidget::setSettings(const QVariantMap& settings)
{
    const QVariantMap graphics = settings.value(QStringLiteral("graphics")).toMap();
    const QVariantMap common = settings.value(QStringLiteral("common")).toMap();

    for (const Control& control : m_controls) {
        const QVariantMap group = control.group == QStringLiteral("graphics") ? graphics : common;
        if (control.integerEdit) {
            const QSignalBlocker blocker(control.integerEdit);
            control.integerEdit->setText(control.initialValue);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            bool converted = false;
            const qlonglong numeric = value.toLongLong(&converted, 10);
            if (converted && numeric >= 0 && numeric <= std::numeric_limits<int>::max()) {
                control.integerEdit->setText(value);
            }
        } else if (control.combo) {
            const QSignalBlocker blocker(control.combo);
            const int initialIndex = control.combo->findData(control.initialValue);
            if (initialIndex >= 0) control.combo->setCurrentIndex(initialIndex);
            if (!group.contains(control.option)) continue;

            const QString value = group.value(control.option).toString();
            const int index = control.combo->findData(value);
            if (index >= 0) control.combo->setCurrentIndex(index);
        }
    }
}

#include "moc_sims4settings.cpp"
