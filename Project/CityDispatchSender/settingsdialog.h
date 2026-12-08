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
    explicit SettingsDialog(const QString &defaultLogDir, QWidget *parent = nullptr);
    ~SettingsDialog() override;

    void setSettings(int maxRows, const QString &logDir);
    int maxRows() const;
    QString logDirectory() const;
    bool resetAllRequested() const;

public slots:
    void accept() override;

private slots:
    void chooseLogDirectory();
    void onRestoreDefaultsClicked();

private:
    Ui::SettingsDialog *ui;
    QString m_defaultLogDir;
    bool m_resetAllRequested = false;
};

#endif // SETTINGSDIALOG_H
