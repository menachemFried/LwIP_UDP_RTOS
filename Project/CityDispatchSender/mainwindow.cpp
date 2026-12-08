#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "settingsdialog.h"

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QChar>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QHostAddress>
#include <QIntValidator>
#include <QKeyCombination>
#include <QKeySequence>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTableWidgetItem>
#include <QVariant>
#include <algorithm>
#include <cstring>

QString MainWindow::defaultLogDirectory()
{
    return QCoreApplication::applicationDirPath() + "/logs";
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    setupUiAndValidators();
    loadSettings();
    startNewSessionStamp();
    updateIntervalDisplay();
    updateLogGroupTitle();
    updateSourceControlsState();

    udpSocket = new QUdpSocket(this);
    timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer); // תזמון מדויק ברמת 1ms ב-Windows

    // חיבור הכפתורים בחלון הראשי
    connect(ui->startButton, &QPushButton::clicked, this, &MainWindow::onStartButtonClicked);
    connect(ui->clearLogButton, &QPushButton::clicked, this, &MainWindow::clearLogTable);
    connect(ui->settingsButton, &QPushButton::clicked, this, &MainWindow::openSettingsDialog);
    connect(ui->enableFileLogCheckBox, &QCheckBox::toggled, this, &MainWindow::onBackupCheckToggled);
    connect(ui->useReplayFolderCheckBox, &QCheckBox::toggled, this, &MainWindow::onReplayModeToggled);
    connect(ui->browseReplayFolderButton, &QPushButton::clicked, this, &MainWindow::chooseReplayFolder);

    // כפתורי - ו-+ לשינוי Send Interval ב-10ms
    connect(ui->minusIntervalButton, &QPushButton::clicked, this, [this]() {
        adjustInterval(-kStepIntervalMs);
    });
    connect(ui->plusIntervalButton, &QPushButton::clicked, this, [this]() {
        adjustInterval(+kStepIntervalMs);
    });

    // חיבור מקשי המקלדת + ו-- (דרישת הבונוס)
    setupKeyboardShortcuts();

    // חיבור הטיימר לשליחה המחזורית (יצירת חבילה חדשה או שליפה מתיקיית Replay)
    connect(timer, &QTimer::timeout, this, &MainWindow::onSendTimerTick);

    // חיבור התפריט העליון
    connect(ui->actionOpenSettings, &QAction::triggered, this, &MainWindow::openSettingsDialog);
    connect(ui->actionQuit, &QAction::triggered, this, &QWidget::close);
    connect(ui->actionAbout, &QAction::triggered, this, &MainWindow::showAboutDialog);
    connect(ui->actionAboutQt, &QAction::triggered, &QApplication::aboutQt);

    statusBar()->showMessage(
        QString("Ready — Session folder: %1").arg(sessionStamp), 5000);
}

MainWindow::~MainWindow()
{
    stopSending();
    delete ui;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopSending();
    saveSettings();
    event->accept();
}

void MainWindow::setupUiAndValidators()
{
    // מאפשר להזין בשדה הפורט רק מספר פורט חוקי (1..65535) בלי חצים
    ui->portEdit->setValidator(new QIntValidator(1, 65535, this));

    QStringList labels;
    labels << "#" << "Time" << "Department" << "Severity" << "Event Address" << "Bytes";
    ui->logTable->setColumnCount(labels.size());
    ui->logTable->setHorizontalHeaderLabels(labels);
    ui->logTable->setAlternatingRowColors(true);
    ui->logTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
}

void MainWindow::setupKeyboardShortcuts()
{
    auto *plusKey = new QShortcut(QKeySequence(Qt::Key_Plus), this);
    auto *equalKey = new QShortcut(QKeySequence(Qt::Key_Equal), this);
    auto *numpadPlus = new QShortcut(QKeySequence(QKeyCombination(Qt::KeypadModifier, Qt::Key_Plus)), this);

    auto *minusKey = new QShortcut(QKeySequence(Qt::Key_Minus), this);
    auto *numpadMinus = new QShortcut(QKeySequence(QKeyCombination(Qt::KeypadModifier, Qt::Key_Minus)), this);

    auto stepUp = [this]() { adjustInterval(+kStepIntervalMs); };
    auto stepDown = [this]() { adjustInterval(-kStepIntervalMs); };

    connect(plusKey, &QShortcut::activated, this, stepUp);
    connect(equalKey, &QShortcut::activated, this, stepUp);
    connect(numpadPlus, &QShortcut::activated, this, stepUp);

    connect(minusKey, &QShortcut::activated, this, stepDown);
    connect(numpadMinus, &QShortcut::activated, this, stepDown);
}

void MainWindow::startNewSessionStamp()
{
    QString baseStamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    if (baseStamp == sessionStamp || sessionStamp.startsWith(baseStamp + "_")) {
        ++sessionCollisionCounter;
        sessionStamp = QString("%1_%2").arg(baseStamp).arg(sessionCollisionCounter);
    } else {
        sessionCollisionCounter = 0;
        sessionStamp = baseStamp;
    }
}

void MainWindow::adjustInterval(int deltaMs)
{
    int newInterval = intervalMs;

    if (deltaMs < 0) {
        if (intervalMs <= kMinIntervalMs) {
            return;
        } else if (intervalMs <= kStepIntervalMs) {
            newInterval = kMinIntervalMs; // מ-10ms יורד ל-1ms
        } else {
            newInterval = std::clamp(intervalMs + deltaMs, kStepIntervalMs, kMaxIntervalMs);
        }
    } else if (deltaMs > 0) {
        if (intervalMs >= kMaxIntervalMs) {
            return;
        } else if (intervalMs < kStepIntervalMs) {
            newInterval = kStepIntervalMs; // מ-1ms חוזר ישר ל-10ms
        } else {
            newInterval = std::clamp(intervalMs + deltaMs, kStepIntervalMs, kMaxIntervalMs);
        }
    }

    intervalMs = newInterval;
    updateIntervalDisplay();

    if (intervalMs >= kStepIntervalMs) {
        flushLogTableUpdates();
    }

    if (timer && timer->isActive()) {
        timer->setInterval(intervalMs);
        if (ui->useReplayFolderCheckBox->isChecked()) {
            ui->statusLabel->setText(
                QString("Replaying (%1 ms) — %2 / %3")
                    .arg(intervalMs)
                    .arg(replayIndex)
                    .arg(replayPackets.size()));
        } else {
            ui->statusLabel->setText(
                QString("Running (%1 ms) — Sent: %2").arg(intervalMs).arg(sentCount));
        }
    }

    statusBar()->showMessage(QString("Send interval set to %1 ms").arg(intervalMs), 2000);
}

void MainWindow::updateIntervalDisplay()
{
    ui->intervalValueLabel->setText(QString("%1 ms").arg(intervalMs));
    ui->minusIntervalButton->setEnabled(intervalMs > kMinIntervalMs);
    ui->plusIntervalButton->setEnabled(intervalMs < kMaxIntervalMs);
}

void MainWindow::updateLogGroupTitle()
{
    ui->logGroup->setTitle(
        QString("3. Recent Sent Messages Log (Last %1 Rows)").arg(maxLogRows));
}

void MainWindow::updateSourceControlsState()
{
    const bool isRunning = (timer != nullptr && timer->isActive());
    const bool isReplay  = ui->useReplayFolderCheckBox->isChecked();

    ui->ipEdit->setEnabled(!isRunning);
    ui->portEdit->setEnabled(!isRunning);
    ui->useReplayFolderCheckBox->setEnabled(!isRunning);
    ui->replayFolderEdit->setEnabled(!isRunning && isReplay);
    ui->browseReplayFolderButton->setEnabled(!isRunning && isReplay);

    // בזמן Replay מתיקייה קיימת לא מקליטים עותק נוסף של החבילות לתיקייה חדשה
    ui->enableFileLogCheckBox->setEnabled(!isReplay);
    if (isReplay) {
        ui->enableFileLogCheckBox->setToolTip(
            "Disabled while replaying packets from an existing folder.");
    } else {
        ui->enableFileLogCheckBox->setToolTip(
            "Saves each sent 100-byte packet as a numbered binary file inside the current session folder.");
    }
}

void MainWindow::trimTableToMaxRows()
{
    while (ui->logTable->rowCount() > maxLogRows) {
        ui->logTable->removeRow(0);
    }
}

void MainWindow::flushLogTableUpdates()
{
    if (ui == nullptr || ui->logTable == nullptr) {
        return;
    }
    if (!ui->logTable->updatesEnabled()) {
        ui->logTable->setUpdatesEnabled(true);
    }
    if (ui->logTable->rowCount() > 0) {
        ui->logTable->scrollToBottom();
    }
}

void MainWindow::loadSettings()
{
    QSettings settings("RealTimeGroup", "CityDispatchSender");
    const QString defLogDir = defaultLogDirectory();

    settings.beginGroup("Connection");
    ui->ipEdit->setText(settings.value("ip", QVariant("192.168.0.10")).toString());
    ui->portEdit->setText(QString::number(settings.value("port", QVariant(kDefaultPort)).toInt()));
    intervalMs = std::clamp(settings.value("intervalMs", QVariant(kDefaultIntervalMs)).toInt(),
                            kMinIntervalMs, kMaxIntervalMs);
    settings.endGroup();

    settings.beginGroup("Logging");
    backupUserPreference = settings.value("backupToFile", QVariant(false)).toBool();
    maxLogRows = std::clamp(settings.value("maxLogRows", QVariant(kDefaultMaxRows)).toInt(), 1, 10000);
    logDirectory = settings.value("logDir", QVariant(defLogDir)).toString();
    if (logDirectory.trimmed().isEmpty()) {
        logDirectory = defLogDir;
    }
    settings.endGroup();

    settings.beginGroup("Replay");
    const bool useReplay = settings.value("useReplayFolder", QVariant(false)).toBool();
    const QString savedReplayDir = settings.value("replayFolder", QVariant("")).toString();
    settings.endGroup();

    ui->replayFolderEdit->setText(useReplay ? savedReplayDir : QString());
    ui->useReplayFolderCheckBox->blockSignals(true);
    ui->useReplayFolderCheckBox->setChecked(useReplay);
    ui->useReplayFolderCheckBox->blockSignals(false);

    ui->enableFileLogCheckBox->blockSignals(true);
    ui->enableFileLogCheckBox->setChecked(!useReplay && backupUserPreference);
    ui->enableFileLogCheckBox->blockSignals(false);

    settings.beginGroup("Window");
    QByteArray savedGeom = settings.value("geometry").toByteArray();
    if (!savedGeom.isEmpty()) {
        restoreGeometry(savedGeom);
    }
    settings.endGroup();
}

void MainWindow::saveSettings()
{
    QSettings settings("RealTimeGroup", "CityDispatchSender");

    bool portOk = false;
    int portVal = ui->portEdit->text().trimmed().toInt(&portOk);
    if (!portOk || portVal < 1 || portVal > 65535) {
        portVal = kDefaultPort;
    }

    settings.beginGroup("Connection");
    settings.setValue("ip", ui->ipEdit->text().trimmed());
    settings.setValue("port", portVal);
    settings.setValue("intervalMs", intervalMs);
    settings.endGroup();

    settings.beginGroup("Logging");
    settings.setValue("backupToFile", backupUserPreference);
    settings.setValue("maxLogRows", maxLogRows);
    settings.setValue("logDir", logDirectory);
    settings.endGroup();

    settings.beginGroup("Replay");
    const bool useReplay = ui->useReplayFolderCheckBox->isChecked();
    settings.setValue("useReplayFolder", useReplay);
    settings.setValue("replayFolder", useReplay ? ui->replayFolderEdit->text().trimmed() : QString());
    settings.endGroup();

    settings.beginGroup("Window");
    settings.setValue("geometry", saveGeometry());
    settings.endGroup();
}

void MainWindow::applyFactoryDefaults()
{
    stopSending();

    QSettings settings("RealTimeGroup", "CityDispatchSender");
    settings.clear();

    ui->ipEdit->setText("192.168.0.10");
    ui->portEdit->setText(QString::number(kDefaultPort));
    intervalMs = kDefaultIntervalMs;
    maxLogRows = kDefaultMaxRows;
    logDirectory = defaultLogDirectory();
    backupUserPreference = false;

    ui->replayFolderEdit->clear();

    ui->useReplayFolderCheckBox->blockSignals(true);
    ui->useReplayFolderCheckBox->setChecked(false);
    ui->useReplayFolderCheckBox->blockSignals(false);

    ui->enableFileLogCheckBox->blockSignals(true);
    ui->enableFileLogCheckBox->setChecked(false);
    ui->enableFileLogCheckBox->blockSignals(false);

    updateIntervalDisplay();
    updateLogGroupTitle();
    trimTableToMaxRows();
    updateSourceControlsState();

    // איפוס סשן חדש אחרי איפוס מלא להגדרות יצרן
    ui->logTable->setUpdatesEnabled(true);
    ui->logTable->setRowCount(0);
    sentCount = 0;
    replayIndex = 0;
    replayPackets.clear();
    ui->statusLabel->setText("Stopped (0 sent)");
    ui->lastPacketLabel->setText("None");
    startNewSessionStamp();

    saveSettings();
    statusBar()->showMessage(
        QString("All settings reset to defaults — New session folder: %1").arg(sessionStamp), 4500);
}

void MainWindow::openSettingsDialog()
{
    SettingsDialog dlg(defaultLogDirectory(), this);
    dlg.setSettings(maxLogRows, logDirectory);

    if (dlg.exec() == QDialog::Accepted) {
        if (dlg.resetAllRequested()) {
            applyFactoryDefaults();
            // אם המשתמש לחץ Reset All ואז עוד שינה ידנית שדה בחלון לפני OK, נכבד גם את השינוי
            maxLogRows = dlg.maxRows();
            logDirectory = dlg.logDirectory();
            updateLogGroupTitle();
            trimTableToMaxRows();
            saveSettings();
            return;
        }

        maxLogRows = dlg.maxRows();
        logDirectory = dlg.logDirectory();

        updateLogGroupTitle();
        trimTableToMaxRows();
        saveSettings();

        statusBar()->showMessage(
            QString("Settings saved (showing last %1 rows)").arg(maxLogRows), 3000);
    }
}

void MainWindow::onBackupCheckToggled(bool checked)
{
    if (!ui->useReplayFolderCheckBox->isChecked()) {
        backupUserPreference = checked;
    }

    if (checked) {
        QString sessionPath = QDir(logDirectory).filePath(sessionStamp);
        statusBar()->showMessage("Binary packet backup enabled -> " + sessionPath, 4000);
    } else {
        statusBar()->showMessage("Binary packet backup disabled", 3000);
    }
    saveSettings();
}

void MainWindow::onReplayModeToggled(bool checked)
{
    ui->enableFileLogCheckBox->blockSignals(true);
    if (checked) {
        ui->enableFileLogCheckBox->setChecked(false);
    } else {
        ui->enableFileLogCheckBox->setChecked(backupUserPreference);
        // כשתיבת הסימון לא מסומנת — מאפסים את הנתיב כדי שיחזור להציג "Select a folder"
        ui->replayFolderEdit->clear();
        replayPackets.clear();
        replayIndex = 0;
    }
    ui->enableFileLogCheckBox->blockSignals(false);

    updateSourceControlsState();
    saveSettings();

    if (checked) {
        statusBar()->showMessage("Replay mode enabled — Choose a folder and press Start", 4000);
    } else {
        statusBar()->showMessage(
            QString("Random generation mode — Current session folder: %1").arg(sessionStamp), 4000);
    }
}

void MainWindow::chooseReplayFolder()
{
    QString startDir = ui->replayFolderEdit->text().trimmed();
    if (startDir.isEmpty() || !QDir(startDir).exists()) {
        startDir = logDirectory.trimmed().isEmpty() ? defaultLogDirectory() : logDirectory;
    }

    QString chosen = QFileDialog::getExistingDirectory(
        this, "Select Session Folder Containing Binary Packet Files", startDir);

    if (!chosen.isEmpty()) {
        ui->replayFolderEdit->setText(chosen);
        saveSettings();

        QStringList previewFiles;
        QString err;
        if (loadReplayFileList(chosen, previewFiles, err)) {
            statusBar()->showMessage(
                QString("Selected replay folder with %1 packet file(s)").arg(previewFiles.size()), 4000);
        } else {
            statusBar()->showMessage(err, 4000);
        }
    }
}

bool MainWindow::loadReplayFileList(const QString &folderPath, QStringList &outFiles, QString &outError) const
{
    outFiles.clear();

    if (folderPath.trimmed().isEmpty()) {
        outError = "Please select a folder containing recorded packet files.";
        return false;
    }

    QDir dir(folderPath);
    if (!dir.exists()) {
        outError = "The selected replay folder does not exist:\n" + folderPath;
        return false;
    }

    QStringList names = dir.entryList(QDir::Files | QDir::NoSymLinks | QDir::Readable);
    names.erase(std::remove_if(names.begin(), names.end(), [](const QString &name) {
        const QString lower = name.toLower();
        return lower == "desktop.ini" || lower == "thumbs.db" || lower == ".ds_store";
    }), names.end());

    if (names.isEmpty()) {
        outError = "No packet files found in:\n" + folderPath +
                   "\n\nTip: Select a specific timestamped session subfolder (containing pkt_00001.bin, ...).";
        return false;
    }

    // מיון דטרמיניסטי לפי שם קובץ עם זיהוי מספרים טבעי (1, 2, 10, 100 וגם 01_a, 02_b)
    auto naturalFileNameLess = [](const QString &a, const QString &b) {
        int ia = 0;
        int ib = 0;
        const int na = a.size();
        const int nb = b.size();

        while (ia < na && ib < nb) {
            const QChar ca = a.at(ia);
            const QChar cb = b.at(ib);

            if (ca.isDigit() && cb.isDigit()) {
                // דילוג על אפסים מובילים תוך שמירת האורך לשבירת שוויון (01 לפני 1)
                int za = ia;
                while (za < na && a.at(za) == QLatin1Char('0')) {
                    ++za;
                }
                int zb = ib;
                while (zb < nb && b.at(zb) == QLatin1Char('0')) {
                    ++zb;
                }

                int ea = za;
                while (ea < na && a.at(ea).isDigit()) {
                    ++ea;
                }
                int eb = zb;
                while (eb < nb && b.at(eb).isDigit()) {
                    ++eb;
                }

                const int digitsA = ea - za;
                const int digitsB = eb - zb;
                if (digitsA != digitsB) {
                    return digitsA < digitsB;
                }
                for (int k = 0; k < digitsA; ++k) {
                    if (a.at(za + k) != b.at(zb + k)) {
                        return a.at(za + k) < b.at(zb + k);
                    }
                }
                const int fullLenA = ea - ia;
                const int fullLenB = eb - ib;
                if (fullLenA != fullLenB) {
                    return fullLenA > fullLenB; // יותר אפסים מובילים קודם (01 לפני 1)
                }

                ia = ea;
                ib = eb;
                continue;
            }

            const QChar la = ca.toLower();
            const QChar lb = cb.toLower();
            if (la != lb) {
                return la < lb;
            }
            ++ia;
            ++ib;
        }

        if (na != nb) {
            return na < nb;
        }
        return a < b;
    };

    std::sort(names.begin(), names.end(), naturalFileNameLess);

    outFiles.reserve(names.size());
    for (const QString &name : names) {
        outFiles.append(dir.filePath(name));
    }
    return true;
}

bool MainWindow::preloadReplayPacketsToRam(const QString &folderPath,
                                           QList<ReplayPacketEntry> &outPackets,
                                           QString &outError) const
{
    outPackets.clear();

    QStringList sortedPaths;
    if (!loadReplayFileList(folderPath, sortedPaths, outError)) {
        return false;
    }

    outPackets.reserve(sortedPaths.size());
    for (const QString &filePath : sortedPaths) {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            outPackets.clear();
            outError = "Could not open packet file:\n" + filePath;
            return false;
        }

        ReplayPacketEntry entry;
        entry.fileName = QFileInfo(filePath).fileName();
        entry.rawData  = file.readAll();
        file.close();

        outPackets.append(std::move(entry));
    }

    return true;
}

bool MainWindow::savePacketBinaryFile(int seq, const EventPacket &pkt, QString &outError)
{
    if (logDirectory.trimmed().isEmpty()) {
        logDirectory = defaultLogDirectory();
    }

    const QString sessionDirPath = QDir(logDirectory).filePath(sessionStamp);
    QDir dir(sessionDirPath);
    if (!dir.exists() && !dir.mkpath(sessionDirPath)) {
        outError = "Could not create session folder:\n" + sessionDirPath;
        return false;
    }

    const QString fileName = QString("pkt_%1.bin").arg(seq, 5, 10, QChar('0'));
    const QString filePath = dir.filePath(fileName);

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        outError = "Could not open binary packet file for writing:\n" + filePath;
        return false;
    }

    const qint64 written = file.write(reinterpret_cast<const char*>(&pkt), sizeof(EventPacket));
    file.close();

    if (written != sizeof(EventPacket)) {
        outError = "Failed writing full 100-byte packet to:\n" + filePath;
        return false;
    }

    return true;
}

void MainWindow::onStartButtonClicked()
{
    if (timer->isActive()) {
        stopSending(false);
        return;
    }

    QHostAddress targetIp(ui->ipEdit->text().trimmed());
    if (targetIp.isNull()) {
        QMessageBox::warning(this, "Invalid IP Address",
                             "Please enter a valid IPv4 address (e.g. 192.168.0.10).");
        ui->ipEdit->setFocus();
        return;
    }

    bool portOk = false;
    int portVal = ui->portEdit->text().trimmed().toInt(&portOk);
    if (!portOk || portVal < 1 || portVal > 65535) {
        QMessageBox::warning(this, "Invalid UDP Port",
                             "Please enter a valid UDP port between 1 and 65535.");
        ui->portEdit->setFocus();
        return;
    }

    const bool isReplay = ui->useReplayFolderCheckBox->isChecked();
    if (isReplay) {
        QString err;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool loadedOk = preloadReplayPacketsToRam(
            ui->replayFolderEdit->text().trimmed(), replayPackets, err);
        QApplication::restoreOverrideCursor();

        if (!loadedOk) {
            QMessageBox::warning(this, "Replay Folder Error", err);
            ui->replayFolderEdit->setFocus();
            return;
        }
        replayIndex = 0;
        sentCount = 0;
        ui->logTable->setUpdatesEnabled(true);
        ui->logTable->setRowCount(0);
    }

    saveSettings();

    timer->start(intervalMs);
    ui->startButton->setText("Stop");
    ui->lastPacketLabel->setText("Sending...");
    updateSourceControlsState();

    if (isReplay) {
        ui->statusLabel->setText(
            QString("Replaying (%1 ms) — 0 / %2").arg(intervalMs).arg(replayPackets.size()));
        statusBar()->showMessage(
            QString("Preloaded %1 packet(s) into RAM — Replaying from: %2")
                .arg(replayPackets.size())
                .arg(ui->replayFolderEdit->text().trimmed()),
            5000);
    } else {
        ui->statusLabel->setText(
            QString("Running (%1 ms) — Sent: %2").arg(intervalMs).arg(sentCount));
        if (ui->enableFileLogCheckBox->isChecked()) {
            const QString sessionPath = QDir(logDirectory).filePath(sessionStamp);
            statusBar()->showMessage("Started — Recording binary packets to: " + sessionPath, 5000);
        } else {
            statusBar()->showMessage("Started — Generating random packets without disk backup", 4000);
        }
    }
}

void MainWindow::stopSending(bool finishedReplay)
{
    const bool wasRunning = (timer != nullptr && timer->isActive());
    if (wasRunning) {
        timer->stop();
    }

    if (ui != nullptr) {
        flushLogTableUpdates();
        ui->startButton->setText("Start");
        updateSourceControlsState();

        if (finishedReplay) {
            ui->statusLabel->setText(
                QString("Replay Finished (%1 / %1 sent)").arg(sentCount));
        } else {
            ui->statusLabel->setText(QString("Stopped (%1 sent)").arg(sentCount));
        }
    }

    if (wasRunning) {
        if (finishedReplay) {
            statusBar()->showMessage(
                QString("Replay completed — All %1 packet file(s) sent.").arg(sentCount), 5000);
        } else {
            statusBar()->showMessage("Stopped sending.", 3000);
        }
    }
}

void MainWindow::onSendTimerTick()
{
    const QHostAddress targetIp(ui->ipEdit->text().trimmed());
    const quint16 targetPort = static_cast<quint16>(ui->portEdit->text().trimmed().toUShort());

    if (ui->useReplayFolderCheckBox->isChecked()) {
        sendNextReplayPacket(targetIp, targetPort);
    } else {
        sendGeneratedRandomPacket(targetIp, targetPort);
    }
}

void MainWindow::sendGeneratedRandomPacket(const QHostAddress &targetIp, quint16 targetPort)
{
    const EventPacket pkt = createRandomEvent();
    const QByteArray datagram(reinterpret_cast<const char*>(&pkt), sizeof(EventPacket));

    const qint64 bytesSent = udpSocket->writeDatagram(datagram, targetIp, targetPort);
    const QString timeStr = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");

    if (bytesSent == sizeof(EventPacket)) {
        ++sentCount;

        const bool refreshUiNow = (intervalMs >= kStepIntervalMs)
                                  || (sentCount == 1)
                                  || (sentCount % kFastUiRefreshStep == 0);

        if (refreshUiNow) {
            ui->statusLabel->setText(
                QString("Running (%1 ms) — Sent: %2").arg(intervalMs).arg(sentCount));

            ui->lastPacketLabel->setText(
                QString("%1 (%2) | %3 (%4) | \"%5\"")
                    .arg(departmentName(pkt.department))
                    .arg(pkt.department)
                    .arg(severityName(pkt.severity))
                    .arg(pkt.severity)
                    .arg(QString::fromLatin1(pkt.address)));
        }

        appendEventToTable(sentCount, timeStr, pkt, bytesSent, refreshUiNow);

        if (ui->enableFileLogCheckBox->isChecked()) {
            QString err;
            if (!savePacketBinaryFile(sentCount, pkt, err)) {
                stopSending(false);
                QMessageBox::warning(this, "Binary Packet Backup Error", err);
            }
        }
    } else {
        flushLogTableUpdates();
        ui->statusLabel->setText("Send Error");
        statusBar()->showMessage("UDP Send Error: " + udpSocket->errorString(), 3000);
    }
}

void MainWindow::sendNextReplayPacket(const QHostAddress &targetIp, quint16 targetPort)
{
    if (replayIndex >= replayPackets.size()) {
        stopSending(true);
        return;
    }

    const ReplayPacketEntry &entry = replayPackets.at(replayIndex);
    const QByteArray &rawData = entry.rawData;
    const QString &fileName   = entry.fileName;

    const qint64 bytesSent = udpSocket->writeDatagram(rawData, targetIp, targetPort);
    const QString timeStr = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");

    if (bytesSent == rawData.size()) {
        ++replayIndex;
        ++sentCount;

        const bool isFinalPacket = (replayIndex >= replayPackets.size());
        const bool refreshUiNow  = (intervalMs >= kStepIntervalMs)
                                   || (replayIndex == 1)
                                   || isFinalPacket
                                   || (replayIndex % kFastUiRefreshStep == 0);

        if (refreshUiNow) {
            ui->statusLabel->setText(
                QString("Replaying (%1 ms) — %2 / %3")
                    .arg(intervalMs)
                    .arg(replayIndex)
                    .arg(replayPackets.size()));
        }

        if (rawData.size() == static_cast<qsizetype>(sizeof(EventPacket))) {
            EventPacket pkt{};
            std::memcpy(&pkt, rawData.constData(), sizeof(EventPacket));
            pkt.address[sizeof(pkt.address) - 1] = '\0';

            if (refreshUiNow) {
                ui->lastPacketLabel->setText(
                    QString("[%1] %2 (%3) | %4 (%5) | \"%6\"")
                        .arg(fileName)
                        .arg(departmentName(pkt.department))
                        .arg(pkt.department)
                        .arg(severityName(pkt.severity))
                        .arg(pkt.severity)
                        .arg(QString::fromLatin1(pkt.address)));
            }

            appendEventToTable(sentCount, timeStr, pkt, bytesSent, refreshUiNow);
        } else {
            if (refreshUiNow) {
                ui->lastPacketLabel->setText(
                    QString("[%1] Raw UDP Payload (%2 B)").arg(fileName).arg(bytesSent));
            }
            appendRawPacketToTable(sentCount, timeStr, fileName, bytesSent, refreshUiNow);
        }

        // עצירה אוטומטית מיד בסיום שליחת הקובץ האחרון בתיקייה
        if (isFinalPacket) {
            stopSending(true);
        }
    } else {
        flushLogTableUpdates();
        ui->statusLabel->setText("Send Error");
        statusBar()->showMessage("UDP Send Error: " + udpSocket->errorString(), 3000);
    }
}

void MainWindow::appendEventToTable(int seq, const QString &timeStr,
                                    const EventPacket &pkt, qint64 bytesSent,
                                    bool refreshUiNow)
{
    if (!refreshUiNow && ui->logTable->updatesEnabled()) {
        ui->logTable->setUpdatesEnabled(false);
    }

    while (ui->logTable->rowCount() >= maxLogRows) {
        ui->logTable->removeRow(0);
    }

    const int row = ui->logTable->rowCount();
    ui->logTable->insertRow(row);

    QStringList rowValues;
    rowValues << QString::number(seq)
              << timeStr
              << QString("%1 (%2)").arg(departmentName(pkt.department)).arg(pkt.department)
              << QString("%1 (%2)").arg(severityName(pkt.severity)).arg(pkt.severity)
              << QString::fromLatin1(pkt.address)
              << QString("%1 B").arg(bytesSent);

    for (int col = 0; col < rowValues.size(); ++col) {
        auto *item = new QTableWidgetItem(rowValues[col]);
        if (col == 0 || col == 5) {
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (col == 3) {
            if (pkt.severity == 1) {
                item->setForeground(QColor("#d93025"));
            } else if (pkt.severity == 2) {
                item->setForeground(QColor("#e37400"));
            }
        }
        ui->logTable->setItem(row, col, item);
    }

    if (refreshUiNow) {
        flushLogTableUpdates();
    }
}

void MainWindow::appendRawPacketToTable(int seq, const QString &timeStr,
                                        const QString &fileName, qint64 bytesSent,
                                        bool refreshUiNow)
{
    if (!refreshUiNow && ui->logTable->updatesEnabled()) {
        ui->logTable->setUpdatesEnabled(false);
    }

    while (ui->logTable->rowCount() >= maxLogRows) {
        ui->logTable->removeRow(0);
    }

    const int row = ui->logTable->rowCount();
    ui->logTable->insertRow(row);

    QStringList rowValues;
    rowValues << QString::number(seq)
              << timeStr
              << "Raw File"
              << "Custom"
              << fileName
              << QString("%1 B").arg(bytesSent);

    for (int col = 0; col < rowValues.size(); ++col) {
        auto *item = new QTableWidgetItem(rowValues[col]);
        if (col == 0 || col == 5) {
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        ui->logTable->setItem(row, col, item);
    }

    if (refreshUiNow) {
        flushLogTableUpdates();
    }
}

void MainWindow::clearLogTable()
{
    ui->logTable->setUpdatesEnabled(true);
    ui->logTable->setRowCount(0);
    sentCount = 0;
    replayIndex = 0;
    ui->lastPacketLabel->setText("None");

    // יצירת שם תיקיית סשן חדשה לפי הזמן שבו לחצו Clear
    startNewSessionStamp();

    if (timer && timer->isActive()) {
        if (ui->useReplayFolderCheckBox->isChecked()) {
            ui->statusLabel->setText(
                QString("Replaying (%1 ms) — 0 / %2")
                    .arg(intervalMs)
                    .arg(replayPackets.size()));
        } else {
            ui->statusLabel->setText(
                QString("Running (%1 ms) — Sent: 0").arg(intervalMs));
        }
    } else {
        ui->statusLabel->setText("Stopped (0 sent)");
    }

    statusBar()->showMessage(
        QString("Cleared — New session folder: %1").arg(sessionStamp), 4000);
}

void MainWindow::showAboutDialog()
{
    QMessageBox::about(
        this,
        "About City Dispatch Sender",
        "<b>City Dispatch — UDP Event Sender &amp; Test Replayer</b><br><br>"
        "Generates or replays 100-byte binary <code>EventPacket</code> datagrams via <code>QUdpSocket</code>.<br>"
        "<ul>"
        "<li>Each session (app start or <b>Clear</b>) saves numbered binary packet files (<code>pkt_00001.bin</code>, ...) in a timestamped folder.</li>"
        "<li>Enable <b>Send packets from folder</b> to replay an exact test folder and auto-stop at the end.</li>"
        "<li>Press <b>+</b> or <b>-</b> to adjust the send interval by 10 ms.</li>"
        "</ul>");
}
