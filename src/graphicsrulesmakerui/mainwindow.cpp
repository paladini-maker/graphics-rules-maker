/*
 * Graphics Rules Maker
 * Copyright (C) 2014-2021 Wouter Haffmans <wouter@simply-life.net>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QtWidgets/QApplication>
#include <QtWidgets/QListView>
#include <QtCore/QBuffer>
#include <QtCore/QDateTime>
#include <QtCore/QSettings>
#include <QtCore/QDebug>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QStandardPaths>
#include <QtCore/QMap>
#include <QtCore/QFile>
#include <QAction>
#include <QtWidgets/QMenu>
#include <limits>
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QCompleter>
#include <QtGui/QDesktopServices>
#if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
    #include <QtGui/QFileSystemModel>
#else
    #include <QtWidgets/QFileSystemModel>
#endif

#include "graphicsrulesmaker/abstractsettingswidget.h"
#include "graphicsrulesmaker/devicemodel.h"
#include "graphicsrulesmaker/videocarddatabase.h"
#include "graphicsrulesmaker/gamewriterinterface.h"
#include "graphicsrulesmaker/gamewriterfactory.h"
#include "graphicsrulesmaker/graphicsruleswriter.h"
#include "graphicsrulesmaker/graphicsrulesmaker_config.h"

#include "manualsaveconfirmationbox.h"
#include "aboutdialog.h"

MainWindow::MainWindow(DeviceModel* model, GameWriterFactory *gamePlugins, GraphicsRulesWriter *graphicsRulesWriter)
    : QMainWindow(0, Qt::Window | Qt::WindowMinMaxButtonsHint | Qt::WindowContextHelpButtonHint | Qt::WindowCloseButtonHint | Qt::WindowSystemMenuHint)
    , ui(new Ui::MainWindow)
    , m_model(model)
    , m_gamePlugins(gamePlugins)
    , m_currentGameSettingsWidget(nullptr)
    , m_graphicsRulesWriter(graphicsRulesWriter)
    , m_initializing(true)
    , m_undoAction(nullptr)
    , m_redoAction(nullptr)
{
    ui->setupUi(this);

    QMenu* sims4Menu = ui->menubar->addMenu(tr("&The Sims 4"));
    m_undoAction = sims4Menu->addAction(tr("Undo graphics change"));
    m_redoAction = sims4Menu->addAction(tr("Redo graphics change"));
    sims4Menu->addSeparator();
    sims4Menu->addAction(tr("Import current Options.ini..."), this, &MainWindow::importOptionsIni);
    sims4Menu->addSeparator();
    sims4Menu->addAction(tr("Save graphics profile..."), this, &MainWindow::saveProfile);
    sims4Menu->addAction(tr("Load graphics profile..."), this, &MainWindow::loadProfile);
    connect(m_undoAction, &QAction::triggered, this, &MainWindow::undoSettings);
    connect(m_redoAction, &QAction::triggered, this, &MainWindow::redoSettings);
    updateHistoryActions();

    connect(ui->deviceSelect, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::selectCard);
    connect(ui->mainTabs, &QTabWidget::currentChanged, this, &MainWindow::tabOpen);
    connect(ui->gameSelect, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::selectGame);
    connect(ui->gamePath, &QLineEdit::textChanged, m_graphicsRulesWriter, [this](const QString& newPath) {
        if (!newPath.isEmpty()) {
            m_graphicsRulesWriter->setGamePath(newPath);
        }
    });
    connect(m_graphicsRulesWriter, &GraphicsRulesWriter::gamePathChanged, ui->gamePath, [this](const QDir& dir) {
        if (!ui->gamePath->hasFocus()) {
            ui->gamePath->setText(QDir::toNativeSeparators(dir.absolutePath()));
        }
    });
    connect(m_graphicsRulesWriter, &GraphicsRulesWriter::gamePathChanged, this, &MainWindow::locateGameFiles);
    connect(m_graphicsRulesWriter, &GraphicsRulesWriter::currentSettingsChanged, this, &MainWindow::loadWidgetSettings);

    connect(ui->browseFilesButton, &QPushButton::clicked, this, &MainWindow::browseGame);
    connect(ui->saveAll, &QPushButton::clicked, this, &MainWindow::save);
    connect(ui->graphicsRulesSave, &QPushButton::clicked, this, &MainWindow::saveGraphicRules);
    connect(ui->videoCardsSave, &QPushButton::clicked, this, &MainWindow::saveVideoCards);
    connect(ui->cardInDb, &QLabel::linkActivated, this, &MainWindow::addDeviceLink);
    connect(m_graphicsRulesWriter->videoCardDatabase(), &VideoCardDatabase::rowsInserted, this, &MainWindow::updateDeviceStatus);
    connect(m_graphicsRulesWriter->videoCardDatabase(), &VideoCardDatabase::rowsRemoved, this, &MainWindow::updateDeviceStatus);
    connect(m_graphicsRulesWriter->videoCardDatabase(), &VideoCardDatabase::modelReset, this, &MainWindow::updateDeviceStatus);
    connect(ui->donateAction, &QAction::triggered, this, []() { QDesktopServices::openUrl(QUrl("https://www.simsnetwork.com/donate")); });
    connect(ui->aboutAction, &QAction::triggered, this, &MainWindow::about);
    connect(ui->locateGameAction, &QAction::triggered, this, &MainWindow::locateGame);
    connect(ui->locateGameButton, &QPushButton::clicked, ui->locateGameAction, &QAction::trigger);

    ui->deviceSelect->setModel(m_model);
    if (m_model->rowCount() > 0) {
        ui->deviceStack->setCurrentWidget(ui->deviceInfo);
    }
    else {
        ui->deviceStack->setCurrentWidget(ui->noDevicesWarning);
    }

    ui->videoCardsView->setModel(m_graphicsRulesWriter->videoCardDatabase());
    foreach(GameWriterInterface* plugin, m_gamePlugins->plugins()) {
        ui->gameSelect->addItem(plugin->displayName(), plugin->id());
    }

    QFileSystemModel *dirModel = new QFileSystemModel(this);
    dirModel->setOptions(QFileSystemModel::DontWatchForChanges);
    dirModel->setFilter(QDir::Dirs | QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Drives);
    dirModel->setRootPath(QString());
    QCompleter *completer = new QCompleter(dirModel, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    ui->gamePath->setCompleter(completer);

    // Restore state
    QSettings s;
    s.beginGroup("ui");
    restoreGeometry(s.value("window/geometry").toByteArray());
    restoreState(s.value("window/state").toByteArray());
    ui->videoCardsSplitter->restoreState(s.value("videocards/splitterstate").toByteArray());
    if (s.contains("videocards/treeviewheaderstate")) {
        ui->videoCardsView->header()->restoreState(s.value("videocards/treeviewheaderstate").toByteArray());
    }
    else {
        // Custom defaults not available in designer
        ui->videoCardsView->header()->resizeSection(0, 150);
        ui->videoCardsView->header()->resizeSection(1, 100);
        ui->videoCardsView->header()->resizeSection(2, 250);
        ui->videoCardsView->header()->resizeSection(3, 100);
    }
    int gameRow = 0;
    if (s.contains("game/id")) {
        QString gameId = s.value("game/id").toString();
        // Find index of previously selected game
        for (int i = 0; i < ui->gameSelect->count(); ++i) {
            if (ui->gameSelect->itemData(i).toString() == gameId) {
                gameRow = i;
                break;
            }
        }
    }
    this->ui->gameSelect->setCurrentIndex(gameRow); // Will call selectGame() slot
    qDebug() << "Selected game on index: " <<  this->ui->gameSelect->currentIndex();

    foreach(const QLocale &locale, appLocales()) {
        QString caption = QString("%1 (%2)").arg(
            QLocale::languageToString(locale.language()),
            locale.nativeLanguageName()
        );
        QAction *switchAction = ui->languageMenu->addAction(caption, this, SLOT(switchLocale()));
        switchAction->setData(locale);
    }

    qApp->installTranslator(&m_libraryTranslator);
    qApp->installTranslator(&m_uiTranslator);
    qApp->installTranslator(&m_pluginTranslator);
    setLocale(s.value("window/locale", QLocale(QLocale::English, QLocale::UnitedStates)).toLocale());

    // Finally - once - select the game with !m_initializing to load the plugin and widget
    m_initializing = false;
    selectGame(gameRow);
}

void MainWindow::selectCard(int row)
{
    if (row >= 0) {
        GraphicsDevice dev = m_model->device(row);
        ui->display->setText(dev.display);
        ui->deviceVendor->setText(formatId(dev.vendorId));
        ui->deviceId->setText(formatId(dev.deviceId));
        ui->driver->setText(dev.driver);
        ui->memory->setText(tr("%1 Mb").arg(dev.memory / (1024*1024)));
        ui->sharedMemory->setText(tr("%1 Mb").arg(dev.sharedMemory / (1024*1024)));
        updateDeviceStatus();
    }
}

void MainWindow::addDeviceLink(const QString& link)
{
    if (!m_graphicsRulesWriter->plugin() || !m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    static const QRegularExpression linkCheck("addcard\\?row=(\\d+)", QRegularExpression::NoPatternOption);
    auto linkMatch = linkCheck.match(link);
    if (linkMatch.hasMatch()) {
        // Row id is in cap(1) - we can convert because it's a \d+ match.
        int row = linkMatch.capturedView(1).toInt();
        GraphicsDevice dev = m_model->device(row);
        if (!m_graphicsRulesWriter->videoCardDatabase()->contains(dev.vendorId, dev.deviceId)) {
            m_graphicsRulesWriter->videoCardDatabase()->addDevice(dev.vendorId, dev.deviceId, dev.name);
        }
    }

    // Update UI again
    updateDeviceStatus();
}

void MainWindow::updateDeviceStatus()
{
    if (m_graphicsRulesWriter->plugin() && !m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    int row = ui->deviceSelect->currentIndex();
    qDebug() << "Update selected device status; selected row:" << row << "/" << m_model->rowCount();
    if (0 <= row && row < m_model->rowCount()) {
        GraphicsDevice dev = m_model->device(row);

        qDebug() << "- Querying video cards database";
        if (m_graphicsRulesWriter->videoCardDatabase()->contains(dev.vendorId, dev.deviceId)) {
            qDebug() << "- Card is in database";
            ui->cardInDb->setText("<font style=\"color: green\">" + tr("Yes") + "</font>");
        }
        else {
            qDebug() << "- Card is NOT in database";
            ui->cardInDb->setText("<font style=\"color: red\">" + tr("No") + "</font> "
                "<a href=\"addcard?row=" + QString::number(row) + "\">" +
                tr("Add now...") + "</a>"
            );
        }
    }
}

void MainWindow::browseGame()
{
    QString dir = QFileDialog::getExistingDirectory(
        this,
        tr("Find the installation path of %1").arg(m_graphicsRulesWriter->plugin()->displayName()),
        ui->gamePath->text()
    );

    if (!dir.isEmpty()) {
        ui->gamePath->setText(dir);
    }
}

void MainWindow::selectGame(int row)
{
    if (m_initializing) {
        return;
    }

    qDebug() << "Selected game @ index " << row;

    unloadWidget(); // Will save settings

    // Load plugin
    QString id = ui->gameSelect->currentData().toString();
    qDebug() << "- New id:" << id;
    m_graphicsRulesWriter->loadPlugin(id);
    if (!m_graphicsRulesWriter->plugin()) {
        return;
    }

    qDebug() << "- Locate game files";
    locateGameFiles(ui->gamePath->text());

    // Translation
    QString pluginFile = m_gamePlugins->translationFilename(id);
    QString pluginDir = m_gamePlugins->translationDirectory(id);
    QStringList dirs = QStringList() << pluginDir << translationDirectories();
    foreach(QString dir, dirs) {
        qDebug() << "Plugin translation loading attempt: " << pluginFile << " in " << dir << " locale " << QLocale::languageToString(m_locale.language());
        if (m_pluginTranslator.load(m_locale, pluginFile, "_", dir)) {
            break;
        }
    }

    // Set preview tab names
    int index = ui->mainTabs->indexOf(ui->graphicsRulesTab);
    ui->mainTabs->setTabText(index, tr("%1 Preview").arg(m_graphicsRulesWriter->plugin()->rulesFileName()));
    index = ui->mainTabs->indexOf(ui->videoCardsTab);
    ui->mainTabs->setTabVisible(index, m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase());
    ui->cardInDb->setVisible(m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase());
    ui->cardInDbLabel->setVisible(m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase());
    if (m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) {
        ui->mainTabs->setTabText(index, tr("%1 Preview").arg(m_graphicsRulesWriter->plugin()->databaseFileName()));
    }

    qDebug() << "- Load widget";
    loadWidget();
}

void MainWindow::loadWidget()
{
    qDebug() << "SETTING WIDGET";
    if (!m_graphicsRulesWriter->plugin()) {
        qDebug() << "No plugin loaded";
        return;
    }

    if (m_currentGameSettingsWidget != nullptr) {
        unloadWidget();
    }

    m_currentGameSettingsWidget = m_graphicsRulesWriter->plugin()->settingsWidget(m_model, m_graphicsRulesWriter->videoCardDatabase(), ui->settingsBox);
    connect(m_currentGameSettingsWidget, &AbstractSettingsWidget::settingsChanged,
            this, &MainWindow::recordSettingsChange);
    m_lastSettings = m_currentGameSettingsWidget->settings();
    m_undoStack.clear();
    m_redoStack.clear();
    updateHistoryActions();
    loadWidgetSettings();
    ui->settingsBox->layout()->addWidget(m_currentGameSettingsWidget);
}

void MainWindow::unloadWidget()
{
    if (m_currentGameSettingsWidget == nullptr) {
        return;
    }

    if (m_graphicsRulesWriter->plugin()) {
        saveWidgetSettings();
        qDebug() << "- Settings for" << m_graphicsRulesWriter->plugin()->id() << "saved";
    }

    ui->settingsBox->layout()->removeWidget(m_currentGameSettingsWidget);
    m_currentGameSettingsWidget->deleteLater();
    m_currentGameSettingsWidget = nullptr;
}

void MainWindow::locateGame()
{
    qDebug() << "Auto-locating game";
    QDir gameDir = m_graphicsRulesWriter->plugin()->findGameDirectory();
    if (gameDir != QDir()) {
        m_graphicsRulesWriter->setGamePath(gameDir);
    }
    else {
        QMessageBox::critical(this, tr("Locate Game"), tr("Could not find the game automatically. Please manually enter the game installation path."));
    }
}

void MainWindow::locateGameFiles(const QDir& directory)
{
    qDebug() << "LOCATING game in directory " << directory;
    if (!m_graphicsRulesWriter->plugin()) {
        setStatus(tr("No game selected"), false);
        return;
    }

    if (!directory.exists()) {
        setStatus(tr("Directory does not exist."), false);
        return;
    }

    QFileInfo gameExeFile = m_graphicsRulesWriter->plugin()->gameExecutable(directory);
    if (!gameExeFile.exists()) {
        setStatus(tr("Cannot find game application."), false);
        return;
    }
    if (!gameExeFile.isFile() || !gameExeFile.isReadable()) {
        setStatus(tr("Game application file is not an executable file."), false);
        return;
    }

    QFileInfo graphicsRulesFile = m_graphicsRulesWriter->plugin()->rulesFileName(directory);
    if (!graphicsRulesFile.exists()) {
        setStatus(tr("Cannot find Graphics Rules files."), false);
        return;
    }
    if (!graphicsRulesFile.isFile() || !graphicsRulesFile.isReadable()) {
        setStatus(tr("Graphics Rules file is not a readable file."), false);
        return;
    }

    if (!m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) {
        // Validate the native GPU catalogue exists, but never parse or rewrite it.
        const QFileInfo gpuCatalogue = m_graphicsRulesWriter->plugin()->databaseFileName(directory);
        if (!gpuCatalogue.exists() || !gpuCatalogue.isFile() || !gpuCatalogue.isReadable()) {
            setStatus(tr("Cannot find the EA GraphicsCards.sgr catalogue."), false);
            return;
        }
        const QStringList companions = m_graphicsRulesWriter->plugin()->companionFileNames();
        for (const QString& companion : companions) {
            QFileInfo companionFile(graphicsRulesFile.dir().absoluteFilePath(companion));
            if (!companionFile.exists() || !companionFile.isReadable()) {
                setStatus(tr("Cannot find required SGR dependency: %1").arg(companion), false);
                return;
            }
        }
        setStatus(tr("The Sims 4 installation and SGR dependencies were found."), true);
        return;
    }

    QFileInfo videoCardsFile = m_graphicsRulesWriter->plugin()->databaseFileName(directory);
    if (!videoCardsFile.exists()) {
        setStatus(tr("Cannot find Video Cards database."), false);
        return;
    }
    if (!videoCardsFile.isFile() || !videoCardsFile.isReadable()) {
        setStatus(tr("Video Cards database file is not a readable file."), false);
        return;
    }

    m_graphicsRulesWriter->videoCardDatabase()->loadFrom(videoCardsFile.absoluteFilePath());
    setStatus(tr("Game found, video cards database loaded."), true);
}

void MainWindow::setStatus(const QString& text, bool allok)
{
    qDebug() << "GAME STATUS " << (allok ? "OK: " : "NOT OK: ") << text;
    QString color = (allok) ? "green" : "red";
    ui->status->setText("<font style=\"color: " + color + "\">" + text + "</font>");
    ui->saveAll->setEnabled(allok);
}

void MainWindow::tabOpen(int tabIndex)
{
    Q_UNUSED(tabIndex);

    if (ui->mainTabs->currentWidget() == ui->graphicsRulesTab && m_graphicsRulesWriter->plugin()) {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        m_graphicsRulesWriter->plugin()->write(m_currentGameSettingsWidget->settings(), &buffer);
        QString plainText(buffer.data());
        buffer.close();

        ui->graphicsRulesText->setPlainText(plainText);
    }
    else if (ui->mainTabs->currentWidget() == ui->videoCardsTab &&
             m_graphicsRulesWriter->plugin() &&
             m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly | QIODevice::Text);
        m_graphicsRulesWriter->videoCardDatabase()->write(&buffer);
        QString plainText(buffer.data());
        buffer.close();

        ui->videoCardsText->setPlainText(plainText);
    }
}

void MainWindow::loadWidgetSettings()
{
    if (!m_graphicsRulesWriter->plugin() || !m_currentGameSettingsWidget) {
        return;
    }

    m_currentGameSettingsWidget->setSettings(m_graphicsRulesWriter->currentSettings());
    m_lastSettings = m_currentGameSettingsWidget->settings();
    updateHistoryActions();
}

void MainWindow::saveWidgetSettings() const
{
    if (!m_graphicsRulesWriter->plugin() || !m_currentGameSettingsWidget) {
        return;
    }

    m_graphicsRulesWriter->saveSettings(m_currentGameSettingsWidget->settings());
}

void MainWindow::updateHistoryActions()
{
    if (m_undoAction) m_undoAction->setEnabled(!m_undoStack.isEmpty());
    if (m_redoAction) m_redoAction->setEnabled(!m_redoStack.isEmpty());
}

void MainWindow::recordSettingsChange()
{
    if (!m_currentGameSettingsWidget) return;
    const QVariantMap current = m_currentGameSettingsWidget->settings();
    if (current == m_lastSettings) return;
    m_undoStack.append(m_lastSettings);
    if (m_undoStack.size() > 100) m_undoStack.removeFirst();
    m_redoStack.clear();
    m_lastSettings = current;
    updateHistoryActions();
}

void MainWindow::applySettingsSnapshot(const QVariantMap& settings)
{
    if (!m_currentGameSettingsWidget) return;
    m_currentGameSettingsWidget->setSettings(settings);
    const QVariantMap applied = m_currentGameSettingsWidget->settings();
    m_graphicsRulesWriter->saveSettings(applied);
    m_lastSettings = applied;
    updateHistoryActions();
}

void MainWindow::applySettingsWithHistory(const QVariantMap& settings)
{
    if (!m_currentGameSettingsWidget) return;
    const QVariantMap previous = m_currentGameSettingsWidget->settings();
    m_currentGameSettingsWidget->setSettings(settings);
    const QVariantMap applied = m_currentGameSettingsWidget->settings();
    if (applied == previous) return;
    m_undoStack.append(previous);
    if (m_undoStack.size() > 100) m_undoStack.removeFirst();
    m_redoStack.clear();
    m_graphicsRulesWriter->saveSettings(applied);
    m_lastSettings = applied;
    updateHistoryActions();
}

void MainWindow::undoSettings()
{
    if (!m_currentGameSettingsWidget || m_undoStack.isEmpty()) return;
    const QVariantMap current = m_currentGameSettingsWidget->settings();
    const QVariantMap target = m_undoStack.takeLast();
    m_redoStack.append(current);
    applySettingsSnapshot(target);
}

void MainWindow::redoSettings()
{
    if (!m_currentGameSettingsWidget || m_redoStack.isEmpty()) return;
    const QVariantMap current = m_currentGameSettingsWidget->settings();
    const QVariantMap target = m_redoStack.takeLast();
    m_undoStack.append(current);
    applySettingsSnapshot(target);
}

void MainWindow::importOptionsIni()
{
    if (!m_currentGameSettingsWidget || !m_graphicsRulesWriter->plugin() ||
        m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;

    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty()) documents = QDir::home().filePath(QStringLiteral("Documents"));
    const QString defaultPath = QDir(documents).filePath(QStringLiteral("Electronic Arts/The Sims 4/Options.ini"));
    const QString path = QFileDialog::getOpenFileName(this, tr("Import The Sims 4 Options.ini"), defaultPath,
        tr("Options.ini (Options.ini);;INI files (*.ini);;All files (*.*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(this, tr("Import Options.ini"), tr("The selected Options.ini file could not be read."));
        return;
    }

    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    const QRegularExpression entryRx(QStringLiteral("^\\s*([A-Za-z0-9_]+)\\s*=\\s*([^\\s;#]+)"));
    QMap<QString, QString> entries;
    bool inOptions = false;
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            inOptions = line.compare(QStringLiteral("[options]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inOptions || line.startsWith(QLatin1Char(';')) || line.startsWith(QLatin1Char('#'))) continue;
        const auto match = entryRx.match(line);
        if (match.hasMatch()) entries.insert(match.captured(1).toLower(), match.captured(2));
    }

    QVariantMap graphics;
    QVariantMap common;
    const auto importInteger = [&entries](const QString& key, QVariantMap& group, const QString& option) {
        if (!entries.contains(key)) return;
        bool converted = false;
        const qlonglong value = entries.value(key).toLongLong(&converted, 10);
        if (converted && value >= 0 && value <= std::numeric_limits<int>::max()) {
            group.insert(option, QString::number(value));
        }
    };
    importInteger(QStringLiteral("uiscale"), graphics, QStringLiteral("UiScale"));
    importInteger(QStringLiteral("resolutionwidth"), graphics, QStringLiteral("ResolutionWidth"));
    importInteger(QStringLiteral("resolutionheight"), graphics, QStringLiteral("ResolutionHeight"));
    importInteger(QStringLiteral("resolutionrefresh"), graphics, QStringLiteral("ResolutionRefresh"));
    importInteger(QStringLiteral("frameratelimit"), common, QStringLiteral("FrameRateLimit"));

    const QPair<QString, QString> booleanMappings[] = {
        {QStringLiteral("verticalsync"), QStringLiteral("VerticalSync")},
        {QStringLiteral("windowedfullscreen"), QStringLiteral("WindowedFullScreen")},
        {QStringLiteral("disablescreensaverinfullscreenmode"), QStringLiteral("DisableScreensaverInFullscreenMode")},
        {QStringLiteral("terrainslopescaling"), QStringLiteral("TerrainSlopeScaling")},
        {QStringLiteral("forcedx9"), QStringLiteral("ForceDX9")}
    };
    for (const auto& mapping : booleanMappings) {
        if (!entries.contains(mapping.first)) continue;
        const QString value = entries.value(mapping.first);
        if (value == QStringLiteral("0")) common.insert(mapping.second, QStringLiteral("$Off"));
        else if (value == QStringLiteral("1")) common.insert(mapping.second, QStringLiteral("$On"));
    }

    QVariantMap imported;
    if (!graphics.isEmpty()) imported.insert(QStringLiteral("graphics"), graphics);
    if (!common.isEmpty()) imported.insert(QStringLiteral("common"), common);
    if (imported.isEmpty()) {
        QMessageBox::information(this, tr("Import Options.ini"),
            tr("No compatible graphics settings were found. The importer supports display dimensions, UI scale, frame-rate limit, and selected on/off options."));
        return;
    }

    QVariantMap merged = m_currentGameSettingsWidget->settings();
    for (auto groupIt = imported.cbegin(); groupIt != imported.cend(); ++groupIt) {
        QVariantMap target = merged.value(groupIt.key()).toMap();
        const QVariantMap sourceGroup = groupIt.value().toMap();
        for (auto it = sourceGroup.cbegin(); it != sourceGroup.cend(); ++it) target.insert(it.key(), it.value());
        merged.insert(groupIt.key(), target);
    }
    const int count = graphics.size() + common.size();
    applySettingsWithHistory(merged);
    QMessageBox::information(this, tr("Import Options.ini"),
        tr("Imported %1 compatible graphics/display values. Other Options.ini fields were left unchanged because their enum mapping is not verified against the installed EA SGR declarations.").arg(count));
}

void MainWindow::saveProfile()
{
    if (!m_currentGameSettingsWidget || !m_graphicsRulesWriter->plugin() ||
        m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty()) documents = QDir::home().filePath(QStringLiteral("Documents"));
    const QString directory = QDir(documents).filePath(QStringLiteral("Electronic Arts/The Sims 4/Graphics Rules Maker/Profiles"));
    if (!QDir().mkpath(directory)) {
        QMessageBox::critical(this, tr("Save profile"), tr("The profile directory could not be created."));
        return;
    }
    QString path = QFileDialog::getSaveFileName(this, tr("Save graphics profile"),
        QDir(directory).filePath(QStringLiteral("My graphics profile.json")), tr("Graphics profiles (*.json)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) path += QStringLiteral(".json");

    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("GraphicsRulesMaker.Sims4Profile"));
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("gamePath"), m_graphicsRulesWriter->gamePath().absolutePath());
    root.insert(QStringLiteral("settings"), QJsonObject::fromVariantMap(m_currentGameSettingsWidget->settings()));
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) ||
        output.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 || !output.commit()) {
        QMessageBox::critical(this, tr("Save profile"), tr("The graphics profile could not be saved."));
        return;
    }
    QMessageBox::information(this, tr("Save profile"), tr("Graphics profile saved."));
}

void MainWindow::loadProfile()
{
    if (!m_currentGameSettingsWidget || !m_graphicsRulesWriter->plugin() ||
        m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (documents.isEmpty()) documents = QDir::home().filePath(QStringLiteral("Documents"));
    const QString directory = QDir(documents).filePath(QStringLiteral("Electronic Arts/The Sims 4/Graphics Rules Maker/Profiles"));
    const QString path = QFileDialog::getOpenFileName(this, tr("Load graphics profile"), directory, tr("Graphics profiles (*.json)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, tr("Load profile"), tr("The selected profile could not be read."));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::critical(this, tr("Load profile"), tr("The selected file is not valid profile JSON."));
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("format")).toString() != QStringLiteral("GraphicsRulesMaker.Sims4Profile") ||
        root.value(QStringLiteral("schemaVersion")).toInt() != 1 ||
        !root.value(QStringLiteral("settings")).isObject()) {
        QMessageBox::critical(this, tr("Load profile"), tr("The profile format or schema version is not supported."));
        return;
    }
    applySettingsWithHistory(root.value(QStringLiteral("settings")).toObject().toVariantMap());
    QMessageBox::information(this, tr("Load profile"), tr("Graphics profile loaded. Review the preview and use Save All to deploy it."));
}

void MainWindow::save()
{
    // Persist widget settings
    qDebug() << "Persisting settings";
    saveWidgetSettings();

    // Legacy writers can extend their card database. TS4 deliberately keeps GraphicsCards.sgr read-only.
    qDebug() << "Saving files";
    if (m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) askAddDevices();

    // TODO: Date/timestamp in suffix?
    QString bakSuffix = ".bak";
    bool manualSave = false;

    QDir gameDirectory = m_graphicsRulesWriter->gamePath();
    const QDir deploymentDirectory = m_graphicsRulesWriter->plugin()->deploymentDirectory(gameDirectory);
    if (!deploymentDirectory.exists() && !QDir().mkpath(deploymentDirectory.absolutePath())) {
        manualSave = true;
    }
    if (!QFileInfo(deploymentDirectory.absolutePath()).isWritable()) manualSave = true;

    if (!manualSave) {
        // Save manually if back-ups fail
        manualSave = !m_graphicsRulesWriter->createBackups();
    }

    if (!manualSave) {
        // Try to write files; this may fail if back-ups already exist but the files cannot be written due to admin
        // permissions
        if (m_graphicsRulesWriter->writeFiles(m_currentGameSettingsWidget->settings())) {
            qDebug() << "- Files saved; show confirmation";
            QMessageBox::information(this, tr("Files Saved"),
                                     tr("The files have been saved. You can now run your game using the new settings.")
                                     );
        }
        else {
            manualSave = true;
        }
    }

    bool result = true;

    if (manualSave) { // Not 'else' -> manualSave may have been toggled by the back-up process
        qDebug() << "- Prompt to save to location";
        const bool ts4Writer = !m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase();
        const QString fallbackInstructions = ts4Writer
            ? tr("The ConfigOverride folder cannot be written to.\n\n"
                 "The files will instead be saved to a temporary directory. "
                 "Copy GraphicsRules.sgr and Ts4CommonRules.sgr from there into:\n%1\n\n"
                 "Do not copy them into Game/Bin or replace the original EA files.")
                  .arg(QDir::toNativeSeparators(deploymentDirectory.absolutePath()))
            : tr("The files cannot be saved to the game directory (it is not writable).\n\n"
                 "They will instead be saved to a temporary directory. "
                 "You will need to copy them to the game directory manually.");
        QMessageBox::StandardButton result = QMessageBox::warning(
            this, tr("Saving files"),
            fallbackInstructions + tr("\n\nAlternatively it may help to restart the Graphics Rules Maker as Administrator."),
            QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok
        );
        if (result == QMessageBox::Cancel) {
            return;
        }

        // Destination directory is deleted from MainWindow destructor (which will clean up files)
        QTemporaryDir* destinationDirectory = new QTemporaryDir(QDir::temp().filePath("GraphicsRulesMaker_XXXXXX"));
        m_createdTempDirs.append(destinationDirectory);
        if (!destinationDirectory->isValid()) {
            QMessageBox::critical(this, tr("Error"), tr("Could not create temporary location for files."));
            return;
        }

        m_graphicsRulesWriter->createBackupsAt(destinationDirectory->path());

        if (m_graphicsRulesWriter->writeFiles(destinationDirectory->path(), m_currentGameSettingsWidget->settings())) {
            qDebug() << "- Files saved; show confirmation";

            ManualSaveConfirmationBox *confirmation = new ManualSaveConfirmationBox(this);
            connect(confirmation, &ManualSaveConfirmationBox::finished, confirmation, &ManualSaveConfirmationBox::deleteLater);
            connect(confirmation, &ManualSaveConfirmationBox::openDestinationDirectory, this, &MainWindow::openDestinationDirectory);
            connect(confirmation, &ManualSaveConfirmationBox::openTemporaryDirectory, this, &MainWindow::openTemporaryDirectory);
            confirmation->open();
        }
        else {
            QMessageBox::critical(this, tr("Error"), tr("Could not save files to temporary location.\n"
                                                        "Try running Graphics Rules Maker as administrator."));
        }
    }
}

void MainWindow::saveGraphicRules()
{
    QDir gameDirectory(ui->gamePath->text());
    QFileInfo gameFile = m_graphicsRulesWriter->plugin()->rulesFileName(gameDirectory);
    QString startDir = gameFile.absoluteFilePath();
    QString defaultName = m_graphicsRulesWriter->plugin()->rulesFileName();
    if (gameFile.exists()) {
        defaultName = gameFile.fileName();
    }
    else { // Not found -> use current path + default filename
        startDir = gameDirectory.absoluteFilePath(defaultName);
    }

    QString destination = QFileDialog::getSaveFileName(this, tr("Save %1").arg(defaultName),
                                 startDir,
                                 m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()
                                     ? tr("SimCity Graphic Rules files (*.sgr);;All files (*.*)")
                                     : tr("The Sims 4 Graphics Rules files (*.sgr);;All files (*.*)")
    );

    if (destination.isEmpty()) {
        // No file was chosen
        return;
    }

    QFile dst(destination);
    QIODevice::OpenMode mode = QIODevice::Truncate | QIODevice::WriteOnly;
    // The TS4 writer emits the original EA bytes and line endings; do not let
    // QIODevice::Text translate CRLF a second time on Windows.
    if (m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) mode |= QIODevice::Text;
    if (!dst.open(mode)) {
        QMessageBox::critical(this, tr("Error"), tr("File '%1' cannot be written to.").arg(QDir::toNativeSeparators(destination)));
        return;
    }

    m_graphicsRulesWriter->plugin()->write(m_currentGameSettingsWidget->settings(), &dst);
    dst.close();

    if (!m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) {
        QMessageBox::information(this, tr("SGR dependency"),
            tr("This preview export contains GraphicsRules.sgr only. The EA script includes Ts4CommonRules.sgr. "
               "Use Save All to deploy the complete dependency set to ConfigOverride."));
    }

    QMessageBox::information(this, tr("File saved"), tr("Graphics rules saved to '%1'.").arg(QDir::toNativeSeparators(destination)));
}

void MainWindow::saveVideoCards()
{
    if (!m_graphicsRulesWriter->plugin() || !m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    QDir gameDirectory(ui->gamePath->text());
    QFileInfo gameFile = m_graphicsRulesWriter->plugin()->databaseFileName(gameDirectory);
    QString startDir = gameFile.absoluteFilePath();
    QString defaultName = m_graphicsRulesWriter->plugin()->databaseFileName();
    if (gameFile.exists()) {
        defaultName = gameFile.fileName();
    }
    else { // Not found -> use current path + default filename
        startDir = gameDirectory.absoluteFilePath(defaultName);
    }

    QString destination = QFileDialog::getSaveFileName(this, tr("Save %1").arg(defaultName),
                                 gameFile.absoluteFilePath(),
                                 tr("SimCity Graphic Rules files (*.sgr);;All files (*.*)")
    );

    if (destination.isEmpty()) {
        // No file was chosen
        return;
    }

    QFile dst(destination);
    if (!dst.open(QIODevice::Truncate | QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, tr("Error"), tr("File '%1' cannot be written to.").arg(QDir::toNativeSeparators(destination)));
        return;
    }

    m_graphicsRulesWriter->videoCardDatabase()->write(&dst);
    dst.close();

    QMessageBox::information(this, tr("File saved"), tr("Video cards database saved to '%1'.").arg(QDir::toNativeSeparators(destination)));
}

void MainWindow::openDestinationDirectory()
{
    // Game dir
    QDir gameDirectory(ui->gamePath->text());
    const QDir deploymentDirectory = m_graphicsRulesWriter->plugin()->deploymentDirectory(gameDirectory);
    QUrl fileUrl = QUrl::fromLocalFile(deploymentDirectory.absolutePath());
    QDesktopServices::openUrl(fileUrl);
}

void MainWindow::openTemporaryDirectory()
{
    // Open the last created temporary directory
    QFileInfo tempDirInfo = QFileInfo(m_createdTempDirs.last()->path());
    QUrl tempDirUrl = QUrl::fromLocalFile(tempDirInfo.absoluteFilePath());
    QDesktopServices::openUrl(tempDirUrl);
}

void MainWindow::askAddDevices()
{
    if (!m_graphicsRulesWriter->plugin() || !m_graphicsRulesWriter->plugin()->supportsVideoCardDatabase()) return;
    qDebug() << "- Check if all devices present in database";
    QList<GraphicsDevice> missingDevices;
    QStringList missingDeviceNames;
    for (int i = 0; i < m_model->rowCount(); ++i) {
        GraphicsDevice device = m_model->device(i);
        if (!m_graphicsRulesWriter->videoCardDatabase()->contains(device.vendorId, device.deviceId)) {
            qDebug() << "  - Missing device:" << qPrintable(formatId(device.vendorId)) << "/" << qPrintable(formatId(device.deviceId)) << ":" << device.name;
            missingDevices.append(device);
            missingDeviceNames.append(device.name);
        }
    }

    if (missingDevices.isEmpty()) {
        // Nothing to do
        return;
    }
    QString question = tr("The following devices are still missing in the video card database. Do you want to add them?")
        + "\n\n"
        + missingDeviceNames.join("\n");

    qDebug() << "- Prompt to add devices";
    QMessageBox::StandardButton result = QMessageBox::question(this, tr("Add devices?"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);

    if (result == QMessageBox::Yes) {
        foreach(const GraphicsDevice &device, missingDevices) {
            qDebug() << "- Adding device" << qPrintable(formatId(device.vendorId)) << "/" << qPrintable(formatId(device.deviceId)) << ":" << device.name;
            m_graphicsRulesWriter->videoCardDatabase()->addDevice(device.vendorId, device.deviceId, device.name);
        }
    }
}

QString MainWindow::formatId(quint16 id) const
{
    return QString("0x%1").arg(id, 4, 16, QChar('0'));
}

QStringList MainWindow::translationDirectories() const
{
    QStringList result;
    result << QString(GRAPHICSRULESMAKER_TRANSLATIONS_PATH);

#ifdef Q_OS_WIN32
    // Scan in directory of self application
    QDir appDir(qApp->applicationDirPath());
    result.append(appDir.absoluteFilePath("../share"));
    result.append(appDir.absoluteFilePath("../share/graphicsrulesmaker"));
#endif
    return result;
}

QList< QLocale > MainWindow::appLocales() const
{
    QList<QLocale> result;
    result.append(QLocale(QLocale::English, QLocale::UnitedStates));

    foreach(const QString &path, translationDirectories()) {
        QDir dir(path);
        QStringList fileNames = dir.entryList(QStringList("*.qm"), QDir::Files, QDir::Name);
        foreach(QString name, fileNames) {
            // Keep stripping begin underscores, until we have a proper locale
            while (!name.isEmpty()) {
                QLocale testLocale(name);
                if (testLocale.language() == QLocale::C) {
                    int split = name.indexOf('_');
                    if (split == -1) {
                        break;
                    }
                    name = name.mid(split + 1);
                }
                else {
                    if (!result.contains(testLocale)) {
                        result.append(testLocale);
                    }
                    break; // Continue loop
                }
            }
        }
    }

    return result;
}

void MainWindow::switchLocale()
{
    QAction* action = qobject_cast<QAction*>(sender());
    QLocale locale = action->data().toLocale();
    if (locale.language() != QLocale::C) {
        qDebug() << "Switching to" << QLocale::languageToString(locale.language());
        setLocale(locale);
    }
}

void MainWindow::setLocale(const QLocale& locale)
{
    m_locale = locale;
    setLocale(locale, "GraphicsRulesMaker", &m_libraryTranslator);
    setLocale(locale, "GraphicsRulesMakerUi", &m_uiTranslator);
    this->ui->retranslateUi(this);

    // Fix copyright year (translate will break it)
    ui->copyright->setText(ui->copyright->text().replace("GRAPHICSRULESMAKER_COPYRIGHT_YEAR", GRAPHICSRULESMAKER_COPYRIGHT_YEAR));

    // Recreate plugin widget to make sure it's translated
    selectGame(this->ui->gameSelect->currentIndex());
    // And reload database entry (because retranslateUi messed it up)
    selectCard(this->ui->deviceSelect->currentIndex());
}

void MainWindow::setLocale(const QLocale& locale, const QString& prefix, QTranslator* translator)
{
    foreach(const QString path, translationDirectories()) {
        qDebug() << "TRYING translation with prefix " << prefix << " from dir " << path << " for locale " << QLocale::languageToString(locale.language());
        if (translator->load(locale, prefix, "_", path)) {
            qDebug() << "LOADED translation with prefix " << prefix << " from dir " << path << " for locale " << QLocale::languageToString(locale.language());
            return;
        }
    }
    qDebug() << "FAILED loading translation with prefix " << prefix << " for locale " << QLocale::languageToString(locale.language());
}

void MainWindow::about()
{
    AboutDialog *dialog = new AboutDialog(this, Qt::Dialog);
    connect(dialog, &AboutDialog::accepted, dialog, &AboutDialog::deleteLater);
    dialog->show();
}

MainWindow::~MainWindow()
{
    // Save state
    QSettings s;
    s.beginGroup("ui");
    s.setValue("window/geometry", saveGeometry());
    s.setValue("window/state", saveState());
    s.setValue("window/locale", m_locale);
    s.setValue("videocards/splitterstate", ui->videoCardsSplitter->saveState());
    s.setValue("videocards/treeviewheaderstate", ui->videoCardsView->header()->saveState());
    if (m_graphicsRulesWriter->plugin()) {
        s.setValue("game/id", m_graphicsRulesWriter->plugin()->id());
    }
    unloadWidget(); // Also saves widget's settings

    qDeleteAll(m_createdTempDirs);

    delete ui;
}
