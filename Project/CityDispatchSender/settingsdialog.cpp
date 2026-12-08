#include "settingsdialog.h"
#include "ui_settingsdialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QIntValidator>
#include <QMessageBox>
#include <QPushButton>

SettingsDialog::SettingsDialog(const QString &defaultLogDir, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::SettingsDialog)
    , m_defaultLogDir(defaultLogDir)
{
    ui->setupUi(this);

    // מאפשר להקליד רק מספר שלם חיובי עבור X (מספר השורות בטבלה)
    ui->maxRowsEdit->setValidator(new QIntValidator(1, 10000, this));

    connect(ui->browseLogDirButton, &QPushButton::clicked,
            this, &SettingsDialog::chooseLogDirectory);

    QPushButton *restoreBtn = ui->buttonBox->button(QDialogButtonBox::RestoreDefaults);
    if (restoreBtn != nullptr) {
        restoreBtn->setText("Reset All to Defaults");
        connect(restoreBtn, &QPushButton::clicked,
                this, &SettingsDialog::onRestoreDefaultsClicked);
    }
}

SettingsDialog::~SettingsDialog()
{
    delete ui;
}

void SettingsDialog::setSettings(int maxRows, const QString &logDir)
{
    m_resetAllRequested = false;
    ui->resetNoticeLabel->clear();
    ui->maxRowsEdit->setText(QString::number(maxRows));
    ui->logDirEdit->setText(logDir);
}

int SettingsDialog::maxRows() const
{
    bool ok = false;
    int val = ui->maxRowsEdit->text().trimmed().toInt(&ok);
    return (ok && val >= 1) ? val : 50;
}

QString SettingsDialog::logDirectory() const
{
    return ui->logDirEdit->text().trimmed();
}

bool SettingsDialog::resetAllRequested() const
{
    return m_resetAllRequested;
}

void SettingsDialog::chooseLogDirectory()
{
    QString chosenDir = QFileDialog::getExistingDirectory(
        this, "Choose Packet Backup Root Folder", ui->logDirEdit->text());

    if (!chosenDir.isEmpty()) {
        ui->logDirEdit->setText(chosenDir);
    }
}

void SettingsDialog::onRestoreDefaultsClicked()
{
    ui->maxRowsEdit->setText("50");
    ui->logDirEdit->setText(m_defaultLogDir);
    m_resetAllRequested = true;
    ui->resetNoticeLabel->setStyleSheet("color: #1967d2; font-weight: bold;");
    ui->resetNoticeLabel->setText(
        "All settings (IP, Port, 100 ms interval, Replay mode, Log folder, 50 rows) will reset on OK.");
}

void SettingsDialog::accept()
{
    bool ok = false;
    int rows = ui->maxRowsEdit->text().trimmed().toInt(&ok);
    if (!ok || rows < 1) {
        QMessageBox::warning(this, "Invalid Row Count",
                             "Please enter a positive number of rows (1 - 10000).");
        ui->maxRowsEdit->setFocus();
        return;
    }

    if (ui->logDirEdit->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Missing Root Folder",
                             "Please specify a valid root folder for packet backups.");
        ui->logDirEdit->setFocus();
        return;
    }

    QDialog::accept();
}
