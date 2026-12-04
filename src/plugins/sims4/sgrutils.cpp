#include "sgrutils.h"
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QDebug>
#include <QtCore/QSet>
#include <QtCore/QPair>
#include <QtCore/QCryptographicHash>
#include <QtCore/QVector>
#include <QtCore/QVariantList>
#include <algorithm>
#include <limits>


namespace {
struct SgrConditionFrame {
    QStringList previousBranches;
    QString currentBranch;
};

class SgrConditionStack
{
public:
    static QString expressionAfterKeyword(const QString& line)
    {
        QString value = line.trimmed();
        if (value.startsWith(QStringLiteral("elseif"))) value = value.mid(6).trimmed();
        else if (value.startsWith(QStringLiteral("if"))) value = value.mid(2).trimmed();
        return value;
    }

    void begin(const QString& expression)
    {
        SgrConditionFrame frame;
        frame.previousBranches.append(expression);
        frame.currentBranch = expression;
        m_frames.append(frame);
    }

    void nextElseIf(const QString& expression)
    {
        if (m_frames.isEmpty()) return;
        SgrConditionFrame& frame = m_frames.last();
        const QString prior = frame.previousBranches.join(QStringLiteral(") or ("));
        frame.currentBranch = QStringLiteral("not ((%1)) and (%2)").arg(prior, expression);
        frame.previousBranches.append(expression);
    }

    void nextElse()
    {
        if (m_frames.isEmpty()) return;
        SgrConditionFrame& frame = m_frames.last();
        const QString prior = frame.previousBranches.join(QStringLiteral(") or ("));
        frame.currentBranch = QStringLiteral("not ((%1))").arg(prior);
    }

    void end()
    {
        if (!m_frames.isEmpty()) m_frames.removeLast();
    }

    bool isEmpty() const { return m_frames.isEmpty(); }

    QString expression() const
    {
        QStringList parts;
        for (const SgrConditionFrame& frame : m_frames) {
            if (!frame.currentBranch.isEmpty()) parts.append(QStringLiteral("(%1)").arg(frame.currentBranch));
        }
        return parts.join(QStringLiteral(" and "));
    }

private:
    QVector<SgrConditionFrame> m_frames;
};

static bool isIfLine(const QString& trimmed)
{
    return trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("));
}

static bool isElseIfLine(const QString& trimmed)
{
    return trimmed.startsWith(QStringLiteral("elseif ")) || trimmed.startsWith(QStringLiteral("elseif("));
}

static QString combineSgrConditions(const QString& outer, const QString& inner)
{
    if (outer.isEmpty()) return inner;
    if (inner.isEmpty()) return outer;
    return QStringLiteral("(%1) and (%2)").arg(outer, inner);
}

static QString qualityProfilePropertyId(const QString& profile,
                                        const QString& option,
                                        const QString& setting,
                                        const QString& property,
                                        const QString& profileCondition,
                                        const QString& propertyCondition,
                                        int occurrence)
{
    const QString material = QStringList{
        profile, option, setting, property, profileCondition, propertyCondition,
        QString::number(occurrence)
    }.join(QChar(0x1f));
    return QString::fromLatin1(
        QCryptographicHash::hash(material.toUtf8(), QCryptographicHash::Sha1).toHex());
}

struct SgrPropertyDefinition {
    QString option;
    QString setting;
    QString group;
    QString property;
    QString value;
    QString condition;
    int line = 0;
};

static QMap<QString, QMap<QString, QVariantList>> parseSgrPropertyDefinitions(
    const QByteArray& graphicsRules,
    const QByteArray& commonRules)
{
    QMap<QString, QMap<QString, QVariantList>> result;
    const QByteArray sources[] = {graphicsRules, commonRules};
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));
    const QRegularExpression propertyRx(
        QStringLiteral("^\\s*prop\\s+(\\S+)\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+(.+?)\\s*$"));

    for (const QByteArray& source : sources) {
        const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        QString activeOption;
        QString activeSetting;
        SgrConditionStack conditions;
        bool inOption = false;

        for (int i = 0; i < lines.size(); ++i) {
            QString line = lines.at(i);
            if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
            const QString trimmed = line.trimmed();

            if (!inOption) {
                const auto optionMatch = optionRx.match(line);
                if (!optionMatch.hasMatch()) continue;
                activeOption = optionMatch.captured(1);
                activeSetting.clear();
                conditions = SgrConditionStack();
                inOption = true;
                continue;
            }

            if (isIfLine(trimmed)) {
                conditions.begin(SgrConditionStack::expressionAfterKeyword(trimmed));
                continue;
            }
            if (isElseIfLine(trimmed)) {
                conditions.nextElseIf(SgrConditionStack::expressionAfterKeyword(trimmed));
                continue;
            }
            if (trimmed == QStringLiteral("else")) {
                conditions.nextElse();
                continue;
            }
            if (trimmed == QStringLiteral("endif")) {
                conditions.end();
                continue;
            }

            if (conditions.isEmpty()) {
                const auto settingMatch = settingRx.match(line);
                if (settingMatch.hasMatch()) {
                    activeSetting = settingMatch.captured(1);
                    if (activeSetting.startsWith(QLatin1Char('$'))) activeSetting.remove(0, 1);
                    continue;
                }
                if (trimmed == QStringLiteral("end")) {
                    inOption = false;
                    activeOption.clear();
                    activeSetting.clear();
                    continue;
                }
            }

            if (activeSetting.isEmpty()) continue;
            const auto propertyMatch = propertyRx.match(line);
            if (!propertyMatch.hasMatch()) continue;

            QVariantMap property;
            property.insert(QStringLiteral("option"), activeOption);
            property.insert(QStringLiteral("setting"), activeSetting);
            property.insert(QStringLiteral("group"), propertyMatch.captured(1));
            property.insert(QStringLiteral("property"), propertyMatch.captured(2));
            property.insert(QStringLiteral("value"), propertyMatch.captured(3));
            property.insert(QStringLiteral("condition"), conditions.expression());
            property.insert(QStringLiteral("line"), i + 1);
            QVariantList entries = result[activeOption][activeSetting].toList();
            entries.append(property);
            result[activeOption].insert(activeSetting, entries);
        }
    }

    return result;
}
}

namespace Sims4Sgr {
QByteArray patchSetOptions(const QByteArray& source, const QVariantMap& values)
{
    if (values.isEmpty()) return source;
    const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\S+)"));
    const QRegularExpression integerRx(QStringLiteral("^\\s*integer\\s+-?\\d+\\s*$"));
    const QRegularExpression integerValueRx(QStringLiteral("^\\d+$"));
    const QRegularExpression optionNameRx(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    const QRegularExpression settingTokenRx(QStringLiteral("^\\$?[A-Za-z0-9_]+$"));
    QList<QPair<QString, QString>> validated;

    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const QString optionName = it.key();
        const QString settingValue = it.value().toString();
        const bool isSettingToken = settingTokenRx.match(settingValue).hasMatch();
        const bool isIntegerValue = integerValueRx.match(settingValue).hasMatch();
        if (!optionNameRx.match(optionName).hasMatch() || (!isSettingToken && !isIntegerValue)) {
            qWarning() << "Rejected malformed SGR option override:" << optionName;
            continue;
        }

        bool optionFound = false;
        bool valueAllowed = false;
        bool integerOption = false;
        int nestedIf = 0;
        for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
            QString line = lines.at(lineIndex);
            if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
            const auto optionMatch = optionRx.match(line);
            if (!optionFound) {
                if (!optionMatch.hasMatch() || optionMatch.captured(1) != optionName) continue;
                optionFound = true;
                continue;
            }
            const QString trimmed = line.trimmed();
            const auto settingMatch = settingRx.match(line);
            if (settingMatch.hasMatch() && settingMatch.captured(1) == settingValue) valueAllowed = true;
            if (integerRx.match(line).hasMatch()) integerOption = true;
            if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
                ++nestedIf;
            } else if (trimmed == QStringLiteral("endif") && nestedIf > 0) {
                --nestedIf;
            } else if (trimmed == QStringLiteral("end") && nestedIf == 0) {
                break;
            }
        }

        bool integerInRange = false;
        if (isIntegerValue) {
            bool converted = false;
            const qlonglong numeric = settingValue.toLongLong(&converted, 10);
            integerInRange = converted && numeric >= 0 && numeric <= std::numeric_limits<int>::max();
        }
        if (!optionFound || !(valueAllowed || (integerOption && isIntegerValue && integerInRange))) {
            qWarning() << "Rejected SGR override outside a valid EA option/setting block:"
                       << optionName << settingValue;
            continue;
        }
        validated.append(qMakePair(optionName, settingValue));
    }

    if (validated.isEmpty()) return source;

    // A VisualQuality preset supplies baseline optionProp values. Emit it
    // before the per-option controls so explicit granular overrides win.
    std::stable_sort(validated.begin(), validated.end(),
        [](const QPair<QString, QString>& left, const QPair<QString, QString>& right) {
            return left.first == QStringLiteral("VisualQuality") &&
                   right.first != QStringLiteral("VisualQuality");
        });
    const QByteArray newline = source.contains("\r\n") ? QByteArray("\r\n") : QByteArray("\n");
    QByteArray output = source;
    if (!output.isEmpty() && !output.endsWith("\n")) output.append(newline);
    for (const auto& item : validated) {
        output.append("setOption ");
        output.append(item.first.toUtf8());
        output.append(' ');
        output.append(item.second.toUtf8());
        output.append(newline);
    }
    return output;
}

QVariantMap parseQualityProfiles(const QByteArray& source)
{
    const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+VisualQuality\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));
    const QRegularExpression optionPropRx(
        QStringLiteral("^\\s*optionProp\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));

    int optionStart = -1;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (optionRx.match(line).hasMatch()) {
            optionStart = i;
            break;
        }
    }
    if (optionStart < 0) return {};

    QVariantMap profiles;
    QVariantMap currentOptions;
    QString currentProfile;
    SgrConditionStack conditions;
    int mappingOrder = 0;

    const auto flushProfile = [&]() {
        if (!currentProfile.isEmpty()) {
            profiles.insert(currentProfile, currentOptions);
            currentProfile.clear();
            currentOptions.clear();
        }
    };

    for (int i = optionStart + 1; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();

        if (isIfLine(trimmed)) {
            conditions.begin(SgrConditionStack::expressionAfterKeyword(trimmed));
            continue;
        }
        if (isElseIfLine(trimmed)) {
            conditions.nextElseIf(SgrConditionStack::expressionAfterKeyword(trimmed));
            continue;
        }
        if (trimmed == QStringLiteral("else")) {
            conditions.nextElse();
            continue;
        }
        if (trimmed == QStringLiteral("endif")) {
            conditions.end();
            continue;
        }

        if (conditions.isEmpty()) {
            const auto settingMatch = settingRx.match(line);
            if (settingMatch.hasMatch()) {
                flushProfile();
                currentProfile = settingMatch.captured(1);
                if (currentProfile.startsWith(QLatin1Char('$'))) currentProfile.remove(0, 1);
                continue;
            }
            if (trimmed == QStringLiteral("end")) {
                flushProfile();
                break;
            }
        }

        if (currentProfile.isEmpty()) continue;
        const auto propertyMatch = optionPropRx.match(line);
        if (!propertyMatch.hasMatch()) continue;

        QVariantMap entry;
        entry.insert(QStringLiteral("value"), propertyMatch.captured(2));
        entry.insert(QStringLiteral("condition"), conditions.expression());
        entry.insert(QStringLiteral("order"), mappingOrder++);
        QVariantList entries = currentOptions.value(propertyMatch.captured(1)).toList();
        entries.append(entry);
        currentOptions.insert(propertyMatch.captured(1), entries);
    }

    return profiles;
}

QByteArray patchQualityProfiles(const QByteArray& source,
                                const QVariantMap& overrides,
                                const QByteArray& commonRules)
{
    if (source.isEmpty() || overrides.isEmpty()) return source;

    const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));
    const QRegularExpression optionPropRx(
        QStringLiteral("^\\s*optionProp\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));
    const QRegularExpression ifRx(QStringLiteral("^if(?:\\s|\\()"));
    const QRegularExpression optionNameRx(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    const QRegularExpression settingTokenRx(QStringLiteral("^\\$?[A-Za-z0-9_]+$"));

    const QVariantMap declaredProfiles = parseQualityProfiles(source);
    if (declaredProfiles.isEmpty()) return source;

    // Collect valid setting tokens per SGR option. This keeps a profile edit
    // from introducing a value that EA does not declare for that option.
    QMap<QString, QSet<QString>> allowedValues;
    QString currentOption;
    int optionDepth = 0;
    QByteArray optionSources = source;
    if (!commonRules.isEmpty()) optionSources.append("\n").append(commonRules);
    const QStringList optionLines = QString::fromUtf8(optionSources).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    for (int i = 0; i < optionLines.size(); ++i) {
        QString line = optionLines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        const auto optionMatch = optionRx.match(line);
        if (optionMatch.hasMatch() && optionDepth == 0) {
            currentOption = optionMatch.captured(1);
            optionDepth = 1;
            continue;
        }
        if (optionDepth == 0) continue;
        const auto settingMatch = settingRx.match(line);
        if (settingMatch.hasMatch()) allowedValues[currentOption].insert(settingMatch.captured(1));
        if (ifRx.match(trimmed).hasMatch()) {
            ++optionDepth;
        } else if (trimmed == QStringLiteral("endif") && optionDepth > 1) {
            --optionDepth;
        } else if (trimmed == QStringLiteral("end") && optionDepth == 1) {
            optionDepth = 0;
            currentOption.clear();
        }
    }

    // Locate the six profile bodies inside option VisualQuality. The insertion
    // point is after all EA branches in that profile, so an explicit edit wins
    // without deleting EA's VRAM-dependent logic.
    int visualQualityStart = -1;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const auto match = optionRx.match(line);
        if (match.hasMatch() && match.captured(1) == QStringLiteral("VisualQuality")) {
            visualQualityStart = i;
            break;
        }
    }
    if (visualQualityStart < 0) return source;

    QMap<QString, QPair<int, int>> profileRanges;
    QString activeProfile;
    int activeStart = -1;
    int conditionalDepth = 0;
    for (int i = visualQualityStart + 1; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();

        if (ifRx.match(trimmed).hasMatch()) {
            ++conditionalDepth;
            continue;
        }
        if (trimmed == QStringLiteral("endif") && conditionalDepth > 0) {
            --conditionalDepth;
            continue;
        }
        if (conditionalDepth == 0) {
            const auto settingMatch = settingRx.match(line);
            if (settingMatch.hasMatch()) {
                if (!activeProfile.isEmpty()) profileRanges.insert(activeProfile, qMakePair(activeStart, i));
                activeProfile = settingMatch.captured(1);
                if (activeProfile.startsWith(QLatin1Char('$'))) activeProfile.remove(0, 1);
                activeStart = i;
                continue;
            }
            if (trimmed == QStringLiteral("end")) {
                if (!activeProfile.isEmpty()) profileRanges.insert(activeProfile, qMakePair(activeStart, i));
                break;
            }
        }
    }

    const bool crlf = source.contains("\r\n");
    QMap<int, QStringList> insertions;
    for (auto profileIt = overrides.cbegin(); profileIt != overrides.cend(); ++profileIt) {
        const QString profileName = profileIt.key();
        const auto range = profileRanges.constFind(profileName);
        if (!declaredProfiles.contains(profileName) || range == profileRanges.cend()) continue;

        QString profileLine = lines.at(range.value().first);
        if (profileLine.endsWith(QLatin1Char('\r'))) profileLine.chop(1);
        const QRegularExpression indentRx(QStringLiteral("^(\\s*)"));
        const QString indent = indentRx.match(profileLine).captured(1) + QStringLiteral("    ");

        const QVariantMap profileValues = profileIt.value().toMap();
        for (auto valueIt = profileValues.cbegin(); valueIt != profileValues.cend(); ++valueIt) {
            const QString optionName = valueIt.key();
            const QString settingValue = valueIt.value().toString();
            if (!optionNameRx.match(optionName).hasMatch() ||
                !settingTokenRx.match(settingValue).hasMatch() ||
                !allowedValues.value(optionName).contains(settingValue)) {
                qWarning() << "Rejected invalid Sims 4 VisualQuality profile override:"
                           << profileName << optionName << settingValue;
                continue;
            }
            QString outputLine = indent + QStringLiteral("optionProp %1 %2").arg(optionName, settingValue);
            if (crlf) outputLine.append(QLatin1Char('\r'));
            insertions[range.value().second].append(outputLine);
        }
    }

    if (insertions.isEmpty()) return source;

    QStringList outputLines;
    outputLines.reserve(lines.size() + 16);
    for (int i = 0; i < lines.size(); ++i) {
        const QStringList added = insertions.value(i);
        for (const QString& addedLine : added) outputLines.append(addedLine);
        outputLines.append(lines.at(i));
    }
    return outputLines.join(QLatin1Char('\n')).toUtf8();
}


QVariantMap parseQualityProfileProperties(const QByteArray& source,
                                          const QByteArray& commonRules,
                                          bool includeAllPossibleSettings)
{
    const QVariantMap profileMappings = parseQualityProfiles(source);
    if (profileMappings.isEmpty()) return {};

    const QMap<QString, QMap<QString, QVariantList>> definitions =
        parseSgrPropertyDefinitions(source, commonRules);

    const QStringList profileOrder = {
        QStringLiteral("VisualQualityCustom"),
        QStringLiteral("VisualQualityLow"),
        QStringLiteral("VisualQualityLowMedium"),
        QStringLiteral("VisualQualityMedium"),
        QStringLiteral("VisualQualityHigh"),
        QStringLiteral("visualQualityUltra")
    };

    QStringList allQualityOptions;
    for (int i = 1; i < profileOrder.size(); ++i) {
        const QVariantMap mapping = profileMappings.value(profileOrder.at(i)).toMap();
        for (auto optionIt = mapping.cbegin(); optionIt != mapping.cend(); ++optionIt) {
            if (!allQualityOptions.contains(optionIt.key())) allQualityOptions.append(optionIt.key());
        }
    }

    QVariantMap result;
    for (const QString& profileName : profileOrder) {
        if (!profileMappings.contains(profileName)) continue;
        const QVariantMap profileMap = profileMappings.value(profileName).toMap();

        struct MappingRecord {
            QString option;
            QString setting;
            QString condition;
            int order = 0;
        };

        QList<MappingRecord> mappings;
        for (const QString& optionName : allQualityOptions) {
            const QVariantList rawEntries = profileMap.value(optionName).toList();
            QList<MappingRecord> entries;
            for (const QVariant& rawEntry : rawEntries) {
                const QVariantMap entry = rawEntry.toMap();
                QString setting = entry.value(QStringLiteral("value")).toString();
                if (setting.startsWith(QLatin1Char('$'))) setting.remove(0, 1);
                entries.append({optionName, setting,
                                entry.value(QStringLiteral("condition")).toString(),
                                entry.value(QStringLiteral("order")).toInt()});
            }

            // A later unconditional optionProp is an explicit profile override
            // and supersedes the original conditional EA mapping for this option.
            if (!entries.isEmpty()) {
                int lastUnconditional = -1;
                for (int i = 0; i < entries.size(); ++i) {
                    if (entries.at(i).condition.isEmpty()) lastUnconditional = i;
                }
                if (lastUnconditional >= 0) {
                    if (!includeAllPossibleSettings) {
                        mappings.append(entries.at(lastUnconditional));
                    } else {
                        mappings.append(entries.at(lastUnconditional));
                    }
                } else if (!includeAllPossibleSettings) {
                    for (const MappingRecord& entry : entries) mappings.append(entry);
                } else {
                    for (const MappingRecord& entry : entries) mappings.append(entry);
                }
            }

            if (includeAllPossibleSettings) {
                const auto optionDefinition = definitions.constFind(optionName);
                if (optionDefinition == definitions.cend()) continue;

                for (auto settingIt = optionDefinition.value().cbegin();
                     settingIt != optionDefinition.value().cend(); ++settingIt) {
                    bool alreadyMapped = false;
                    for (const MappingRecord& entry : entries) {
                        if (entry.setting == settingIt.key()) {
                            alreadyMapped = true;
                            break;
                        }
                    }

                    if (!alreadyMapped) {
                        mappings.append({optionName, settingIt.key(), QString(), 100000 + static_cast<int>(mappings.size())});
                    } else {
                        // The current EA mapping may be conditional. Add a
                        // second, unconditional row so a manual selector override
                        // can edit the same token without inheriting that branch.
                        bool hasConditionalEntry = false;
                        for (const MappingRecord& entry : entries) {
                            if (entry.setting == settingIt.key() && !entry.condition.isEmpty()) {
                                hasConditionalEntry = true;
                            }
                        }
                        if (hasConditionalEntry) {
                            mappings.append({optionName, settingIt.key(), QString(), 100000 + static_cast<int>(mappings.size())});
                        }
                    }
                }
            }
        }

        std::stable_sort(mappings.begin(), mappings.end(),
            [](const MappingRecord& left, const MappingRecord& right) {
                return left.order < right.order;
            });

        QVariantList propertyRows;
        QMap<QString, int> occurrences;
        int rowOrder = 0;
        for (const MappingRecord& mapping : mappings) {
            const auto optionDefinition = definitions.constFind(mapping.option);
            if (optionDefinition == definitions.cend()) continue;
            const auto settingDefinition = optionDefinition.value().constFind(mapping.setting);
            if (settingDefinition == optionDefinition.value().cend()) continue;

            const QVariantList properties = settingDefinition.value();
            for (const QVariant& rawProperty : properties) {
                const QVariantMap property = rawProperty.toMap();
                const QString propertyCondition = property.value(QStringLiteral("condition")).toString();
                const QString propertyName = property.value(QStringLiteral("property")).toString();
                const QString group = property.value(QStringLiteral("group")).toString();
                const QString occurrenceMaterial =
                    mapping.option + QLatin1Char('|') + mapping.setting + QLatin1Char('|') +
                    propertyName + QLatin1Char('|') + mapping.condition + QLatin1Char('|') +
                    propertyCondition;
                const int occurrence = occurrences.value(occurrenceMaterial, 0);
                occurrences.insert(occurrenceMaterial, occurrence + 1);

                QVariantMap row;
                row.insert(QStringLiteral("id"),
                           qualityProfilePropertyId(profileName, mapping.option, mapping.setting,
                                                     propertyName, mapping.condition,
                                                     propertyCondition, occurrence));
                row.insert(QStringLiteral("profile"), profileName);
                row.insert(QStringLiteral("sourceOption"), mapping.option);
                row.insert(QStringLiteral("sourceSetting"), mapping.setting);
                row.insert(QStringLiteral("group"), group);
                row.insert(QStringLiteral("property"), propertyName);
                row.insert(QStringLiteral("value"), property.value(QStringLiteral("value")).toString());
                row.insert(QStringLiteral("profileCondition"), mapping.condition);
                row.insert(QStringLiteral("propertyCondition"), propertyCondition);
                row.insert(QStringLiteral("condition"),
                           combineSgrConditions(mapping.condition, propertyCondition));
                row.insert(QStringLiteral("order"), rowOrder++);
                row.insert(QStringLiteral("sourceLine"), property.value(QStringLiteral("line")).toInt());
                propertyRows.append(row);
            }
        }

        result.insert(profileName, propertyRows);
    }

    return result;
}

QByteArray patchQualityProfileProperties(const QByteArray& source,
                                         const QVariantMap& overrides,
                                         const QByteArray& commonRules)
{
    if (source.isEmpty() || overrides.isEmpty()) return source;

    const QVariantMap parsedProfiles = parseQualityProfiles(source);
    if (parsedProfiles.isEmpty()) return source;

    const QVariantMap parsedProperties = parseQualityProfileProperties(source, commonRules, false);
    if (parsedProperties.isEmpty()) return source;

    const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\$?[A-Za-z0-9_]+)\\s*$"));
    const QRegularExpression ifRx(QStringLiteral("^if(?:\\s|\\()"));
    const QRegularExpression identifierRx(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    const QRegularExpression groupRx(QStringLiteral("^\\$[A-Za-z_][A-Za-z0-9_]*$"));
    const QRegularExpression simpleValueRx(
        QStringLiteral("^[A-Za-z0-9_.$,+*/() <>=!&|\\-]+$"));
    const QRegularExpression quotedValueRx(QStringLiteral("^\"[^\"\\r\\n]*\"$"));

    // Only single-line literal values are accepted. Expressions, identifiers,
    // numbers, booleans, CSV strings and quoted literals are supported; comments
    // and line breaks are rejected so profile data cannot inject SGR commands.
    const auto safeValue = [&simpleValueRx, &quotedValueRx](const QString& value) {
        const QString trimmed = value.trimmed();
        if (trimmed.isEmpty() || trimmed.contains(QLatin1Char('\r')) ||
            trimmed.contains(QLatin1Char('\n')) || trimmed.contains(QLatin1Char(';')) ||
            trimmed.contains(QLatin1Char('#'))) return false;
        return simpleValueRx.match(trimmed).hasMatch() || quotedValueRx.match(trimmed).hasMatch();
    };

    int visualQualityStart = -1;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const auto match = optionRx.match(line);
        if (match.hasMatch() && match.captured(1) == QStringLiteral("VisualQuality")) {
            visualQualityStart = i;
            break;
        }
    }
    if (visualQualityStart < 0) return source;

    QMap<QString, QPair<int, int>> profileRanges;
    QString activeProfile;
    int activeStart = -1;
    int conditionalDepth = 0;
    for (int i = visualQualityStart + 1; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();

        if (ifRx.match(trimmed).hasMatch()) {
            ++conditionalDepth;
            continue;
        }
        if (trimmed == QStringLiteral("endif") && conditionalDepth > 0) {
            --conditionalDepth;
            continue;
        }
        if (conditionalDepth == 0) {
            const auto settingMatch = settingRx.match(line);
            if (settingMatch.hasMatch()) {
                if (!activeProfile.isEmpty()) profileRanges.insert(activeProfile, qMakePair(activeStart, i));
                activeProfile = settingMatch.captured(1);
                if (activeProfile.startsWith(QLatin1Char('$'))) activeProfile.remove(0, 1);
                activeStart = i;
                continue;
            }
            if (trimmed == QStringLiteral("end")) {
                if (!activeProfile.isEmpty()) profileRanges.insert(activeProfile, qMakePair(activeStart, i));
                break;
            }
        }
    }

    const bool crlf = source.contains("\r\n");
    QMap<int, QStringList> insertions;
    for (auto profileIt = overrides.cbegin(); profileIt != overrides.cend(); ++profileIt) {
        const QString profileName = profileIt.key();
        if (!parsedProfiles.contains(profileName)) continue;
        const auto range = profileRanges.constFind(profileName);
        if (range == profileRanges.cend()) continue;

        QMap<QString, QVariantMap> knownRows;
        const QVariantList rows = parsedProperties.value(profileName).toList();
        for (const QVariant& rawRow : rows) {
            const QVariantMap row = rawRow.toMap();
            knownRows.insert(row.value(QStringLiteral("id")).toString(), row);
        }

        struct PendingOverride {
            int order = 0;
            QVariantMap row;
            QString value;
        };
        QList<PendingOverride> pending;

        const QVariantList requested = profileIt.value().toList();
        for (const QVariant& rawOverride : requested) {
            const QVariantMap requestedMap = rawOverride.toMap();
            const QString id = requestedMap.value(QStringLiteral("id")).toString();
            const auto rowIt = knownRows.constFind(id);
            const QString value = requestedMap.value(QStringLiteral("value")).toString().trimmed();
            if (rowIt == knownRows.cend() || !safeValue(value)) continue;

            const QString group = rowIt.value().value(QStringLiteral("group")).toString();
            const QString property = rowIt.value().value(QStringLiteral("property")).toString();
            if (!groupRx.match(group).hasMatch() || !identifierRx.match(property).hasMatch()) continue;

            PendingOverride entry;
            entry.order = rowIt.value().value(QStringLiteral("order")).toInt();
            entry.row = rowIt.value();
            entry.value = value;
            pending.append(entry);
        }

        std::stable_sort(pending.begin(), pending.end(),
            [](const PendingOverride& left, const PendingOverride& right) {
                return left.order < right.order;
            });

        QString profileLine = lines.at(range.value().first);
        if (profileLine.endsWith(QLatin1Char('\r'))) profileLine.chop(1);
        const QRegularExpression indentRx(QStringLiteral("^(\\s*)"));
        const QString indent = indentRx.match(profileLine).captured(1) + QStringLiteral("    ");

        for (const PendingOverride& entry : pending) {
            const QString group = entry.row.value(QStringLiteral("group")).toString();
            const QString property = entry.row.value(QStringLiteral("property")).toString();
            const QString condition = entry.row.value(QStringLiteral("condition")).toString();

            if (condition.isEmpty()) {
                QString line = indent + QStringLiteral("prop %1 %2 %3").arg(group, property, entry.value);
                if (crlf) line.append(QLatin1Char('\r'));
                insertions[range.value().second].append(line);
            } else {
                QString ifLine = indent + QStringLiteral("if (%1)").arg(condition);
                QString propLine = indent + QStringLiteral("    prop %1 %2 %3").arg(group, property, entry.value);
                QString endifLine = indent + QStringLiteral("endif");
                if (crlf) {
                    ifLine.append(QLatin1Char('\r'));
                    propLine.append(QLatin1Char('\r'));
                    endifLine.append(QLatin1Char('\r'));
                }
                insertions[range.value().second].append(ifLine);
                insertions[range.value().second].append(propLine);
                insertions[range.value().second].append(endifLine);
            }
        }
    }

    if (insertions.isEmpty()) return source;

    QStringList outputLines;
    outputLines.reserve(lines.size() + 64);
    for (int i = 0; i < lines.size(); ++i) {
        const QStringList added = insertions.value(i);
        for (const QString& addedLine : added) outputLines.append(addedLine);
        outputLines.append(lines.at(i));
    }
    return outputLines.join(QLatin1Char('\n')).toUtf8();
}

}
