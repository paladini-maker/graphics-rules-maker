#include "sims4settings.h"

#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
#include <QtCore/QVariantMap>
#include <QtCore/QSignalBlocker>
#include <QtCore/QMap>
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
    QString defaultValue;
    bool integer = false;
};

static QString readTextFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(file.readAll());
}

static QMap<QString, SgrOption> parseOptions(const QString& source)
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
}

Sims4SettingsWidget::Sims4SettingsWidget(const QDir& gameDirectory, QWidget* parent)
    : AbstractSettingsWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    auto* intro = new QLabel(
        tr("Controls are generated from the installed EA SGR option blocks. "
           "Dropdowns expose declared settings; integer fields write raw non-negative SGR values. "
           "Leave an integer field blank to preserve the EA/game default and its conditional logic."),
        this);
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto* tabs = new QTabWidget(this);
    root->addWidget(tabs, 1);

    const QDir binDirectory(gameDirectory.absoluteFilePath(QStringLiteral("Game/Bin")));
    addOptionsPage(tabs, tr("Graphics"), QStringLiteral("graphics"),
                   binDirectory.filePath(QStringLiteral("GraphicsRules.sgr")));
    addOptionsPage(tabs, tr("Display and engine"), QStringLiteral("common"),
                   binDirectory.filePath(QStringLiteral("Ts4CommonRules.sgr")),
                   QStringList() << QStringLiteral("TerrainSlopeScaling")
                                 << QStringLiteral("ForceDX9")
                                 << QStringLiteral("VerticalSync")
                                 << QStringLiteral("WindowedFullScreen")
                                 << QStringLiteral("FrameRateLimit")
                                 << QStringLiteral("DisableScreensaverInFullscreenMode"));

    if (m_controls.isEmpty()) {
        auto* warning = new QLabel(tr("No editable EA SGR options were found. Verify the selected game folder and its Game/Bin files."), this);
        warning->setWordWrap(true);
        root->addWidget(warning);
    }
}

void Sims4SettingsWidget::addOptionsPage(QTabWidget* tabs,
                                         const QString& title,
                                         const QString& group,
                                         const QString& filePath,
                                         const QStringList& allowList)
{
    const QString source = readTextFile(filePath);
    if (source.isEmpty()) return;

    const QMap<QString, SgrOption> options = parseOptions(source);
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    auto* page = new QWidget(scroll);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    for (auto it = options.cbegin(); it != options.cend(); ++it) {
        if (!allowList.isEmpty() && !allowList.contains(it.key())) continue;

        const SgrOption& option = it.value();
        const QString label = displayName(it.key()) + QStringLiteral("  [") + it.key() + QStringLiteral("]");

        Control control;
        control.group = group;
        control.option = it.key();

        if (option.integer) {
            auto* edit = new QLineEdit(page);
            edit->setValidator(new QIntValidator(0, std::numeric_limits<int>::max(), edit));
            edit->setPlaceholderText(tr("EA / game default (unchanged)"));
            connect(edit, &QLineEdit::textEdited, this, [this](const QString&) { emit settingsChanged(); });
            edit->setToolTip(tr("EA SGR integer option: %1. Leave blank to avoid an override.").arg(it.key()));
            if (!option.defaultValue.isEmpty()) edit->setText(option.defaultValue);
            control.initialValue = option.defaultValue;
            control.integerEdit = edit;
            form->addRow(label + tr("  (integer)"), edit);
        } else {
            auto* combo = new QComboBox(page);
            combo->addItem(tr("EA / game default (unchanged)"), QString::fromLatin1(EaDefaultToken));
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int) { emit settingsChanged(); });
            for (const QString& token : option.values) {
                QString display = token;
                if (display.startsWith(QLatin1Char('$'))) display.remove(0, 1);
                combo->addItem(display, token);
            }

            const QString initialValue = option.values.contains(option.defaultValue)
                ? option.defaultValue
                : QString::fromLatin1(EaDefaultToken);
            const int selected = combo->findData(initialValue);
            if (selected < 0) continue;
            combo->setCurrentIndex(selected);
            combo->setToolTip(tr("EA SGR option: %1").arg(it.key()));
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
