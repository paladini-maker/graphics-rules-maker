#include "sgrutils.h"
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QPair>
#include <QtCore/QDebug>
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
}
