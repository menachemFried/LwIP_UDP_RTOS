#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "settingsdialog.h"

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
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
#include <QTextStream>
#include <QVariant>
#include <algorithm>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    setupUiAndValidators();
    loadSettings();
    updateIntervalDisplay();
    updateLogGroupTitle();

    // יצירת QUdpSocket ו-QTimer (כמו בדוגמת Broadcast Sender)
    udpSocket = new QUdpSocket(this);
    timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer); // תזמון מדויק ברמת 1ms ב-Windows

    // חיבור הכפתורים בחלון הראשי
    connect(ui->startButton, &QPushButton::clicked, this, &MainWindow::onStartButtonClicked);
    connect(ui->clearLogButton, &QPushButton::clicked, this, &MainWindow::clearLogTable);
    connect(ui->settingsButton, &QPushButton::clicked, this, &MainWindow::openSettingsDialog);
    connect(ui->enableFileLogCheckBox, &QCheckBox::toggled, this, &MainWindow::onBackupCheckToggled);

    // כפתורי - ו-+ לשינוי Send Interval ב-10ms
    connect(ui->minusIntervalButton, &QPushButton::clicked, this, [this]() {
        adjustInterval(-kStepIntervalMs);
    });
    connect(ui->plusIntervalButton, &QPushButton::clicked, this, [this]() {
        adjustInterval(+kStepIntervalMs);
    });

    // חיבור מקשי המקלדת + ו-- (דרישת הבונוס)
    setupKeyboardShortcuts();

    // חיבור הטיימר לשליחה המחזורית
    connect(timer, &QTimer::timeout, this, &MainWindow::sendRandomDatagram);

    // חיבור התפריט העליון
    connect(ui->actionOpenSettings, &QAction::triggered, this, &MainWindow::openSettingsDialog);
    connect(ui->actionQuit, &QAction::triggered, this, &QWidget::close);
    connect(ui->actionAbout, &QAction::triggered, this, &MainWindow::showAboutDialog);
    connect(ui->actionAboutQt, &QAction::triggered, &QApplication::aboutQt);

    statusBar()->showMessage("Ready — Use '+' / '-' keys or buttons to step interval by 10 ms", 4000);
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
    // תומך גם במקלדת הראשית ('+', '=', '-') וגם במקשי ה-Numpad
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

void MainWindow::adjustInterval(int deltaMs)
{
    intervalMs = std::clamp(intervalMs + deltaMs, kMinIntervalMs, kMaxIntervalMs);
    updateIntervalDisplay();

    if (timer && timer->isActive()) {
        timer->setInterval(intervalMs);
        ui->statusLabel->setText(
            QString("Running (%1 ms) — Sent: %2").arg(intervalMs).arg(sentCount));
    }

    statusBar()->showMessage(QString("Send interval set to %1 ms").arg(intervalMs), 2000);
}

void MainWindow::updateIntervalDisplay()
{
    ui->intervalValueLabel->setText(QString("%1 ms").arg(intervalMs));
}

void MainWindow::updateLogGroupTitle()
{
    ui->logGroup->setTitle(
        QString("3. Recent Sent Messages Log (Last %1 Rows)").arg(maxLogRows));
}

void MainWindow::trimTableToMaxRows()
{
    while (ui->logTable->rowCount() > maxLogRows) {
        ui->logTable->removeRow(0);
    }
}

void MainWindow::loadSettings()
{
    QSettings settings("RealTimeGroup", "CityDispatchSender");
    QString defaultLogDir = QCoreApplication::applicationDirPath() + "/logs";

    settings.beginGroup("Connection");
    ui->ipEdit->setText(settings.value("ip", QVariant("192.168.0.10")).toString());
    ui->portEdit->setText(QString::number(settings.value("port", QVariant(7)).toInt()));
    intervalMs = std::clamp(settings.value("intervalMs", QVariant(100)).toInt(),
                            kMinIntervalMs, kMaxIntervalMs);
    settings.endGroup();

    settings.beginGroup("Logging");
    ui->enableFileLogCheckBox->setChecked(
        settings.value("backupToFile", QVariant(true)).toBool());
    maxLogRows = std::clamp(settings.value("maxLogRows", QVariant(50)).toInt(), 1, 10000);
    logDirectory = settings.value("logDir", QVariant(defaultLogDir)).toString();
    settings.endGroup();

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
        portVal = 7;
    }

    settings.beginGroup("Connection");
    settings.setValue("ip", ui->ipEdit->text().trimmed());
    settings.setValue("port", portVal);
    settings.setValue("intervalMs", intervalMs);
    settings.endGroup();

    settings.beginGroup("Logging");
    settings.setValue("backupToFile", ui->enableFileLogCheckBox->isChecked());
    settings.setValue("maxLogRows", maxLogRows);
    settings.setValue("logDir", logDirectory);
    settings.endGroup();

    settings.beginGroup("Window");
    settings.setValue("geometry", saveGeometry());
    settings.endGroup();
}

void MainWindow::openSettingsDialog()
{
    SettingsDialog dlg(this);
    dlg.setSettings(maxLogRows, logDirectory);

    if (dlg.exec() == QDialog::Accepted) {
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
    if (timer && timer->isActive()) {
        if (checked && !logFile.isOpen()) {
            if (openRunLogFile()) {
                statusBar()->showMessage("Logging enabled -> " + currentLogFilePath, 4000);
            }
        } else if (!checked && logFile.isOpen()) {
            logFile.close();
            statusBar()->showMessage("File backup paused (closed " + currentLogFilePath + ")", 4000);
        }
    }
    saveSettings();
}

bool MainWindow::openRunLogFile()
{
    if (logDirectory.trimmed().isEmpty()) {
        logDirectory = QCoreApplication::applicationDirPath() + "/logs";
    }

    QDir dir(logDirectory);
    if (!dir.exists() && !dir.mkpath(logDirectory)) {
        QMessageBox::warning(this, "Log Folder Error",
                             "Could not create log directory:\n" + logDirectory);
        return false;
    }

    if (logFile.isOpen()) {
        logFile.close();
    }

    QString runStartStamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    currentLogFilePath = dir.filePath(QString("dispatch_log_%1.csv").arg(runStartStamp));

    logFile.setFileName(currentLogFilePath);
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append)) {
        QMessageBox::warning(this, "Log File Error",
                             "Could not open log file for writing:\n" + currentLogFilePath);
        return false;
    }

    QTextStream out(&logFile);
    out << "Seq,Timestamp,TargetIP,TargetPort,DeptID,Department,SeverityID,Severity,Address,Bytes\n";
    out.flush();
    return true;
}

void MainWindow::onStartButtonClicked()
{
    if (timer->isActive()) {
        stopSending();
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

    if (ui->enableFileLogCheckBox->isChecked()) {
        if (!openRunLogFile()) {
            return;
        }
    }

    saveSettings();
    sentCount = 0;

    timer->start(intervalMs);
    ui->startButton->setText("Stop");
    ui->statusLabel->setText(QString("Running (%1 ms) — Sent: 0").arg(intervalMs));
    ui->lastPacketLabel->setText("Sending...");

    if (ui->enableFileLogCheckBox->isChecked()) {
        statusBar()->showMessage("Started — Backing up to: " + currentLogFilePath, 5000);
    } else {
        statusBar()->showMessage("Started — Sending without file backup", 4000);
    }
}

void MainWindow::stopSending()
{
    bool wasRunning = (timer && timer->isActive());
    if (wasRunning) {
        timer->stop();
    }
    if (logFile.isOpen()) {
        logFile.close();
    }

    if (ui) {
        ui->startButton->setText("Start");
        ui->statusLabel->setText(QString("Stopped (%1 sent)").arg(sentCount));
    }

    if (wasRunning) {
        statusBar()->showMessage("Stopped sending.", 3000);
    }
}

void MainWindow::sendRandomDatagram()
{
    EventPacket pkt = createRandomEvent();
    QByteArray datagram(reinterpret_cast<const char*>(&pkt), sizeof(EventPacket));

    QString ipStr = ui->ipEdit->text().trimmed();
    QHostAddress targetIp(ipStr);
    quint16 targetPort = static_cast<quint16>(ui->portEdit->text().trimmed().toUShort());

    qint64 bytesSent = udpSocket->writeDatagram(datagram, targetIp, targetPort);
    QString timeStr = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");

    if (bytesSent == sizeof(EventPacket)) {
        ++sentCount;

        ui->statusLabel->setText(
            QString("Running (%1 ms) — Sent: %2").arg(intervalMs).arg(sentCount));

        ui->lastPacketLabel->setText(
            QString("%1 (%2) | %3 (%4) | \"%5\"")
                .arg(departmentName(pkt.department))
                .arg(pkt.department)
                .arg(severityName(pkt.severity))
                .arg(pkt.severity)
                .arg(QString::fromLatin1(pkt.address)));

        appendEventToTable(sentCount, timeStr, pkt, bytesSent);

        if (ui->enableFileLogCheckBox->isChecked() && logFile.isOpen()) {
            appendEventToLogFile(sentCount, timeStr, ipStr, targetPort, pkt, bytesSent);
        }
    } else {
        ui->statusLabel->setText("Send Error");
        statusBar()->showMessage("UDP Send Error: " + udpSocket->errorString(), 3000);
    }
}

void MainWindow::appendEventToTable(int seq, const QString &timeStr,
                                    const EventPacket &pkt, qint64 bytesSent)
{
    // שומר בטבלה רק את X השורות האחרונות לפי ההגדרה
    while (ui->logTable->rowCount() >= maxLogRows) {
        ui->logTable->removeRow(0);
    }

    int row = ui->logTable->rowCount();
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

    ui->logTable->scrollToBottom();
}

void MainWindow::appendEventToLogFile(int seq, const QString &timeStr, const QString &targetIp,
                                      quint16 targetPort, const EventPacket &pkt, qint64 bytesSent)
{
    QString escapedAddr = QString::fromLatin1(pkt.address);
    escapedAddr.replace('"', "\"\"");

    QTextStream out(&logFile);
    out << seq << ","
        << timeStr << ","
        << targetIp << ","
        << targetPort << ","
        << pkt.department << ","
        << departmentName(pkt.department) << ","
        << pkt.severity << ","
        << severityName(pkt.severity) << ","
        << "\"" << escapedAddr << "\","
        << bytesSent << "\n";
    out.flush();
}

void MainWindow::clearLogTable()
{
    ui->logTable->setRowCount(0);
    sentCount = 0;
    ui->lastPacketLabel->setText("None");

    if (timer && timer->isActive()) {
        ui->statusLabel->setText(
            QString("Running (%1 ms) — Sent: 0").arg(intervalMs));
    } else {
        ui->statusLabel->setText("Stopped (0 sent)");
    }

    statusBar()->showMessage("Cleared log and status", 2500);
}

void MainWindow::showAboutDialog()
{
    QMessageBox::about(
        this,
        "About City Dispatch Sender",
        "<b>City Dispatch — UDP Event Sender</b><br><br>"
        "Sends random 100-byte <code>EventPacket</code> datagrams via <code>QUdpSocket</code>.<br>"
        "Press <b>+</b> or <b>-</b> to adjust the send interval by 10 ms.");
}
