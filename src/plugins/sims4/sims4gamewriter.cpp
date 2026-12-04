#include "sims4gamewriter.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QDebug>
#include <QtCore/QIODevice>

#include "sims4settings.h"

Sims4GameWriter::Sims4GameWriter(QObject* parent)
    : QObject(parent), GameWriterInterface()
{
}

AbstractSettingsWidget* Sims4GameWriter::settingsWidget(DeviceModel* devices,
                                                        VideoCardDatabase* database,
                                                        QWidget* parent)
{
    Q_UNUSED(devices);
    Q_UNUSED(database);
    return new Sims4SettingsWidget(m_gameDirectory, parent);
}

QDir Sims4GameWriter::findGameDirectory() const
{
    QStringList candidates;
#ifdef Q_OS_WIN32
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    const QString programW6432 = qEnvironmentVariable("ProgramW6432");
    if (!programFiles.isEmpty()) candidates << QDir(programFiles).filePath("EA Games/The Sims 4");
    if (!programFiles.isEmpty()) candidates << QDir(programFiles).filePath("The Sims 4");
    if (!programFilesX86.isEmpty()) candidates << QDir(programFilesX86).filePath("Steam/steamapps/common/The Sims 4");
    if (!programFilesX86.isEmpty()) candidates << QDir(programFilesX86).filePath("EA Games/The Sims 4");
    if (!programW6432.isEmpty()) candidates << QDir(programW6432).filePath("EA Games/The Sims 4");

    // Steam can be installed outside Program Files and can use multiple library
    // drives. Resolve its registered roots and parse libraryfolders.vdf rather
    // than assuming the game lives on C:.
    QStringList steamRoots;
    const QStringList steamRegistryKeys = {
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Valve\\Steam"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Valve\\Steam")
    };
    for (const QString& key : steamRegistryKeys) {
        QSettings registry(key, QSettings::NativeFormat);
        const QStringList values = {
            registry.value(QStringLiteral("SteamPath")).toString(),
            registry.value(QStringLiteral("InstallPath")).toString()
        };
        for (QString root : values) {
            root = QDir::fromNativeSeparators(root.trimmed());
            if (!root.isEmpty() && !steamRoots.contains(root)) steamRoots.append(root);
        }
    }

    const QRegularExpression libraryPathRx(
        QStringLiteral("\\\"path\\\"\\s*\\\"((?:\\\\\\\\.|[^\\\"])*)\\\""));
    for (int i = 0; i < steamRoots.size(); ++i) {
        const QString root = steamRoots.at(i);
        const QString steamGame = QDir(root).filePath(QStringLiteral("steamapps/common/The Sims 4"));
        if (!candidates.contains(steamGame)) candidates.append(steamGame);

        QFile libraryFile(QDir(root).filePath(QStringLiteral("steamapps/libraryfolders.vdf")));
        if (!libraryFile.open(QIODevice::ReadOnly)) continue;
        const QString vdf = QString::fromUtf8(libraryFile.readAll());
        auto match = libraryPathRx.globalMatch(vdf);
        while (match.hasNext()) {
            QString libraryPath = match.next().captured(1);
            libraryPath.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
            libraryPath = QDir::fromNativeSeparators(libraryPath);
            if (!libraryPath.isEmpty() && !steamRoots.contains(libraryPath)) {
                steamRoots.append(libraryPath);
            }
        }
    }

    const QStringList registryKeys = {
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Maxis\\The Sims 4"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Maxis\\The Sims 4"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\EA Games\\The Sims 4"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Electronic Arts\\EA Games\\The Sims 4")
    };
    for (const QString& key : registryKeys) {
        QSettings registry(key, QSettings::NativeFormat);
        const QString installDir = registry.value(QStringLiteral("Install Dir"),
                                  registry.value(QStringLiteral("InstallDir"),
                                  registry.value(QStringLiteral("Install Location")))).toString();
        if (!installDir.isEmpty()) candidates.prepend(installDir);
    }
#endif
    for (const QString& candidate : candidates) {
        const QDir directory(candidate);
        const QFileInfo rules = rulesFileName(directory);
        const QFileInfo cards = databaseFileName(directory);
        const QFileInfo common(rules.dir().absoluteFilePath(QStringLiteral("Ts4CommonRules.sgr")));
        if (gameExecutable(directory).exists() && rules.isFile() && cards.isFile() && common.isFile()) return directory;
    }
    return QDir();
}

QFileInfo Sims4GameWriter::rulesFileName(const QDir& gameDirectory) const
{
    return QFileInfo(gameDirectory.absoluteFilePath(QStringLiteral("Game/Bin/GraphicsRules.sgr")));
}

QFileInfo Sims4GameWriter::databaseFileName(const QDir& gameDirectory) const
{
    return QFileInfo(gameDirectory.absoluteFilePath(QStringLiteral("Game/Bin/GraphicsCards.sgr")));
}

QFileInfo Sims4GameWriter::gameExecutable(const QDir& gameDirectory) const
{
    const QDir bin(gameDirectory.absoluteFilePath(QStringLiteral("Game/Bin")));
    const QFileInfo dx11(bin.filePath(QStringLiteral("TS4_x64.exe")));
    if (dx11.exists()) return dx11;
    return QFileInfo(bin.filePath(QStringLiteral("TS4_DX9_x64.exe")));
}

QDir Sims4GameWriter::deploymentDirectory(const QDir& gameDirectory) const
{
    Q_UNUSED(gameDirectory);
    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty()) documents = QDir::home().filePath(QStringLiteral("Documents"));
    return QDir(QDir(documents).filePath(QStringLiteral("Electronic Arts/The Sims 4/ConfigOverride")));
}

QByteArray Sims4GameWriter::readGameFile(const QString& name) const
{
    const QString path = rulesFileName(m_gameDirectory).dir().absoluteFilePath(name);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot read EA SGR file:" << path;
        return QByteArray();
    }
    return file.readAll();
}

QByteArray Sims4GameWriter::patchSetOptions(const QByteArray& source, const QVariantMap& values)
{
    if (values.isEmpty()) return source;

    const QString text = QString::fromUtf8(source);
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression optionRx(QStringLiteral("^\\s*option\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*$"));
    const QRegularExpression settingRx(QStringLiteral("^\\s*setting\\s+(\\S+)"));
    const QRegularExpression integerRx(QStringLiteral("^\\s*integer\\s+-?\\d+\\s*$"));
    const QRegularExpression integerValueRx(QStringLiteral("^-?\\d+$"));

    QList<QPair<QString, QString>> validated;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const QString optionName = it.key();
        const QString settingValue = it.value().toString();
        const bool isSettingToken = QRegularExpression(QStringLiteral("^\\$?[A-Za-z0-9_]+$")).match(settingValue).hasMatch();
        const bool isIntegerValue = integerValueRx.match(settingValue).hasMatch();
        if (!QRegularExpression(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$")).match(optionName).hasMatch() ||
            (!isSettingToken && !isIntegerValue)) {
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
            if (settingMatch.hasMatch() && settingMatch.captured(1) == settingValue) {
                valueAllowed = true;
            }
            if (integerRx.match(line).hasMatch()) integerOption = true;
            if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
                ++nestedIf;
            } else if (trimmed == QStringLiteral("endif") && nestedIf > 0) {
                --nestedIf;
            } else if (trimmed == QStringLiteral("end") && nestedIf == 0) {
                break;
            }
        }

        if (!optionFound || !(valueAllowed || (integerOption && isIntegerValue))) {
            qWarning() << "Rejected SGR override not present in an EA option/setting block:" << optionName << settingValue;
            continue;
        }
        validated.append(qMakePair(optionName, settingValue));
    }

    if (validated.isEmpty()) return source;

    // Append explicit overrides after the EA script's default and conditional
    // selections. Existing lines, comments, order, bytes and line endings remain intact.
    QByteArray output = source;
    const QByteArray newline = source.contains("\r\n") ? QByteArray("\r\n") : QByteArray("\n");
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

void Sims4GameWriter::write(const QVariantMap& settings, QIODevice* target)
{
    const QByteArray source = readGameFile(QStringLiteral("GraphicsRules.sgr"));
    if (source.isEmpty()) return;
    const QByteArray output = patchSetOptions(source, settings.value(QStringLiteral("graphics")).toMap());
    target->write(output);
}

QMap<QString, QByteArray> Sims4GameWriter::companionFiles(const QVariantMap& settings) const
{
    QMap<QString, QByteArray> result;
    const QByteArray source = readGameFile(QStringLiteral("Ts4CommonRules.sgr"));
    if (source.isEmpty()) return result;
    result.insert(QStringLiteral("Ts4CommonRules.sgr"),
                  patchSetOptions(source, settings.value(QStringLiteral("common")).toMap()));
    return result;
}

#include "moc_sims4gamewriter.cpp"
