#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QCloseEvent>
#include <QFile>
#include <QMainWindow>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include "eventpacket.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onStartButtonClicked();
    void sendRandomDatagram();
    void openSettingsDialog();
    void clearLogTable();
    void onBackupCheckToggled(bool checked);
    void showAboutDialog();

private:
    static constexpr int kMinIntervalMs  = 10;
    static constexpr int kMaxIntervalMs  = 5000;
    static constexpr int kStepIntervalMs = 10;

    void setupUiAndValidators();
    void setupKeyboardShortcuts();
    void adjustInterval(int deltaMs);
    void updateIntervalDisplay();
    void updateLogGroupTitle();
    void trimTableToMaxRows();

    void loadSettings();
    void saveSettings();

    bool openRunLogFile();
    void stopSending();
    void appendEventToTable(int seq, const QString &timeStr,
                            const EventPacket &pkt, qint64 bytesSent);
    void appendEventToLogFile(int seq, const QString &timeStr, const QString &targetIp,
                              quint16 targetPort, const EventPacket &pkt, qint64 bytesSent);

    Ui::MainWindow *ui;
    QUdpSocket *udpSocket = nullptr;
    QTimer *timer = nullptr;

    QFile logFile;
    QString currentLogFilePath;
    QString logDirectory;

    int intervalMs = 100;
    int maxLogRows = 50;
    int sentCount  = 0;
};
#endif // MAINWINDOW_H
