#include "settingsdialog.h"
#include "ui_settingsdialog.h"

#include <QFileDialog>
#include <QIntValidator>
#include <QMessageBox>

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::SettingsDialog)
{
    ui->setupUi(this);

    // מאפשר להקליד רק מספר שלם חיובי עבור X (מספר השורות בטבלה)
    ui->maxRowsEdit->setValidator(new QIntValidator(1, 10000, this));

    connect(ui->browseLogDirButton, &QPushButton::clicked,
            this, &SettingsDialog::chooseLogDirectory);
}

SettingsDialog::~SettingsDialog()
{
    delete ui;
}

void SettingsDialog::setSettings(int maxRows, const QString &logDir)
{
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

void SettingsDialog::chooseLogDirectory()
{
    QString chosenDir = QFileDialog::getExistingDirectory(
        this, "Choose Log Backup Folder", ui->logDirEdit->text());

    if (!chosenDir.isEmpty()) {
        ui->logDirEdit->setText(chosenDir);
    }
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
        QMessageBox::warning(this, "Missing Log Folder",
                             "Please specify a valid folder for log file backups.");
        ui->logDirEdit->setFocus();
        return;
    }

    QDialog::accept();
}
