#include "sims4gamewriter.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QDebug>
#include <QtCore/QIODevice>

#include "sims4settings.h"
#include "sgrutils.h"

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
        QStringLiteral("\"path\"\\s*\"([^\"]+)\""));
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

    const QDir electronicArts(QDir(documents).filePath(QStringLiteral("Electronic Arts")));
    QString selectedUserDataPath;
    int selectedScore = -1;
    QDateTime selectedOptionsModified;

    // User-data folder names are localized (for example, "The Sims 4" or
    // "Los Sims 4"). A Config.log marker is conclusive; the known Sims 4
    // folder name also lets us find a new profile before Options.ini exists.
    if (electronicArts.exists()) {
        const QStringList folders = electronicArts.entryList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& folderName : folders) {
            const QDir candidate(electronicArts.filePath(folderName));
            const QFileInfo optionsFile(candidate.filePath(QStringLiteral("Options.ini")));
            const bool hasOptionsFile = optionsFile.isFile();

            bool confirmedSims4 = false;
            QFile configLog(candidate.filePath(QStringLiteral("Config.log")));
            if (configLog.open(QIODevice::ReadOnly)) {
                const QByteArray header = configLog.read(2048);
                confirmedSims4 = header.contains("Name:") &&
                    (header.contains("Sims4") || header.contains("The Sims 4"));
            }

            const QString normalizedName = folderName.toLower();
            const bool knownSims4FolderName =
                normalizedName.contains(QStringLiteral("sims 4")) ||
                normalizedName.contains(QStringLiteral("sims4"));
            if (!confirmedSims4 && !knownSims4FolderName) continue;

            const bool hasConfigOverride =
                QDir(candidate.filePath(QStringLiteral("ConfigOverride"))).exists();
            const int candidateScore = (confirmedSims4 ? 4 : 0) +
                                       (hasOptionsFile ? 2 : 0) +
                                       (hasConfigOverride ? 1 : 0);
            const QDateTime optionsModified = hasOptionsFile
                ? optionsFile.lastModified() : QDateTime();

            if (selectedUserDataPath.isEmpty() ||
                candidateScore > selectedScore ||
                (candidateScore == selectedScore &&
                 optionsModified > selectedOptionsModified)) {
                selectedUserDataPath = candidate.absolutePath();
                selectedScore = candidateScore;
                selectedOptionsModified = optionsModified;
            }
        }
    }
    if (selectedUserDataPath.isEmpty()) {
        // Fresh installs may not have an Options.ini or Config.log yet.
        selectedUserDataPath = QDir(documents).filePath(
            QStringLiteral("Electronic Arts/The Sims 4"));
    }
    return QDir(QDir(selectedUserDataPath).filePath(QStringLiteral("ConfigOverride")));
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
    return Sims4Sgr::patchSetOptions(source, values);
}

void Sims4GameWriter::write(const QVariantMap& settings, QIODevice* target)
{
    const QByteArray source = readGameFile(QStringLiteral("GraphicsRules.sgr"));
    if (source.isEmpty()) return;
    const QByteArray commonRules = readGameFile(QStringLiteral("Ts4CommonRules.sgr"));
    const QByteArray profilePatched = Sims4Sgr::patchQualityProfiles(
        source, settings.value(QStringLiteral("qualityProfiles")).toMap(), commonRules);
    const QByteArray propertyPatched = Sims4Sgr::patchQualityProfileProperties(
        profilePatched, settings.value(QStringLiteral("qualityProfileProperties")).toMap(), commonRules);
    const QByteArray output = patchSetOptions(propertyPatched, settings.value(QStringLiteral("graphics")).toMap());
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
