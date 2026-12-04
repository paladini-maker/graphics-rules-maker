#ifndef GRAPHICSRULESMAKER_SIMS4OPTIONSINI_H
#define GRAPHICSRULESMAKER_SIMS4OPTIONSINI_H

#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>

namespace Sims4OptionsIni {

struct OptionDefinition {
    QStringList settings;
    bool integer = false;
};

inline QMap<QString, OptionDefinition> parseOptionDefinitions(const QByteArray& source)
{
    const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\$?[A-Za-z0-9_]+)"));
    const QRegularExpression integerRx(QStringLiteral("^\\s*integer\\s+-?\\d+\\s*$"));

    QMap<QString, OptionDefinition> result;
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const auto optionMatch = optionRx.match(line);
        if (!optionMatch.hasMatch()) continue;

        const QString name = optionMatch.captured(1);
        OptionDefinition definition;
        int nestedIf = 0;
        for (int j = i + 1; j < lines.size(); ++j) {
            QString body = lines.at(j);
            if (body.endsWith(QLatin1Char('\r'))) body.chop(1);
            const QString trimmed = body.trimmed();

            const auto settingMatch = settingRx.match(body);
            if (settingMatch.hasMatch()) {
                const QString token = settingMatch.captured(1);
                if (!definition.settings.contains(token)) definition.settings.append(token);
            }
            if (integerRx.match(body).hasMatch()) definition.integer = true;

            if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
                ++nestedIf;
            } else if (trimmed == QStringLiteral("endif") && nestedIf > 0) {
                --nestedIf;
            } else if (trimmed == QStringLiteral("end") && nestedIf == 0) {
                i = j;
                break;
            }
        }

        if (!definition.settings.isEmpty() || definition.integer) {
            result.insert(name, definition);
        }
    }
    return result;
}

// Parse only literal, globally declared seti constants. Conflicting duplicate
// definitions are discarded so conditional/runtime-dependent values are never guessed.
inline QMap<QString, int> parseEnumConstants(const QByteArray& graphicsRules,
                                             const QByteArray& commonRules)
{
    const QRegularExpression setiRx(
        QStringLiteral("^\\s*seti\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+(-?\\d+)\\s*$"));

    QMap<QString, int> constants;
    QSet<QString> ambiguous;
    const QByteArray sources[] = {graphicsRules, commonRules};

    for (const QByteArray& source : sources) {
        const QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        int conditionalDepth = 0;
        for (QString line : lines) {
            if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
            const QString trimmed = line.trimmed();

            // Only global declarations define a stable Options.ini enum mapping.
            // Hardware-conditional seti assignments are deliberately ignored.
            if (conditionalDepth == 0) {
                const auto match = setiRx.match(line);
                if (match.hasMatch()) {
                    const QString name = match.captured(1);
                    bool converted = false;
                    const int value = match.captured(2).toInt(&converted, 10);
                    if (converted) {
                        if (constants.contains(name) && constants.value(name) != value) {
                            ambiguous.insert(name);
                            constants.remove(name);
                        } else if (!ambiguous.contains(name)) {
                            constants.insert(name, value);
                        }
                    }
                }
            }

            if (trimmed.startsWith(QStringLiteral("if ")) ||
                trimmed.startsWith(QStringLiteral("if("))) {
                ++conditionalDepth;
            } else if (trimmed == QStringLiteral("endif") && conditionalDepth > 0) {
                --conditionalDepth;
            }
        }
    }

    for (const QString& name : ambiguous) constants.remove(name);
    return constants;
}

// Returns token -> Options.ini numeric value only when that value identifies
// exactly one declared setting in the option. Tokens without a matching seti
// constant, and ambiguous numeric aliases, are deliberately omitted.
inline QMap<QString, QString> numericValuesForSettings(
    const QStringList& tokens,
    const QMap<QString, int>& constants)
{
    QMap<int, QStringList> tokensByValue;
    for (const QString& token : tokens) {
        QString identifier = token;
        if (identifier.startsWith(QLatin1Char('$'))) identifier.remove(0, 1);
        const auto found = constants.constFind(identifier);
        if (found != constants.cend()) tokensByValue[found.value()].append(token);
    }

    QMap<QString, QString> result;
    for (const QString& token : tokens) {
        QString identifier = token;
        if (identifier.startsWith(QLatin1Char('$'))) identifier.remove(0, 1);
        const auto found = constants.constFind(identifier);
        if (found == constants.cend()) continue;

        const QStringList aliases = tokensByValue.value(found.value());
        if (aliases.size() == 1 && aliases.first() == token) {
            result.insert(token, QString::number(found.value()));
        }
    }
    return result;
}

inline QMap<QString, QString> readOptionsSection(const QByteArray& optionsIni)
{
    const QStringList lines = QString::fromUtf8(optionsIni).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression entryRx(
        QStringLiteral("^\\s*([A-Za-z0-9_]+)\\s*=\\s*([^\\s;#]+)"));

    QMap<QString, QString> entries;
    bool inOptions = false;
    for (QString rawLine : lines) {
        if (rawLine.endsWith(QLatin1Char('\r'))) rawLine.chop(1);
        const QString line = rawLine.trimmed();

        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            inOptions = line.compare(QStringLiteral("[options]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inOptions || line.isEmpty() ||
            line.startsWith(QLatin1Char(';')) || line.startsWith(QLatin1Char('#'))) {
            continue;
        }

        const auto match = entryRx.match(line);
        if (match.hasMatch()) entries.insert(match.captured(1).toLower(), match.captured(2));
    }
    return entries;
}

inline QVariantMap importSettings(const QByteArray& optionsIni,
                                  const QByteArray& graphicsRules,
                                  const QByteArray& commonRules)
{
    const QMap<QString, QString> entries = readOptionsSection(optionsIni);
    if (entries.isEmpty()) return {};

    const QMap<QString, int> constants = parseEnumConstants(graphicsRules, commonRules);
    const QMap<QString, OptionDefinition> graphics = parseOptionDefinitions(graphicsRules);
    const QMap<QString, OptionDefinition> common = parseOptionDefinitions(commonRules);

    const QSet<QString> commonGraphicsAllowList = {
        QStringLiteral("TerrainSlopeScaling"),
        QStringLiteral("ForceDX9"),
        QStringLiteral("VerticalSync"),
        QStringLiteral("WindowedFullScreen"),
        QStringLiteral("FrameRateLimit"),
        QStringLiteral("DisableScreensaverInFullscreenMode")
    };

    QVariantMap graphicsValues;
    QVariantMap commonValues;

    const auto importDefinitions = [&entries, &constants](
        const QMap<QString, OptionDefinition>& definitions,
        QVariantMap& destination,
        const QSet<QString>* allowList) {
        for (auto it = definitions.cbegin(); it != definitions.cend(); ++it) {
            const QString& name = it.key();
            if (allowList && !allowList->contains(name)) continue;

            const QString key = name.toLower();
            const auto entry = entries.constFind(key);
            if (entry == entries.cend()) continue;

            bool converted = false;
            const qlonglong numeric = entry.value().toLongLong(&converted, 10);
            if (!converted || numeric < 0 || numeric > 2147483647LL) continue;

            if (it.value().integer) {
                destination.insert(name, QString::number(numeric));
                continue;
            }

            const QMap<QString, QString> tokenValues =
                numericValuesForSettings(it.value().settings, constants);
            const QString numericText = QString::number(numeric);
            QString matchedToken;
            int matchCount = 0;
            for (auto tokenIt = tokenValues.cbegin(); tokenIt != tokenValues.cend(); ++tokenIt) {
                if (tokenIt.value() == numericText) {
                    matchedToken = tokenIt.key();
                    ++matchCount;
                }
            }
            if (matchCount == 1) destination.insert(name, matchedToken);
        }
    };

    importDefinitions(graphics, graphicsValues, nullptr);
    importDefinitions(common, commonValues, &commonGraphicsAllowList);

    QVariantMap result;
    if (!graphicsValues.isEmpty()) result.insert(QStringLiteral("graphics"), graphicsValues);
    if (!commonValues.isEmpty()) result.insert(QStringLiteral("common"), commonValues);
    return result;
}

} // namespace Sims4OptionsIni

#endif // GRAPHICSRULESMAKER_SIMS4OPTIONSINI_H
