#ifndef SIMS4GAMEWRITER_H
#define SIMS4GAMEWRITER_H

#include <QtCore/QObject>
#include "graphicsrulesmaker/gamewriterinterface.h"

class Sims4GameWriter : public QObject, public GameWriterInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simsnetwork.GameWriterInterface")
    Q_INTERFACES(GameWriterInterface)

public:
    explicit Sims4GameWriter(QObject* parent = nullptr);

    QString id() const override { return QStringLiteral("sims4"); }
    QString displayName() const override { return tr("The Sims 4"); }

    AbstractSettingsWidget* settingsWidget(DeviceModel* devices,
                                           VideoCardDatabase* database,
                                           QWidget* parent = nullptr) override;

    QDir findGameDirectory() const override;

    QString rulesFileName() const override { return QStringLiteral("GraphicsRules.sgr"); }
    QFileInfo rulesFileName(const QDir& gameDirectory) const override;

    QString databaseFileName() const override { return QStringLiteral("GraphicsCards.sgr"); }
    QFileInfo databaseFileName(const QDir& gameDirectory) const override;

    QString gameExecutable() const override { return QStringLiteral("TS4_x64.exe"); }
    QFileInfo gameExecutable(const QDir& gameDirectory) const override;

    void write(const QVariantMap& settings, QIODevice* target) override;

    bool supportsVideoCardDatabase() const override { return false; }
    void setGameDirectory(const QDir& gameDirectory) override { m_gameDirectory = gameDirectory; }
    QDir deploymentDirectory(const QDir& gameDirectory) const override;
    QStringList companionFileNames() const override { return QStringList() << QStringLiteral("Ts4CommonRules.sgr"); }
    QMap<QString, QByteArray> companionFiles(const QVariantMap& settings) const override;

private:
    QDir m_gameDirectory;

    static QByteArray patchSetOptions(const QByteArray& source, const QVariantMap& values);
    QByteArray readGameFile(const QString& name) const;
};

#endif // SIMS4GAMEWRITER_H
