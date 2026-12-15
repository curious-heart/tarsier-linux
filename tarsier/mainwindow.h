#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <memory>
#include <QList>
#include <QMap>
#include <QTimer>
#include <QDateTime>
#include <QSlider>
#include <QTcpServer>
#include <QPushButton>
#include <QLabel>
#include <QWebSocketServer>
#include <QLineEdit>
#include "imageoperation.h"
#include "lowbatterywarning.h"
#include "ExpoParamSettingdialog.h"
#include "fpdmodels.h"

QT_BEGIN_NAMESPACE
namespace Ui {
    class MainWindow;
    class SystemSetting;
    class ExitSystem;
    class FpdSetting;
    class MaskWidget;
}
QT_END_NAMESPACE

class CPZM_Fpd;
class MyController;
class SystemSetting;
class ExitSystem;
class FpdSetting;
class MaskWidget;
//class InputMethod;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    typedef enum
    {
        MAIN_WINDOWN_NORMAL_CLOSE = 0,
        MAIN_WINDOWN_NORMAL_CLOSE_AND_SHUTDOWN_SYS = 1,
    }main_window_close_type_t;

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void on_connect_clicked();
    void onFpdConnectStateChanged(int state);
    void onControllerConnectStateChanged(int state);
    void onErrorOccurred(QString errorInfo);
    void onReadControllerDataFinished(QMap<int,quint16> map, quint64 requestId);
    void on_exposure_clicked();
    void on_range_clicked();
    void onReadExposureStatusTimerOutTime();
    void onReadRangeStatusTimerOutTime();
    void onReadVoltmeterAndAmmeterTimerOutTime();
    void onReadBatteryLevelTimerOutTime();
    void onReadChargeStateTimerOutTime();
    void onCheckSleepAndShutdownTimerOutTime();
    void onImageCreateFinshed(QImage *img,QString imageNum, ImageOperation::img_op_type_t op_t/* = ImageOperation::IMG_OP_ROTATE_R_90*/);
    void on_exitSystem_clicked();
    void onQDialogClosed();
    void on_systemSetting_clicked();
    void on_fpdSetting_clicked();
    void on_saveImage_clicked();
    void onRotateButtonClicked();
    void onWWWLButtonClicked(bool checked);
    void onAntiColorButtonClicked(bool checked);
    void onZoomButtonClicked(bool checked);
    void onTranslationButtonClicked(bool checked);
    void onRestButtonClicked();
    void onContrastSubClicked();
    void onContrastAddClicked();
    void onBrightSubClicked();
    void onBrightAddClicked();
    void onContrastChanged(int value);
    void onBrightChanged(int value);
    void onNewConnectioned();
//    void onReadyReaded();
    void onTextMessageReceived(QString message);
    void onImageLoaded();
    void onWwwlChanged(int ww,int wl);
    void onTenMinutesTimerStarted();
    void onTenMinutesTimerOutTime();
    void onPzmConnectionTimeout();
    void onPxInfoUpdate(QString info_str);
    void onImgInfoDisplay(QString info_str, QString img_sn);

    bool update_exposureSelCombox_to_manual();
    void on_exposureSelCombox_currentIndexChanged(int index);
    void on_exposureUserInputDone(ExpoParamSettingDialog::expo_params_collection_t params);

    void on_exposureSelCombox_activated(int index);

    void on_connect_pressed();

public slots:
    void onKeyOrMouseEventOccurred();
    void onWriteControllerDataFinished(int cmd_addr, bool ret, quint64 requestId);

private:
    void on_pzm_fpd_comm_sig(int evt, int sn_id = -1, QString sn_str = "");
    struct FrameInbox;
    struct FrameTag;
    struct FrameFiles;
    std::unique_ptr<FrameFiles> unsavedFrame;
    QWidget *saveActions;
    QString imageNum;
    void setupSaveActions();
    void retryFrameSave(const QString &directory);
    void finishFrameSave();
    void closeEvent(QCloseEvent *event) override;
    std::shared_ptr<FrameInbox> frameInbox;
    void detachFrameInbox();
    void receiveFrame(const FrameTag &tag, const std::shared_ptr<char> &data,
                      int width, int height, int bits);
    quint64 activeCapture = 0;
    QList<QByteArray> recentFrameHashes;
    void on_pzm_fpd_fpd_batt_level_sig(int bat_remain, int bat_full);

    void on_shutdown_system();
    void InitActions();
    void loadBrightContrastAdjuster();
    bool ConnectionFPD();
    void disconnect_works();
    bool devicesReady() const;
    bool canEditParameters() const;
    bool canWriteParameters() const;
    void initializeController();
    void startControllerMonitoring();
    void stopControllerMonitoring();
    void parameterFailure();
    void applyParameters(int key, int vol, int amt, int duration);
    void verifyControllerIdle();
    void initialCheckFailed();
    void receivedExposureStatus(quint16 status);
    void exposureUncertain(const QString &reason);
    bool canExpose() const;
    bool canChangeSettings() const;
    void refreshDeviceControls();
    void reconnectController();
    bool requestExposure();
    void resetExposure();
    void keyPressEvent(QKeyEvent * k);
    int ConnectionControllerAndSetting();
    void refresh_ip_addr();
    void setup_exposure_options_combox();
    void update_exposure_parameters_display_on_main();
    void goto_user_input_dialog();
    bool update_fpd_handler_on_new_model(fpd_model_info_t* new_model);
    void refresh_fpd_battery_display(int percentage);
    void show_image_op_info_widgets(bool show = true);
    void clear_preview_area();
    static QString get_exposure_info_str();
    void invalidateTimeRead();

private:
    Ui::MainWindow *ui;
    int fpdConnectState;
    int controllerConnectState;
    bool changingSettings = false;
    bool editingManual = false;
    bool parametersConfirmed = false;
    bool parameterSyncFailed = false;
    QMap<int, quint64> parameterWrites;
    quint64 timeReadId = 0;
    bool discardTimeRead = false;
    quint64 parameterReadId = 0;
    QTimer *parameterDeadline;
    QPushButton *syncButton;
    bool waitingForImage = false;
    bool detectorResetRequired = false;
    bool reconnectPending = false;
    enum class ExposureState {
        Idle, CheckingIdle, CheckFailed, AwaitingReply, BusyBeforeReply, FinishedBeforeReply,
        AwaitingBusy, Busy, AwaitingImage, Uncertain, Verifying
    };
    ExposureState exposureState = ExposureState::Idle;
    quint64 nextRequestId = 0;
    quint64 exposureWriteId = 0;
    quint64 statusReadId = 0;
    QTimer *exposureDeadline;
    QPushButton *verifyIdleButton;
    quint64 connectionAttempt = 0;
    MyController *controller;
    SystemSetting *systemSetting;
    ExitSystem *exitSystem;
    FpdSetting *fpdSetting;
    MaskWidget *maskWidget;
    ExpoParamSettingDialog* expo_param_setting;
    LowBatteryWarning *lowBatteryWarning;
    QTimer * readExposureStatusTimer;
    QTimer * readRangeStatusTimer;
    QTimer * readVoltmeterAndAmmeterTimer;
    QTimer * readBatteryLevelTimer;
    QTimer * readChargeStateTimer;
    QTimer * m_pzm_conn_timer;
    CPZM_Fpd *pzm_fpd_handler = nullptr;
    ImageOperation *imageOperation = nullptr;
    QImage * showImg;
    //QImage * showImgTemp;
    QDateTime timestamp;
    QTimer * checkSleepAndShutdownTimer;
    bool sleepState;
    int voltageList[13]={2500, 3500, 3680, 3700, 3730, 3770, 3790, 3820, 3870, 3930, 4000, 4080, 4200};
    int batteryLevelList[13]={0, 5, 10, 15, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    QPushButton *rotateButton;
    QPushButton *wwwlButton;
    QPushButton *antiColorButton;
    QPushButton *zoomButton;
    QPushButton *translationButton;
    QPushButton *resetButton;
    QLabel *wwVal = nullptr;
    QLabel *wlVal = nullptr;
    QLabel *px_info_lbl = nullptr;
    QLabel *img_info_lbl = nullptr;

    QPushButton *brightAdd;
    QLabel *brightLabel;
    QSlider *brightSlider;
    QPushButton *brightSub;
    QPushButton *contrastSub;
    QLabel *contrastLabel;
    QSlider *contrastSlider;  
    QPushButton *contrastAdd;
    bool imageShowState;
    //QTcpServer* mTCPServer ;
    //QTcpSocket *mTCPSocket;
    QWebSocketServer *mWebSocketServer;
    QTimer *tenMinutesTimer;
    bool promptState=false;      //低电量是否已经提示 true是  false否；

    //InputMethod * m_inp_md;
    //QLineEdit * m_curr_editor = nullptr;
    fpd_model_info_t* m_curr_fpd_model = nullptr; // Owned by SettingCfg.

    int m_cur_if_idx = -1;

};

#endif // MAINWINDOW_H
