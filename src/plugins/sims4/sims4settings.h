#ifndef SIMS4SETTINGS_H
#define SIMS4SETTINGS_H

#include "graphicsrulesmaker/abstractsettingswidget.h"

#include <QtCore/QDir>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QStringList>

class QComboBox;
class QLineEdit;
class QTabWidget;

class Sims4SettingsWidget : public AbstractSettingsWidget
{
    Q_OBJECT

public:
    explicit Sims4SettingsWidget(const QDir& gameDirectory, QWidget* parent = nullptr);

    QVariantMap settings() const override;
    void setSettings(const QVariantMap& settings) override;

private:
    struct Control {
        QString group;
        QString profile;
        QString option;
        QString propertyId;
        QString initialValue;
        QComboBox* combo = nullptr;
        QLineEdit* integerEdit = nullptr;
        QLineEdit* propertyEdit = nullptr;
    };

    QList<Control> m_controls;

    void addQualityProfilesPage(QTabWidget* tabs,
                                const QByteArray& graphicsRules,
                                const QByteArray& commonRules,
                                const QMap<QString, int>& enumConstants);
    void addOptionsPage(QTabWidget* tabs,
                        const QString& title,
                        const QString& group,
                        const QString& filePath,
                        const QStringList& allowList,
                        const QMap<QString, int>& enumConstants);
};

#endif // SIMS4SETTINGS_H
