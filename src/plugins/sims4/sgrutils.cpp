#include "sgrutils.h"
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QPair>
#include <QtCore/QDebug>
#include <QtCore/QSet>
#include <QtCore/QPair>
#include <algorithm>
#include <limits>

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
    QStringList conditions;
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

        if (trimmed.startsWith(QStringLiteral("if ")) ||
            trimmed.startsWith(QStringLiteral("if("))) {
            conditions.append(trimmed.mid(2).trimmed());
            continue;
        }
        if (trimmed == QStringLiteral("else") && !conditions.isEmpty()) {
            conditions.last() = QStringLiteral("NOT (%1)").arg(conditions.last());
            continue;
        }
        if (trimmed.startsWith(QStringLiteral("elseif ")) && !conditions.isEmpty()) {
            conditions.last() = QStringLiteral("ELSEIF %1").arg(trimmed.mid(7).trimmed());
            continue;
        }
        if (trimmed == QStringLiteral("endif")) {
            if (!conditions.isEmpty()) conditions.removeLast();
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
        entry.insert(QStringLiteral("condition"), conditions.join(QStringLiteral(" AND ")));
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

}
