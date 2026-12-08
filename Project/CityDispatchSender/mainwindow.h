#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QByteArray>
#include <QCloseEvent>
#include <QList>
#include <QMainWindow>
#include <QString>
#include <QStringList>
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
    void onSendTimerTick();
    void openSettingsDialog();
    void clearLogTable();
    void onBackupCheckToggled(bool checked);
    void onReplayModeToggled(bool checked);
    void chooseReplayFolder();
    void showAboutDialog();

private:
    static constexpr int kMinIntervalMs     = 1;
    static constexpr int kMaxIntervalMs     = 5000;
    static constexpr int kStepIntervalMs    = 10;
    static constexpr int kDefaultIntervalMs = 100;
    static constexpr int kDefaultPort       = 7;
    static constexpr int kDefaultMaxRows    = 50;
    static constexpr int kFastUiRefreshStep = 25;

    struct ReplayPacketEntry {
        QString    fileName;
        QByteArray rawData;
    };

    static QString defaultLogDirectory();

    void setupUiAndValidators();
    void setupKeyboardShortcuts();
    void adjustInterval(int deltaMs);
    void updateIntervalDisplay();
    void updateLogGroupTitle();
    void updateSourceControlsState();
    void trimTableToMaxRows();
    void flushLogTableUpdates();
    void startNewSessionStamp();

    void loadSettings();
    void saveSettings();
    void applyFactoryDefaults();

    bool loadReplayFileList(const QString &folderPath, QStringList &outFiles, QString &outError) const;
    bool preloadReplayPacketsToRam(const QString &folderPath,
                                   QList<ReplayPacketEntry> &outPackets,
                                   QString &outError) const;
    bool savePacketBinaryFile(int seq, const EventPacket &pkt, QString &outError);

    void stopSending(bool finishedReplay = false);
    void sendGeneratedRandomPacket(const QHostAddress &targetIp, quint16 targetPort);
    void sendNextReplayPacket(const QHostAddress &targetIp, quint16 targetPort);

    void appendEventToTable(int seq, const QString &timeStr,
                            const EventPacket &pkt, qint64 bytesSent,
                            bool refreshUiNow = true);
    void appendRawPacketToTable(int seq, const QString &timeStr,
                                const QString &fileName, qint64 bytesSent,
                                bool refreshUiNow = true);

    Ui::MainWindow *ui;
    QUdpSocket *udpSocket = nullptr;
    QTimer *timer = nullptr;

    QString logDirectory;
    QString sessionStamp;
    int     sessionCollisionCounter = 0;

    bool                     backupUserPreference = false;
    QList<ReplayPacketEntry> replayPackets;
    int                      replayIndex = 0;

    int intervalMs = kDefaultIntervalMs;
    int maxLogRows = kDefaultMaxRows;
    int sentCount  = 0;
};
#endif // MAINWINDOW_H
