#include "graphicsruleswriter.h"

#include <QtDebug>
#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>

#include "gamewriterfactory.h"
#include "gamewriterinterface.h"

GraphicsRulesWriter::GraphicsRulesWriter(GameWriterFactory* factory, VideoCardDatabase* cardDatabase, QObject* parent)
    : QObject(parent)
    , m_plugin(nullptr)
    , m_factory(factory)
    , m_cardDatabase(cardDatabase)
    , m_gamePath()
{
}

GraphicsRulesWriter::~GraphicsRulesWriter()
{
}

GameWriterInterface* GraphicsRulesWriter::plugin() const
{
    return m_plugin;
}

bool GraphicsRulesWriter::loadPlugin(const QString& gameId)
{
    auto result = m_factory->plugin(gameId);
    if (result != nullptr) {
        m_plugin = result;
        m_plugin->setGameDirectory(m_gamePath);
        loadSettings();
        emit pluginLoaded(gameId);
        return true;
    }
    return false;
}

VideoCardDatabase* GraphicsRulesWriter::videoCardDatabase() const
{
    return m_cardDatabase;
}


QDir GraphicsRulesWriter::gamePath() const
{
    return m_gamePath;
}

void GraphicsRulesWriter::setGamePath(const QDir& path)
{
    if (path != m_gamePath) {
        m_gamePath = path;

        if (m_plugin) {
            m_plugin->setGameDirectory(m_gamePath);
            if (m_plugin->supportsVideoCardDatabase()) {
                m_cardDatabase->loadFrom(m_plugin->databaseFileName(m_gamePath).filePath());
            }
        }

        emit gamePathChanged(m_gamePath);
    }
}

QVariantMap GraphicsRulesWriter::currentSettings() const
{
    return m_currentSettings;
}

void GraphicsRulesWriter::loadSettings()
{
    if (m_plugin == nullptr) {
        return;
    }

    QSettings s;
    QVariantMap map;
    s.beginGroup(m_plugin->id());
    map = recursiveLoadSettings(&s);
    s.endGroup();

    // Special treatment for the installation (game) path
    if (map.contains("path")) {
        auto gameDir = map["path"].toString();
        qDebug() << "Use path from saved settings:" << gameDir;
        setGamePath(gameDir);
        map.remove("path");
    }
    else {
        // Auto-locate game
        qDebug() << "Locate game";
        setGamePath(m_plugin->findGameDirectory());
    }

    m_currentSettings = map;
    emit currentSettingsChanged(m_currentSettings);
}

QVariantMap GraphicsRulesWriter::recursiveLoadSettings(QSettings* settings)
{
    QVariantMap result;

    for(const auto& item: settings->childKeys()) {
        result[item] = settings->value(item);
    }

    for(const auto& group: settings->childGroups()) {
        settings->beginGroup(group);
        result[group] = recursiveLoadSettings(settings);
        settings->endGroup();
    }

    return result;
}

void GraphicsRulesWriter::saveSettings(const QVariantMap& settings)
{
    if (m_plugin == nullptr) {
        return;
    }

    m_currentSettings = settings;

    auto persistSettings = settings;
    persistSettings["path"] = QDir::toNativeSeparators(m_gamePath.absolutePath()); // force this, regardless of input

    QSettings s;
    s.beginGroup(m_plugin->id());
    recursiveSaveSettings(persistSettings, &s);
    s.endGroup();

    emit currentSettingsChanged(m_currentSettings);
}

void GraphicsRulesWriter::recursiveSaveSettings(const QVariantMap& map, QSettings* settings) const
{
    for (auto item = map.cbegin(); item != map.cend(); ++item) {
        auto& key = item.key();
        auto& value = item.value();

#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
        if (value.typeId() == QMetaType::QVariantMap) {
#else
        if (value.type() == QVariant::Map) {
#endif
            settings->beginGroup(key);
            recursiveSaveSettings(value.toMap(), settings);
            settings->endGroup();
        }
        else {
            settings->setValue(key, value);
        }
    }
}
bool GraphicsRulesWriter::createBackups()
{
    if (!m_plugin) return false;
    return backupTo(m_plugin->deploymentDirectory(m_gamePath));
}

bool GraphicsRulesWriter::createBackupsAt(const QDir& destination)
{
    if (!m_plugin) return false;
    return backupTo(destination);
}

bool GraphicsRulesWriter::backupTo(const QDir& destinationDirectory)
{
    if (!m_plugin) return false;
    if (!destinationDirectory.exists() && !QDir().mkpath(destinationDirectory.absolutePath())) return false;

    const auto backupOne = [](const QString& sourcePath, const QString& destinationPath) {
        const QString backupPath = destinationPath + QStringLiteral(".bak");
        if (QFileInfo::exists(backupPath)) return true;
        const QString source = QFileInfo::exists(destinationPath) ? destinationPath : sourcePath;
        if (!QFileInfo::exists(source)) return false;
        return QFile::copy(source, backupPath);
    };

    const QFileInfo rulesSource = m_plugin->rulesFileName(m_gamePath);
    const QString rulesTarget = destinationDirectory.absoluteFilePath(m_plugin->rulesFileName());
    bool ok = backupOne(rulesSource.absoluteFilePath(), rulesTarget);

    if (m_plugin->supportsVideoCardDatabase()) {
        const QFileInfo cardsSource = m_plugin->databaseFileName(m_gamePath);
        const QString cardsTarget = destinationDirectory.absoluteFilePath(m_plugin->databaseFileName());
        ok = backupOne(cardsSource.absoluteFilePath(), cardsTarget) && ok;
    }

    const QDir sourceRulesDirectory = rulesSource.dir();
    for (const QString& companion : m_plugin->companionFileNames()) {
        const QString sourcePath = sourceRulesDirectory.absoluteFilePath(companion);
        const QString targetPath = destinationDirectory.absoluteFilePath(companion);
        ok = backupOne(sourcePath, targetPath) && ok;
    }

    qDebug() << "- Backups in" << destinationDirectory.absolutePath() << (ok ? "ready" : "incomplete");
    return ok;
}

bool GraphicsRulesWriter::writeFiles(const QVariantMap& settings)
{
    if (!m_plugin) return false;
    const QDir destination = m_plugin->deploymentDirectory(gamePath());
    if (!destination.exists() && !QDir().mkpath(destination.absolutePath())) return false;
    saveSettings(settings);
    return writeFilesTo(destination, destination, settings);
}

bool GraphicsRulesWriter::writeFiles(const QDir& destination, const QVariantMap& settings)
{
    if (!destination.exists() && !QDir().mkpath(destination.absolutePath())) return false;
    return writeFilesTo(destination, destination, settings);
}

bool GraphicsRulesWriter::writeFilesTo(const QDir& graphicsRulesDestinationDir, const QDir& videoCardsDestinationDir, const QVariantMap& settings)
{
    if (!m_plugin) return false;

    const auto writeAtomically = [](const QString& path, const QByteArray& bytes) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return false;
        if (file.write(bytes) != bytes.size()) {
            file.cancelWriting();
            return false;
        }
        return file.commit();
    };

    if (!graphicsRulesDestinationDir.exists() && !QDir().mkpath(graphicsRulesDestinationDir.absolutePath())) return false;

    QByteArray rulesBytes;
    QBuffer rulesBuffer(&rulesBytes);
    if (!rulesBuffer.open(QIODevice::WriteOnly)) return false;
    m_plugin->write(settings, &rulesBuffer);
    rulesBuffer.close();
    if (rulesBytes.isEmpty()) {
        qWarning() << "Plugin produced an empty Graphics Rules file; refusing to write.";
        return false;
    }

    const QMap<QString, QByteArray> companions = m_plugin->companionFiles(settings);
    for (const QString& requiredName : m_plugin->companionFileNames()) {
        if (!companions.contains(requiredName) || companions.value(requiredName).isEmpty()) {
            qWarning() << "Required companion SGR missing or empty:" << requiredName;
            return false;
        }
    }

    QMap<QString, QByteArray> outputs;
    outputs.insert(graphicsRulesDestinationDir.absoluteFilePath(m_plugin->rulesFileName()), rulesBytes);
    for (auto it = companions.cbegin(); it != companions.cend(); ++it) {
        outputs.insert(graphicsRulesDestinationDir.absoluteFilePath(it.key()), it.value());
    }

    if (m_plugin->supportsVideoCardDatabase()) {
        if (!videoCardsDestinationDir.exists() && !QDir().mkpath(videoCardsDestinationDir.absolutePath())) return false;
        QByteArray cardsBytes;
        QBuffer cardsBuffer(&cardsBytes);
        if (!cardsBuffer.open(QIODevice::WriteOnly)) return false;
        m_cardDatabase->write(&cardsBuffer);
        cardsBuffer.close();
        outputs.insert(videoCardsDestinationDir.absoluteFilePath(m_plugin->databaseFileName()), cardsBytes);
    }

    // Snapshot all destinations before changing any of them. If one file fails,
    // previously committed files are restored or removed as appropriate.
    QMap<QString, bool> existed;
    QMap<QString, QByteArray> originals;
    for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
        const bool fileExists = QFileInfo::exists(it.key());
        existed.insert(it.key(), fileExists);
        if (fileExists) {
            QFile existing(it.key());
            if (!existing.open(QIODevice::ReadOnly)) return false;
            originals.insert(it.key(), existing.readAll());
        }
    }

    QStringList committed;
    for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
        if (writeAtomically(it.key(), it.value())) {
            committed.append(it.key());
            continue;
        }

        qWarning() << "Commit failed; rolling back the SGR file set:" << it.key();
        for (auto rollback = committed.crbegin(); rollback != committed.crend(); ++rollback) {
            if (existed.value(*rollback)) writeAtomically(*rollback, originals.value(*rollback));
            else QFile::remove(*rollback);
        }
        return false;
    }

    return true;
}

#include "moc_graphicsruleswriter.cpp"
