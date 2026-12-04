#ifndef SIMS4SETTINGS_H
#define SIMS4SETTINGS_H

#include "graphicsrulesmaker/abstractsettingswidget.h"

#include <QtCore/QDir>
#include <QtCore/QList>

class QComboBox;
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
        QString option;
        QString initialValue;
        QComboBox* combo = nullptr;
    };

    QList<Control> m_controls;

    void addOptionsPage(QTabWidget* tabs,
                        const QString& title,
                        const QString& group,
                        const QString& filePath,
                        const QStringList& allowList = QStringList());
};

#endif // SIMS4SETTINGS_H
