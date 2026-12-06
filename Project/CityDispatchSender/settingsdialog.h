#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE
namespace Ui {
class SettingsDialog;
}
QT_END_NAMESPACE

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);
    ~SettingsDialog() override;

    void setSettings(int maxRows, const QString &logDir);
    int maxRows() const;
    QString logDirectory() const;

public slots:
    void accept() override;

private slots:
    void chooseLogDirectory();

private:
    Ui::SettingsDialog *ui;
};

#endif // SETTINGSDIALOG_H
