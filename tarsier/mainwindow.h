#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <memory>
#include <QMap>
#include <QTimer>
#include <QSlider>
#include <QTcpServer>
#include <QPushButton>
#include <QLabel>
#include <QWebSocketServer>
#include <QLineEdit>
#include "lowbatterywarning.h"
#include "ExpoParamSettingdialog.h"
#include "fpdmodels.h"
#include "exposure/exposure_coordinator.h"

QT_BEGIN_NAMESPACE
namespace Ui {
    class MainWindow;
    class SystemSetting;
    class ExitSystem;
    class FpdSetting;
    class MaskWidget;
}
QT_END_NAMESPACE

class FrameReceiver;
struct FrameTag;
class ImageFrame;
class FrameStorage;
class CPZM_Fpd;
class DrController;
namespace ExposureRecovery { class ReadOnlyCheck; }
class MyController;
class SystemSetting;
class ExitSystem;
class FpdSetting;
class MaskWidget;

/**
 * @brief Demo 的设备与界面集成入口。在窗口线程处理业务，图像直接接收者只接管缓冲并排队。
 * DR 从 bindDrController、ConnectionControllerAndSetting 和 initializeController 追踪。
 * PZM 从 update_fpd_handler_on_new_model、ConnectionFPD 和 receiveFrame 追踪。
 * 替换界面时保留 operationPermissions、requestExposure 和 verifyControllerIdle 的调用约束。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT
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
    void onPzmConnectionTimeout();
    void onPxInfoUpdate(QString info_str);
    void onImgInfoDisplay(QString info_str, QString img_sn);

    bool update_exposureSelCombox_to_manual();
    void on_exposureSelCombox_currentIndexChanged(int index);
    void on_exposureUserInputDone(ExpoParamSettingDialog::expo_params_collection_t params);

    void on_exposureSelCombox_activated(int index);


public slots:
    void onWriteControllerDataFinished(int cmd_addr, bool ret, quint64 requestId);

private:
    void on_pzm_fpd_comm_sig(int evt, int sn_id = -1, QString sn_str = "");
    std::unique_ptr<FrameStorage> unsavedFrame;
    QWidget *saveActions;
    QString imageNum;
    void setupSaveActions();
    void retryFrameSave(const QString &directory);
    void finishFrameSave();
    void closeEvent(QCloseEvent *event) override;
    std::shared_ptr<FrameReceiver> frameReceiver;
    bool showFramePreview(const ImageFrame &frame, const QString &id);
    /** 仅在窗口线程处理。未确认帧隔离保存，当前帧保存失败时由 unsavedFrame 保留原图。 */
    void receiveFrame(const FrameTag &tag, const ImageFrame &frame);
    void on_pzm_fpd_fpd_batt_level_sig(int bat_remain, int bat_full);

    void InitActions();
    void loadBrightContrastAdjuster();
    bool ConnectionFPD();
    void disconnect_works();
    ExposureCoordinator::Permissions operationPermissions() const;
    void initializeController();
    void onParameterSyncSucceeded();
    void bindDrController();
    void bindMonitoringDisplay();
    void applyDurationRead(quint16 milliseconds, int index);
    void startControllerMonitoring();
    void onParameterFailure();
    QString parameterFailureMessage() const;
    void applyParameters(int key, int vol, int amt, int duration);
    /** 人工核对原设备后重新连接，由 ReadOnlyCheck 只读核对。失败时继续保留未完成记录。 */
    void verifyControllerIdle();
    void statusCheckFailed(const QString &reason);
    void receivedExposureStatus(quint16 status);
    void exposureUncertain(const QString &reason);
    void refreshDeviceControls();
    void reconnectController();
    /** 按钮、按键及 WebSocket 共用入口。返回 true 仅表示请求已受理，仍须等待状态通知，使用 PZM 时还须等待图像。 */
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

private:
    Ui::MainWindow *ui;
    int fpdConnectState;
    int controllerConnectState;
    bool changingSettings = false;
    bool editingManual = false;
    bool parametersConfirmed = false;
    QString controllerError;
    std::unique_ptr<ExposureRecovery::ReadOnlyCheck> recoveryCheck;
    QPushButton *syncButton;
    bool detectorResetRequired = false;
    bool reconnectPending = false;
    using ExposureState = ExposureCoordinator::State;
    ExposureCoordinator exposure;
    QTimer *exposureDeadline;
    QPushButton *verifyIdleButton;
    quint64 connectionAttempt = 0;
    MyController *controller;
    DrController *drController;
    SystemSetting *systemSetting;
    ExitSystem *exitSystem;
    FpdSetting *fpdSetting;
    MaskWidget *maskWidget;
    ExpoParamSettingDialog* expo_param_setting;
    LowBatteryWarning *lowBatteryWarning;
    QTimer * readExposureStatusTimer;
    QTimer * m_pzm_conn_timer;
    CPZM_Fpd *pzm_fpd_handler = nullptr;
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

    //InputMethod * m_inp_md;
    //QLineEdit * m_curr_editor = nullptr;
    fpd_model_info_t* m_curr_fpd_model = nullptr; // Owned by SettingCfg.


};

#endif // MAINWINDOW_H
