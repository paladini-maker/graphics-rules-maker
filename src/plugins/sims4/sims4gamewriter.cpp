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
        if (gameExecutable(directory).exists() && rulesFileName(directory).isFile()) return directory;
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

    QStringList lines = QString::fromUtf8(source).split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QRegularExpression setOptionRx(QStringLiteral("^(\\s*setOption\\s+([A-Za-z_][A-Za-z0-9_]*)\\s+)(\\S+)(.*)$"));
    int conditionalDepth = 0;
    QSet<QString> patched;
    for (QString& line : lines) {
        const bool hasCarriageReturn = line.endsWith(QLatin1Char('\r'));
        QString parseLine = line;
        if (hasCarriageReturn) parseLine.chop(1);
        const QString trimmed = parseLine.trimmed();
        const auto match = setOptionRx.match(parseLine);
        if (conditionalDepth == 0 && match.hasMatch()) {
            const QString name = match.captured(2);
            if (values.contains(name) && !patched.contains(name)) {
                line = match.captured(1) + values.value(name).toString() + match.captured(4)
                     + (hasCarriageReturn ? QStringLiteral("\r") : QString());
                patched.insert(name);
            }
        }
        if (trimmed.startsWith(QStringLiteral("if ")) || trimmed.startsWith(QStringLiteral("if("))) {
            ++conditionalDepth;
        } else if (trimmed == QStringLiteral("endif") && conditionalDepth > 0) {
            --conditionalDepth;
        }
    }
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (!patched.contains(it.key())) {
            qWarning() << "Ignoring unknown or non-default SGR option; no top-level setOption found:" << it.key();
        }
    }
    return lines.join(QLatin1Char('\n')).toUtf8();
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
