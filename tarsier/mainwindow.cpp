#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "systemsetting.h"
#include "exitsystem.h"
#include "fpdsetting.h"
#include "./pzm/pzm_fpd.h"
#include "mycontroller.h"
#include "settingcfg.h"
#include "maskwidget.h"
#include "common_tool_func.h"
#include "imageoperation.h"
#include <QDateTime>
#include <QSaveFile>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QCryptographicHash>
#include <QMutex>
#include <QUuid>
#include <limits>
#include <utility>
#include <QKeyEvent>
#include <QDebug>
#include <powrprof.h>
#include <QFileDialog>
#include <QSlider>
#include <QMessageBox>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QHostInfo>
#include <QStyle>
#include <QSignalBlocker>
#include <QMouseEvent>
#include <QDesktopServices>

#include "logger.h"

enum Enm_Controller_Address
{
    HSV = 0,                            //软硬件版本
    OTA = 1,                            //OTA升级
    BaudRate = 2,                       //波特率
    ServerAddress = 3,                  //设备地址
    State = 4,                          //状态
    VoltSet = 5,  					 	//5管电压设置值
    FilamentSet = 6,					//6 管设置值电流 （决定灯丝电流决定管电流）
    ExposureTime = 7,                   //曝光时间
    Voltmeter = 8,                      //管电压读出值
    Ammeter = 9,                        //管电流读出值
    RangeIndicationStatus = 10,         //范围指示状态
    ExposureStatus = 11,                //曝光状态
    RangeIndicationStart = 12,          //范围指示启动
    ExposureStart = 13,                 //曝光启动
    BatteryLevel = 14,                  //电池电量
    BatteryVoltmeter = 15,
    OilBoxTemperature = 16,             //电池电压高位
    Poweroff = 17,							//17 关机请求
    Fixpos = 18, 								//18 油盒温度低位
    Fixval = 19, 								//19 充能状态
    Workstatus = 20,						//20充能状态
    exposureCount = 21,                     //曝光次数
};


static const int sg_pzm_fpd_connection_time = 30; //30s.
//static float exposureTimeList[30]={0.13, 0.14, 0.15, 0.16, 0.17, 0.18, 0.19, 0.20, 0.25, 0.30,
//                                   0.35, 0.40, 0.45, 0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80,
//                                   0.85, 0.90, 0.95, 1.00, 1.05, 1.10, 1.15, 1.20, 1.25, 1.30};

static float exposureTimeList[MAX_EXPOSURE_DURA_STEP]={0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80,
                                        0.85, 0.90, 0.95, 1.00, 1.05, 1.10, 1.15, 1.20, 1.25, 1.30};
static quint16 durationMs(int index)
{
    return quint16(qRound(exposureTimeList[index] * 1000));
}
//static int rangeStatus=0;//范围指示未启动
//static bool dDriveState;//D盘是否存在
//static QImage *img=NULL;
static const char* sg_image_file_format_tif = ".tif";

static const char* sg_img_save_fail_err_msg_1 = "图片文件保存失败！";

namespace {
const QString pendingPath = QStringLiteral("data/.exposure-pending");

QByteArray controllerIdentity()
{
    const auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
    QString endpoint = cfg.hvCtrlIntfName;
    if (endpoint == gs_hvCtrlIntfName_NIC)
        endpoint += "/" + cfg.mb_tcp_ip_addr + "/" + QString::number(cfg.mb_tcp_port);
    endpoint += "/" + QString::number(cfg.serverAddress);
    return QCryptographicHash::hash(endpoint.toUtf8(), QCryptographicHash::Sha256).toHex();
}

bool recoveryMatches()
{
    QFile file(pendingPath);
    const auto identity = controllerIdentity();
    return !file.exists() || (file.open(QIODevice::ReadOnly) && file.size() == identity.size()
                              && file.readAll() == identity);
}

bool clearPendingExposure()
{
    return !QFile::exists(pendingPath) || (recoveryMatches() && QFile::remove(pendingPath));
}

bool markExposurePending()
{
    if (QFile::exists(pendingPath))
        return false;
    QSaveFile file(pendingPath);
    const auto identity = controllerIdentity();
    return file.open(QIODevice::WriteOnly) && file.write(identity) == identity.size() && file.commit();
}
}

// 回调入口仅记录收到帧时的上下文。SDK 没有提供采集编号，不能据此证明物理帧来源。
struct MainWindow::FrameTag
{
    quint64 attempt = 0;
    quint64 capture = 0;
    QString parameters;
    QString manufacturer;
    QString extension;
};

struct MainWindow::FrameInbox
{
    QMutex mutex;
    MainWindow *target = nullptr;
    FrameTag tag;
};

// 原始像素和首次生成的文件名一起保留。重试不从已反色、调窗的预览反推像素。
struct MainWindow::FrameFiles
{
    std::shared_ptr<char> pixels;
    QImage view;
    QString stem;
    QString extension;
    QString directory;

    bool save(QString destination) const
    {
        bool rawSaved = false;
        bool tiffSaved = false;
        QString rawDir = destination + "/" + extension.mid(1);
        if (mkpth_if_not_exists(rawDir))
        {
            QSaveFile raw(rawDir + "/" + stem + extension);
            const auto bytes = view.sizeInBytes();
            rawSaved = raw.open(QIODevice::WriteOnly) && raw.write(pixels.get(), bytes) == bytes && raw.commit();
        }
        if (mkpth_if_not_exists(destination))
        {
            QSaveFile tiff(destination + "/" + stem + sg_image_file_format_tif);
            tiffSaved = tiff.open(QIODevice::WriteOnly) && view.save(&tiff, "TIFF") && tiff.commit();
        }
        if (!rawSaved || !tiffSaved)
            DIY_LOG(LOG_ERROR, QString("PZM 保存结果：AOF=%1 TIFF=%2").arg(rawSaved).arg(tiffSaved));
        return rawSaved && tiffSaved;
    }
};

void MainWindow::setupSaveActions()
{
    // 常驻状态栏，不会被“下位机已空闲”等临时消息覆盖。
    saveActions = new QWidget(this);
    saveActions->setObjectName("unsavedFrameActions");
    auto *layout = new QHBoxLayout(saveActions);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(new QLabel(tr("原图未完整保存"), saveActions));
    auto *retry = new QPushButton(tr("重试保存"), saveActions);
    auto *saveAs = new QPushButton(tr("另存原图"), saveActions);
    auto *discard = new QPushButton(tr("放弃原图"), saveActions);
    retry->setObjectName("retryFrameSave");
    saveAs->setObjectName("saveFrameAs");
    discard->setObjectName("discardFrame");
    layout->addWidget(retry);
    layout->addWidget(saveAs);
    layout->addWidget(discard);
    statusBar()->addPermanentWidget(saveActions);
    connect(retry, &QPushButton::clicked, this, [this] {
        if (unsavedFrame)
            retryFrameSave(unsavedFrame->directory);
    });
    connect(saveAs, &QPushButton::clicked, this, &MainWindow::on_saveImage_clicked);
    connect(discard, &QPushButton::clicked, this, [this] {
        if (unsavedFrame && QMessageBox::warning(this, tr("放弃原图"),
                tr("未保存的原始像素将丢失，已写出的文件会保留。确定放弃？"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
            finishFrameSave();
    });
}

void MainWindow::retryFrameSave(const QString &directory)
{
    if (!unsavedFrame || directory.isEmpty())
        return;
    if (unsavedFrame->save(directory))
        finishFrameSave();
    else if (exposureState != ExposureState::Uncertain && fpdConnectState != ConnectError)
        statusBar()->showMessage(tr("保存未完成，请检查目录权限和剩余空间。"));
}

void MainWindow::finishFrameSave()
{
    unsavedFrame.reset();
    // 保存和设备结束的顺序不固定。若仍在采集或状态未知，交给原状态机清除记录。
    if (exposureState == ExposureState::Idle && parametersConfirmed && !clearPendingExposure())
    {
        exposureUncertain(tr("无法清除未完成记录"));
        return;
    }
    if (exposureState == ExposureState::Idle && fpdConnectState != ConnectError)
        statusBar()->clearMessage();
    refreshDeviceControls();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (unsavedFrame)
    {
        maskWidget->close();
        if (exposureState != ExposureState::Uncertain && fpdConnectState != ConnectError)
            statusBar()->showMessage(tr("退出前请先保存或明确放弃原图。"));
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::detachFrameInbox()
{
    if (frameInbox)
    {
        QMutexLocker lock(&frameInbox->mutex);
        frameInbox->target = nullptr;
    }
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    systemSetting = new SystemSetting(this);
    exitSystem = new ExitSystem(this);
    fpdSetting = new FpdSetting(this);
    auto &cfg = SettingCfg::getInstance();
    const auto &system = cfg.getSystemSettingCfg();
    if (cfg.baseConfigValid() && !cfg.selectionPending() && system.communicationValid()
            && SystemSetting::interfaceAvailable(system.hvCtrlIntfName))
        m_curr_fpd_model = cfg.currentFpdModel();
    controller=new MyController(this);
    maskWidget=new MaskWidget(this);

    /*set up exposure manual setting dialog parameters.*/
    ExpoParamSettingDialog::expo_params_validator_t expo_param_validator =
    {
        MIN_TUBE_VOL, MAX_TUBE_VOL, DEF_TUBE_VOL,
        MIN_TUBE_AMT, MAX_TUBE_AMT, DEF_TUBE_AMT,
        0,  MAX_EXPOSURE_DURA_STEP - 1, DEF_EXPOSURE_DURA_IDX,
        exposureTimeList,
        MAX_EXPOSURE_DURA_STEP,
        true,
    };
    expo_param_setting = new ExpoParamSettingDialog(this, &expo_param_validator);

    lowBatteryWarning=new LowBatteryWarning(this);
    // PZM 构造和“无”模式初始化都会修改本机网络，恢复原接口前不得执行。
    if (m_curr_fpd_model && !QFile::exists(pendingPath) && !update_fpd_handler_on_new_model(m_curr_fpd_model))
        m_curr_fpd_model = nullptr;

    imageOperation=new ImageOperation(this);
    readExposureStatusTimer = new QTimer(this);
    exposureDeadline = new QTimer(this);
    exposureDeadline->setObjectName("exposureDeadline");
    exposureDeadline->setSingleShot(true);
    exposureDeadline->setInterval(30000);
    connect(exposureDeadline, &QTimer::timeout, this, [this]() {
        if (exposureState == ExposureState::CheckingIdle)
            initialCheckFailed();
        else
            exposureUncertain(tr("等待设备状态超时"));
    });
    verifyIdleButton = new QPushButton(tr("重新核对下位机状态"), this);
    verifyIdleButton->setObjectName("verifyIdle");
    statusBar()->addPermanentWidget(verifyIdleButton);
    connect(verifyIdleButton, &QPushButton::clicked, this, &MainWindow::verifyControllerIdle);
    parameterDeadline = new QTimer(this);
    parameterDeadline->setSingleShot(true);
    parameterDeadline->setObjectName("parameterDeadline");
    parameterDeadline->setInterval(30000);
    connect(parameterDeadline, &QTimer::timeout, this, &MainWindow::parameterFailure);
    syncButton = new QPushButton(tr("重新同步参数"), this);
    syncButton->setObjectName("syncParameters");
    statusBar()->addPermanentWidget(syncButton);
    connect(syncButton, &QPushButton::clicked, this, &MainWindow::initializeController);
    setupSaveActions();
    readRangeStatusTimer=new QTimer(this);
    readVoltmeterAndAmmeterTimer=new QTimer(this);
    readBatteryLevelTimer=new QTimer(this);
    readChargeStateTimer=new QTimer(this);
    checkSleepAndShutdownTimer=new QTimer(this);
    tenMinutesTimer=new QTimer(this);

    m_pzm_conn_timer = new QTimer(this);
    m_pzm_conn_timer->setSingleShot(true);

    showImg=new QImage();
    //showImgTemp=new QImage();
    //    mTCPServer = new QTcpServer();
    //    mTCPSocket=new QTcpSocket();
    mWebSocketServer=new QWebSocketServer("WebSocketServer",QWebSocketServer::NonSecureMode, this);
    sleepState=false;
    imageShowState=false;
    //dDriveState=false;
    InitActions();

    ui->volSet->installEventFilter(this);
    ui->amSet->installEventFilter(this);
}


MainWindow::~MainWindow()
{
    // 先断开设备信号，避免控制器析构时同步通知已经释放的界面。
    for (auto *timer : findChildren<QTimer *>(QString(), Qt::FindDirectChildrenOnly))
        timer->stop();
    detachFrameInbox();
    controller->disconnect(this);
    if (pzm_fpd_handler)
        pzm_fpd_handler->disconnect(this);
    delete controller;
    delete pzm_fpd_handler;
    delete showImg;
    // 其余 QObject 子对象由 Qt 管理。
    delete ui;
}

void MainWindow::InitActions(){
    this->setWindowFlags(Qt::Dialog|Qt::FramelessWindowHint);
    this->setFixedSize(1024, 600);
    //ui->scrollArea->setFixedSize(780,470);
    ui->preview->setFixedSize(780,470);
    ui->chargeState->setFixedSize(129,32);
    ui->batteryLevel->setFixedSize(129,32);
    ui->fpdbatteryLevel->setFixedSize(129,32);
    //ui->voltmeter->setFixedSize(129,32);
    //ui->ammeter->setFixedSize(129,32);


    wwVal= new QLabel(ui->preview);
    wwVal->setText("WW:");
    wwVal->setGeometry(700,10,80,20);
    wwVal->setStyleSheet("color:rgb(1,91,206);");
    wlVal= new QLabel(ui->preview);
    wlVal->setText("WL:");
    wlVal->setGeometry(700,30,80,20);
    wlVal->setStyleSheet("color:rgb(1,91,206);");

    wwwlButton = new QPushButton(ui->preview);
    //wwwlButton->setText("窗宽窗位");
    wwwlButton->setCheckable(true);
    wwwlButton->setGeometry(700,50,58,59);
    wwwlButton->setFlat(true);
    wwwlButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/wwwl.png)");
    connect(wwwlButton, &QPushButton::clicked, this,&MainWindow::onWWWLButtonClicked);
    zoomButton = new QPushButton(ui->preview);
    //zoomButton->setText("缩放");
    zoomButton->setCheckable(true);
    zoomButton->setGeometry(700,110,58,59);
    zoomButton->setFlat(true);
    zoomButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/zoom.png)");
    connect(zoomButton, &QPushButton::clicked, this,&MainWindow::onZoomButtonClicked);
    translationButton = new QPushButton(ui->preview);
    //translationButton->setText("平移");
    translationButton->setCheckable(true);
    translationButton->setGeometry(700,170,58,59);
    translationButton->setFlat(true);
    translationButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/translation.png)");
    connect(translationButton, &QPushButton::clicked, this,&MainWindow::onTranslationButtonClicked);
    rotateButton = new QPushButton(ui->preview);
    //rotateButton->setText("旋转");
    rotateButton->setGeometry(700,230,58,59);
    rotateButton->setFlat(true);
    rotateButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/rotate.png)");
    connect(rotateButton, &QPushButton::clicked, this,&MainWindow::onRotateButtonClicked);
    antiColorButton = new QPushButton(ui->preview);
    //antiColorButton->setText("反色");
    antiColorButton->setCheckable(true);
    antiColorButton->setGeometry(700,290,58,59);
    antiColorButton->setFlat(true);
    antiColorButton->setChecked(true);
    antiColorButton->setStyleSheet("border-image: url(:/images/invert_checked.png)");
    //antiColorButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/invert.png)");
    connect(antiColorButton, &QPushButton::clicked, this,&MainWindow::onAntiColorButtonClicked);
    resetButton = new QPushButton(ui->preview);
    //resetButton->setText("重置");
    resetButton->setGeometry(700,350,58,59);
    resetButton->setFlat(true);
    resetButton->setStyleSheet("width:58px;height:59px;border-image: url(:/images/reset.png)");
    connect(resetButton, &QPushButton::clicked, this,&MainWindow::onRestButtonClicked);

    px_info_lbl = new QLabel(ui->preview);
    px_info_lbl->setAlignment(Qt::AlignRight);
    px_info_lbl->setStyleSheet("color:rgb(1,91,206);");
    px_info_lbl->setGeometry(660, 410, 120, 30);

    img_info_lbl = new QLabel(ui->preview);
    img_info_lbl->setAlignment(Qt::AlignRight);
    img_info_lbl->setStyleSheet("color:rgb(1,91,206);");
    img_info_lbl->setGeometry(660, 440, 120, 30);
    /*
    wwVal->hide();
    wlVal->hide();
    rotateButton->hide();
    wwwlButton->hide();
    antiColorButton->hide();
    zoomButton->hide();
    translationButton->hide();
    resetButton->hide();
    */
    show_image_op_info_widgets(false);



    //loadBrightContrastAdjuster();//使用窗宽窗位调节，取消原有的亮度对比度调节组件的加载
    /*
    QString info = QHostInfo::localHostName();
    QHostInfo ip = QHostInfo::fromName(info);
    foreach(QHostAddress addr, ip.addresses())
    {
        if(addr.protocol() == QAbstractSocket::IPv4Protocol)
            ui->IPaddr->setText("IP:" + addr.toString());
    }
    */
    refresh_ip_addr();

    //加载qss
    QFile file(":/qss/main-style.qss");
    file.open(QFile::ReadOnly);
    QString qss = file.readAll();
    qApp->setStyleSheet(qss);
    file.close();
    fpdConnectState=Enm_Connect_State::Disconnected;
    controllerConnectState=Enm_Connect_State::Disconnected;
    refreshDeviceControls();
    ui->systemSetting->setText(NULL);
    ui->fpdSetting->setText(NULL);
    ui->connect->setText(NULL);
    ui->saveImage->setText(NULL);
    ui->saveImage->setEnabled(false);
    ui->exitSystem->setText(NULL);
    ui->exposure->setText(NULL);
    ui->range->setText(NULL);
    ui->chargeState->setAlignment(Qt::AlignCenter);
    ui->chargeState->setPixmap(QPixmap(":/images/red.png"));
    //ui->batteryLevel->setValue(100);
    //ui->batteryLevel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#90EE90}");
    ui->batteryLevel->setText(QString("%1%").arg(100));
    ui->fpdbatteryLevel->setText(QString("%1%").arg(100));
    ui->voltmeter->setText(QString("%1").arg(0));
    ui->ammeter->setText(QString("%1").arg(0));
    ui->exposureTimeRead->setText(QString("%1").arg(0));
    connect(fpdSetting, &FpdSetting::maskWidgetClosed, this,&MainWindow::onQDialogClosed);
    connect(exitSystem, &ExitSystem::maskWidgetClosed, this,&MainWindow::onQDialogClosed);
    connect(exitSystem, &ExitSystem::shutdown_system, this,&MainWindow::on_shutdown_system);
    connect(expo_param_setting, &QDialog::finished, this, [this] {
        editingManual = false;
        maskWidget->close();
        const QSignalBlocker blocker(ui->exposureSelCombox);
        const int key = SettingCfg::getInstance().getSystemSettingCfg().currExposureOpt;
        ui->exposureSelCombox->setCurrentIndex(ui->exposureSelCombox->findData(key));
        refreshDeviceControls();
    });
    connect(expo_param_setting, &ExpoParamSettingDialog::userInputDone,
            this, &MainWindow::on_exposureUserInputDone);

    connect(lowBatteryWarning, &LowBatteryWarning::maskWidgetClosed, this,&MainWindow::onQDialogClosed);
    connect(lowBatteryWarning, &LowBatteryWarning::tenMinutesTimerStarted, this,&MainWindow::onTenMinutesTimerStarted);

    connect(controller,&MyController::modbusErrorOccurred,this,&MainWindow::onErrorOccurred);
    connect(controller,&MyController::readDataFinished,this,&MainWindow::onReadControllerDataFinished);
    connect(controller,&MyController::writeDataFinished,this,&MainWindow::onWriteControllerDataFinished);
    connect(controller,&MyController::modbusStateChanged,this,&MainWindow::onControllerConnectStateChanged);

    connect(readExposureStatusTimer, &QTimer::timeout, this, &MainWindow::onReadExposureStatusTimerOutTime);
    connect(readRangeStatusTimer, &QTimer::timeout, this, &MainWindow::onReadRangeStatusTimerOutTime);
    connect(readVoltmeterAndAmmeterTimer, &QTimer::timeout, this, &MainWindow::onReadVoltmeterAndAmmeterTimerOutTime);
    connect(readBatteryLevelTimer, &QTimer::timeout, this, &MainWindow::onReadBatteryLevelTimerOutTime);
    connect(readChargeStateTimer, &QTimer::timeout, this, &MainWindow::onReadChargeStateTimerOutTime);
    connect(tenMinutesTimer, &QTimer::timeout, this, &MainWindow::onTenMinutesTimerOutTime);
    connect(m_pzm_conn_timer, &QTimer::timeout, this, &MainWindow::onPzmConnectionTimeout);

    connect(imageOperation,&ImageOperation::imageCreateFinshed,this,&MainWindow::onImageCreateFinshed);

    connect(ui->preview,&ImageLabel::imageLoaded,this,&MainWindow::onImageLoaded);
    connect(ui->preview,&ImageLabel::wwwlChanged,this,&MainWindow::onWwwlChanged);
    connect(ui->preview,&ImageLabel::pxInfoUpdate,this,&MainWindow::onPxInfoUpdate);
    connect(ui->preview,&ImageLabel::imgInfoDisplay,this,&MainWindow::onImgInfoDisplay);


    /*setup exposure user options combox.*/
    setup_exposure_options_combox();

    timestamp=QDateTime::currentDateTime();
    connect(checkSleepAndShutdownTimer, &QTimer::timeout, this, &MainWindow::onCheckSleepAndShutdownTimerOutTime);
    if(!checkSleepAndShutdownTimer->isActive()){
        checkSleepAndShutdownTimer->setInterval(5*1000);
        checkSleepAndShutdownTimer->start();
    }
    auto &cfg = SettingCfg::getInstance();
    const auto &system = cfg.getSystemSettingCfg();
    if (!cfg.baseConfigValid())
        statusBar()->showMessage(tr("基础配置无效，未连接设备。请修复 data/base.xml 后重启。"));
    else if (!cfg.getExposureOptsCfg().contains(system.currExposureOpt))
        statusBar()->showMessage(tr("原曝光选项不可用，请重新选择参数并确认系统设置。"));
    else if (!SystemSetting::interfaceAvailable(system.hvCtrlIntfName))
        statusBar()->showMessage(tr("下位机接口 %1 不可用，请在系统设置中选择接口。").arg(system.hvCtrlIntfName));
    else if (!system.communicationValid())
        statusBar()->showMessage(tr("下位机通信配置无效，请检查 settingCfg.ini 后重启。"));
    else if (m_curr_fpd_model)
        ConnectionControllerAndSetting();
    else
        statusBar()->showMessage(tr("请在系统设置中选择探测器，当前未连接设备。"));

#ifndef TARSIER_OFFLINE_TEST
    if(!mWebSocketServer->listen(QHostAddress::Any,65432)){
        QMessageBox::information(this, "QT网络WebSocket通信", "服务器端监听65432端口失败！");
        return;
    }
    connect(mWebSocketServer,SIGNAL(newConnection()),this,SLOT(onNewConnectioned()));
#endif
}

/**
 * @brief MainWindow::loadBrightContrastAdjuster 载入亮度对比度调节器
 */
void MainWindow::loadBrightContrastAdjuster()
{
    brightAdd = new QPushButton(ui->preview);
    //brightAdd->setText("亮度+");
    brightAdd->setGeometry(700,100,24,24);
    brightAdd->setFlat(true);
    brightAdd->setStyleSheet("background-repeat: no-repeat;background-position: center;background-image: url(:/images/up.png)");
    connect(brightAdd, SIGNAL(clicked()), this,SLOT(onBrightAddClicked()));
    brightLabel = new QLabel(ui->preview);
    brightLabel->setText("亮度");
    QFont font( "Microsoft YaHei", 12, 60);
    brightLabel->setFont(font);
    brightLabel->setStyleSheet("color:#015BCE");
    brightLabel->setGeometry(680,200,50,20);
    brightSlider=new QSlider(Qt::Vertical,ui->preview);
    brightSlider->setMinimum(-100);
    brightSlider->setMaximum(100);
    brightSlider->setPageStep(10);
    brightSlider->setValue(0);
    brightSlider->setGeometry(730,135,10,150);
    connect(brightSlider, &QSlider::valueChanged, this,&MainWindow::onBrightChanged);
    brightSub = new QPushButton(ui->preview);
    //brightSub->setText("亮度-");
    brightSub->setGeometry(700,300,24,24);
    brightSub->setFlat(true);
    brightSub->setStyleSheet("background-repeat: no-repeat;background-position: center;background-image: url(:/images/down.png)");
    connect(brightSub, SIGNAL(clicked()), this,SLOT(onBrightSubClicked()));
    contrastSub = new QPushButton(ui->preview);
    //contrastSub->setText("对比度-");
    contrastSub->setGeometry(220,430,24,24);
    contrastSub->setFlat(true);
    contrastSub->setStyleSheet("background-repeat: no-repeat;background-position: center;background-image: url(:/images/left.png)");
    connect(contrastSub, SIGNAL(clicked()), this,SLOT(onContrastSubClicked()));
    contrastLabel = new QLabel(ui->preview);
    contrastLabel->setText("对比度");
    contrastLabel->setFont(font);
    contrastLabel->setStyleSheet("color:#015BCE");
    contrastLabel->setGeometry(375,400,50,20);
    contrastSlider=new QSlider(Qt::Horizontal,ui->preview);
    contrastSlider->setMinimum(0);
    contrastSlider->setMaximum(100);
    contrastSlider->setPageStep(5);
    contrastSlider->setValue(0);
    contrastSlider->setGeometry(300,430,200,10);
    connect(contrastSlider, &QSlider::valueChanged, this,&MainWindow::onContrastChanged);
    contrastAdd = new QPushButton(ui->preview);
    //contrastAdd->setText("对比度+");
    contrastAdd->setGeometry(520,430,24,24);
    contrastAdd->setFlat(true);
    contrastAdd->setStyleSheet("background-repeat: no-repeat;background-position: center;background-image: url(:/images/right.png)");
    connect(contrastAdd, SIGNAL(clicked()), this,SLOT(onContrastAddClicked()));
    brightAdd->hide();
    brightLabel->hide();
    brightSlider->hide();
    brightSub->hide();
    contrastSub->hide();
    contrastLabel->hide();
    contrastSlider->hide();
    contrastAdd->hide();
}


bool MainWindow::ConnectionFPD()
{
    if (!m_curr_fpd_model || m_curr_fpd_model->sid != FPD_SID_PZM_STATIC || QFile::exists(pendingPath))
        return false;
    // 带未完成记录重启时，直到用户主动连接才补建探测器对象。
    if (!pzm_fpd_handler && !update_fpd_handler_on_new_model(m_curr_fpd_model))
        return false;

    refresh_ip_addr();
    const auto &cfg = SettingCfg::getInstance().getFpdSettingCfg();
    // 排队中的旧连接事件不能改变新一轮连接的状态。
    const quint64 attempt = ++connectionAttempt;
    {
        QMutexLocker lock(&frameInbox->mutex);
        frameInbox->tag.attempt = attempt;
        frameInbox->tag.capture = 0;
        frameInbox->tag.parameters.clear();
    }
    connect(pzm_fpd_handler, &CPZM_Fpd::pzm_fpd_comm_sig, this,
            [this, attempt](int evt, int sn, const QString &text) {
                if (attempt == connectionAttempt)
                    on_pzm_fpd_comm_sig(evt, sn, text);
            }, Qt::QueuedConnection);
    if (!pzm_fpd_handler->connect_to_fpd(m_curr_fpd_model, cfg.fpd_conn_media))
    {
        ++connectionAttempt;
        disconnect(pzm_fpd_handler, &CPZM_Fpd::pzm_fpd_comm_sig, this, nullptr);
        return false;
    }

    // SDK initialization succeeded. Wait for EVENT_LINKUP before marking it connected.
    m_pzm_conn_timer->start(sg_pzm_fpd_connection_time * 1000);
    return true;
}

void MainWindow::onWriteControllerDataFinished(int cmd_addr, bool ret, quint64 requestId)
{
    if (requestId && parameterWrites.value(cmd_addr) == requestId)
    {
        if (fpdConnectState == ConnectError || fpdConnectState == Disconnecting
                || controllerConnectState != Connected)
            return;
        if (!ret)
        {
            parameterFailure();
            return;
        }
        parameterWrites.remove(cmd_addr);
        if (parameterWrites.isEmpty())
        {
            parameterDeadline->stop();
            if (!clearPendingExposure())
            {
                exposureUncertain(tr("无法清除未完成记录"));
                return;
            }
            parametersConfirmed = true;
            statusBar()->showMessage(tr("下位机参数已确认"), 5000);
            startControllerMonitoring();
            refreshDeviceControls();
        }
        return;
    }
    if (cmd_addr != Enm_Controller_Address::ExposureStart || !requestId || requestId != exposureWriteId)
        return;
    exposureWriteId = 0;
    if (!ret || !devicesReady())
    {
        exposureUncertain(tr("下位机写入失败或连接已改变"));
        return;
    }
    if (exposureState == ExposureState::FinishedBeforeReply)
    {
        // 不能为已经结束的操作补发采集请求。
        exposureUncertain(tr("写入回复晚于设备结束状态，请检查本次采集"));
        return;
    }
    exposureState = exposureState == ExposureState::BusyBeforeReply
            ? ExposureState::Busy : ExposureState::AwaitingBusy;
    if (m_curr_fpd_model->sid == FPD_SID_PZM_STATIC)
    {
        waitingForImage = true;
        activeCapture = requestId;
        {
            QMutexLocker lock(&frameInbox->mutex);
            frameInbox->tag.capture = activeCapture;
            frameInbox->tag.parameters = get_exposure_info_str();
        }
        if (!pzm_fpd_handler->start_aed_acquiring())
            exposureUncertain(tr("PZM 采集失败"));
    }
}

void MainWindow::receivedExposureStatus(quint16 status)
{
    if (exposureState == ExposureState::CheckingIdle)
    {
        if (status != 0)
        {
            exposureUncertain(tr("下位机仍忙，未写入参数"));
            return;
        }
        exposureDeadline->stop();
        exposureState = ExposureState::Idle;
        initializeController();
        return;
    }
    if (exposureState == ExposureState::Verifying)
    {
        if (status != 0)
            exposureUncertain(tr("下位机仍忙"));
        else
        {
            // 新会话只核对，不自动重写参数。保留总超时覆盖第二次读取。
            parameterReadId = ++nextRequestId;
            controller->readData(VoltSet, 3, SettingCfg::getInstance().getSystemSettingCfg().serverAddress,
                                 parameterReadId);
        }
        return;
    }
    if (status != 0)
    {
        if (exposureState == ExposureState::AwaitingReply)
            exposureState = ExposureState::BusyBeforeReply;
        else if (exposureState == ExposureState::AwaitingBusy)
            exposureState = ExposureState::Busy;
        statusBar()->showMessage(tr("下位机曝光中"), 10000);
    }
    else if (exposureState == ExposureState::BusyBeforeReply)
    {
        exposureState = ExposureState::FinishedBeforeReply;
        readExposureStatusTimer->stop();
    }
    else if (exposureState == ExposureState::Busy)
    {
        if (waitingForImage)
        {
            readExposureStatusTimer->stop();
            exposureState = ExposureState::AwaitingImage;
            statusBar()->showMessage(tr("下位机已空闲，等待探测器图像"));
            return;
        }
        resetExposure();
        if (exposureState == ExposureState::Idle)
            statusBar()->showMessage(tr("下位机曝光已结束"), 5000);
    }
}

void MainWindow::initialCheckFailed()
{
    // 仅限首次只读核对，确认忙、正在恢复或已经发送请求时仍严格锁定。
    if (QFile::exists(pendingPath))
    {
        exposureUncertain(tr("未完成操作仍需核对"));
        return;
    }
    exposureDeadline->stop();
    statusReadId = 0;
    parametersConfirmed = false;
    exposureState = ExposureState::CheckFailed;
    if (controllerConnectState == Connected)
        controller->DisconnectionController();
    if (controllerConnectState == Disconnected)
        exposureState = ExposureState::Idle;
    refreshDeviceControls();
    statusBar()->showMessage(tr("首次读取状态失败，未写入参数。请在系统设置中重新选择接口。"));
}

void MainWindow::exposureUncertain(const QString &reason)
{
    readExposureStatusTimer->stop();
    exposureDeadline->stop();
    exposureWriteId = statusReadId = parameterReadId = 0;
    if (waitingForImage && fpdConnectState == Connected)
        detectorResetRequired = true;
    activeCapture = 0;
    waitingForImage = false;
    exposureState = ExposureState::Uncertain;
    stopControllerMonitoring();
    parametersConfirmed = false;
    if (controllerConnectState == Connected || controllerConnectState == Connecting)
        controller->DisconnectionController();
    refreshDeviceControls();
    DIY_LOG(LOG_ERROR, reason);
    statusBar()->showMessage(reason + (detectorResetRequired ? tr("，请先断开探测器。") : tr("，设备状态未确认。")));
}

void MainWindow::verifyControllerIdle()
{
    if (exposureState != ExposureState::Uncertain || unsavedFrame || detectorResetRequired || fpdConnectState == ConnectError)
        return;
    if (!recoveryMatches())
    {
        statusBar()->showMessage(tr("未完成记录与当前接口不符，请检查原下位机配置。"));
        return;
    }
    exposureState = ExposureState::Verifying;
    exposureDeadline->start();
    refreshDeviceControls();
    if (controllerConnectState != Disconnected
            || !SystemSetting::interfaceAvailable(SettingCfg::getInstance().getSystemSettingCfg().hvCtrlIntfName)
            || controller->ConnectionController() != 0)
        exposureUncertain(tr("无法重新连接原下位机接口"));
}

bool MainWindow::devicesReady() const
{
    if (!parametersConfirmed || editingManual || detectorResetRequired
            || !SettingCfg::getInstance().baseConfigValid() || changingSettings || reconnectPending
            || !m_curr_fpd_model || controllerConnectState != Connected
            || m_curr_fpd_model != SettingCfg::getInstance().currentFpdModel())
        return false;
    if (m_curr_fpd_model->sid == FPD_SID_NONE)
        return fpdConnectState == Disconnected;
    return m_curr_fpd_model->sid == FPD_SID_PZM_STATIC && fpdConnectState == Connected
            && pzm_fpd_handler && pzm_fpd_handler->pzm_fpd_obj_init_ok()
            && pzm_fpd_handler->library_loaded()
            && SettingCfg::getInstance().getFpdSettingCfg().trigger == PZM_TRIGGER_MODE_AED;
}

bool MainWindow::canExpose() const
{
    return !unsavedFrame && exposureState == ExposureState::Idle && devicesReady();
}

bool MainWindow::canEditParameters() const
{
    return !unsavedFrame && parameterWrites.isEmpty() && !editingManual && SettingCfg::getInstance().baseConfigValid()
            && !changingSettings && !reconnectPending
            && exposureState == ExposureState::Idle
            && (fpdConnectState == Connected || fpdConnectState == Disconnected)
            && (controllerConnectState == Connected || controllerConnectState == Disconnected);
}

bool MainWindow::canWriteParameters() const
{
    return canEditParameters() && controllerConnectState == Connected && m_curr_fpd_model
            && m_curr_fpd_model == SettingCfg::getInstance().currentFpdModel();
}

bool MainWindow::canChangeSettings() const
{
    return canEditParameters() && fpdConnectState == Disconnected
            && (!m_curr_fpd_model || !QFile::exists(pendingPath));
}

void MainWindow::refreshDeviceControls()
{
    const bool settings = canChangeSettings();
    const bool pzm = m_curr_fpd_model && m_curr_fpd_model->sid == FPD_SID_PZM_STATIC;
    const bool expose = canExpose();
    const bool range = canWriteParameters() && parametersConfirmed;
    syncButton->setVisible(canWriteParameters() && !parametersConfirmed);
    const bool edit = canEditParameters();
    ui->exposureSelCombox->setEnabled(edit);
    ui->volSet->setEnabled(edit);
    ui->amSet->setEnabled(edit);
    ui->exposureSettingLineEdit->setEnabled(edit);
    saveActions->setVisible(bool(unsavedFrame));
    verifyIdleButton->setVisible(!unsavedFrame && exposureState == ExposureState::Uncertain && !detectorResetRequired && fpdConnectState != ConnectError);
    verifyIdleButton->setEnabled(controllerConnectState == Disconnected && fpdConnectState != Disconnecting);
    ui->systemSetting->setEnabled(settings);
    ui->fpdSetting->setEnabled(settings && pzm);
    ui->systemSetting->setStyleSheet(settings ? "border-image: url(:/images/systemSetting-able.png)"
                                            : "border-image: url(:/images/systemSetting-disable.png)");
    ui->fpdSetting->setStyleSheet(settings && pzm ? "border-image: url(:/images/fpdSetting-able.png)"
                                                  : "border-image: url(:/images/fpdSetting-disable.png)");
    const bool connected = fpdConnectState == Connected;
    const bool allowConnect = pzm && (connected || !QFile::exists(pendingPath))
            && parameterWrites.isEmpty() && !editingManual && !changingSettings && !reconnectPending
            && (controllerConnectState == Connected || controllerConnectState == Disconnected)
            && (exposureState == ExposureState::Idle || (connected && exposureState == ExposureState::Uncertain))
            && (fpdConnectState == Disconnected || connected);
    ui->connect->setEnabled(allowConnect);
    ui->connect->setStyleSheet(QString("border-image: url(:/images/%1%2.png)")
                               .arg(connected || fpdConnectState == Disconnecting ? "disconnect" : "connect")
                               .arg(allowConnect ? "" : "-disable"));
    ui->exposure->setEnabled(expose);
    ui->exposure->setStyleSheet(expose ? "border-image: url(:/images/exposure-able.png)"
                                       : "border-image: url(:/images/exposure-disable.png)");
    ui->range->setEnabled(range);
    ui->range->setStyleSheet(!range ? "border-image: url(:/images/range-disable.png)"
                                    : ui->range->isChecked() ? "border-image: url(:/images/range-able-check.png)"
                                                             : "border-image: url(:/images/range-able.png)");
}

void MainWindow::resetExposure()
{
    // 空闲但参数不一致时，保留记录直到用户重新同步且收到全部确认。
    if (parametersConfirmed && !unsavedFrame && !clearPendingExposure())
    {
        exposureUncertain(tr("无法清除未完成记录"));
        return;
    }
    activeCapture = 0;
    waitingForImage = false;
    exposureState = ExposureState::Idle;
    exposureWriteId = statusReadId = 0;
    exposureDeadline->stop();
    readExposureStatusTimer->stop();
    if (parametersConfirmed && controllerConnectState == Connected)
        startControllerMonitoring();
    refreshDeviceControls();
}

bool MainWindow::requestExposure()
{
    if (!canExpose())
        return false;
    // 写入前持久化，进程被强制结束时也必须进入只读恢复流程。
    if (!markExposurePending())
    {
        exposureUncertain(tr("无法建立未完成记录，未发送请求"));
        return false;
    }
    clear_preview_area();
    // 写请求可能同步返回，先锁定入口，再交给下位机。
    stopControllerMonitoring();
    exposureState = ExposureState::AwaitingReply;
    exposureWriteId = ++nextRequestId;
    exposureDeadline->start();
    // 最短曝光时间为 500 ms，原一秒轮询可能漏掉整个忙状态。
    readExposureStatusTimer->start(200);
    refreshDeviceControls();
    const int serverAddress = SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    if (!controller->writeData(Enm_Controller_Address::ExposureStart, 1, serverAddress, {2}, exposureWriteId))
    {
        exposureUncertain(tr("下位机写入失败"));
        return false;
    }
    return exposureState != ExposureState::Uncertain;
}

/**
 * @brief MainWindow::keyPressEvent 监听键盘事件
 * @param k
 */
void MainWindow::keyPressEvent(QKeyEvent * k){
    if (k->isAutoRepeat() && (k->key() == Qt::Key_Pause || k->key() == Qt::Key_VolumeUp))
        return;
    DIY_LOG(LOG_INFO, QString("按键事件:%1").arg(k->key()));
    if(k->key()==Qt::Key_Pause && fpdConnectState==Enm_Connect_State::Connected){//暂停键
        on_exposure_clicked();
    }else if(k->key()==Qt::Key_VolumeUp && controllerConnectState==Enm_Connect_State::Connected){//音量+
        on_exposure_clicked();
    }else if(k->key()==Qt::Key_VolumeDown && controllerConnectState==Enm_Connect_State::Connected){//音量-
    }else if(k->key()==Qt::Key_D){
        //ui->preview->brightAddImage();
    }else if(k->key()==Qt::Key_A){
        //ui->preview->brightSubImage();
    }else if(k->key()==Qt::Key_W){
        //ui->preview->contrastAddImage();
    }else if(k->key()==Qt::Key_S){
        //ui->preview->contrastSubImage();
    }else if(k->key()==Qt::Key_Plus){
        ui->preview->OnZoomInImage();
    }else if(k->key()==Qt::Key_Minus){
        ui->preview->OnZoomOutImage();
    }
}

void MainWindow::disconnect_works()
{
    if (fpdConnectState != Connected && fpdConnectState != Connecting)
        return;
    m_pzm_conn_timer->stop();
    ++connectionAttempt;
    onFpdConnectStateChanged(Disconnecting);
    if (pzm_fpd_handler)
        disconnect(pzm_fpd_handler, &CPZM_Fpd::pzm_fpd_comm_sig, this, nullptr);
    if (!pzm_fpd_handler || !pzm_fpd_handler->disconnect_from_fpd(m_curr_fpd_model))
    {
        // SDK 即使报告关闭失败也可能已卸载，禁止再次调用或切换型号。
        onFpdConnectStateChanged(ConnectError);
        return;
    }
    // 保留原有的五秒冷却时间，不阻塞界面。
    QTimer::singleShot(5000, Qt::PreciseTimer, this, [this]() {
        if (fpdConnectState == Disconnecting)
            onFpdConnectStateChanged(Disconnected);
    });
}

void MainWindow::on_connect_clicked()
{
    if (!ui->connect->isEnabled())
        return;
    if (fpdConnectState == Connected)
        disconnect_works();
    else if (fpdConnectState == Disconnected)
    {
        onFpdConnectStateChanged(Connecting);
        if (!ConnectionFPD())
            onFpdConnectStateChanged(Disconnected);
    }
}

void MainWindow::onFpdConnectStateChanged(int state)
{
    fpdConnectState = state;
    if (state == Disconnected)
        detectorResetRequired = false;
    if ((state == Disconnecting || state == ConnectError) && !parameterWrites.isEmpty())
        parameterFailure();
    if (state == ConnectError)
        stopControllerMonitoring();
    if (state == Disconnecting && exposureState != ExposureState::Idle)
        exposureUncertain(tr("探测器连接中断"));
    refreshDeviceControls();
    switch (state)
    {
    case Connected: statusBar()->showMessage(tr("探测器已连接"), 5000); break;
    case Connecting: statusBar()->showMessage(tr("正在连接探测器..."), 5000); break;
    case Disconnecting: statusBar()->showMessage(tr("探测器断开中"), 5000); break;
    case Disconnected: statusBar()->showMessage(tr("探测器已断开"), 5000); break;
    case ConnectError:
        DIY_LOG(LOG_ERROR, "PZM disconnect failed.");
        statusBar()->showMessage(tr("探测器断开失败，设备操作已停用，请重启程序。"));
        break;
    }
}

void MainWindow::onControllerConnectStateChanged(int state)
{
    if (controllerConnectState == state)
        return;
    controllerConnectState = state;
    if (state == Disconnected || state == Disconnecting || state == ConnectError)
    {
        stopControllerMonitoring();
        timeReadId = 0;
        discardTimeRead = false;
        if (!parameterWrites.isEmpty())
            parameterSyncFailed = true;
        parameterWrites.clear();
        parameterDeadline->stop();
        parametersConfirmed = false;
        if (exposureState == ExposureState::CheckingIdle || exposureState == ExposureState::CheckFailed)
        {
            initialCheckFailed();
            return;
        }
        if (exposureState == ExposureState::Idle && QFile::exists(pendingPath))
        {
            exposureUncertain(tr("下位机连接中断，仍有未完成记录"));
            return;
        }
        if (exposureState != ExposureState::Idle)
        {
            if (exposureState != ExposureState::Uncertain)
                exposureUncertain(tr("下位机连接中断"));
            else
                refreshDeviceControls();
            return;
        }
    }
    refreshDeviceControls();
    if (state == Disconnected && reconnectPending)
    {
        reconnectPending = false;
        ConnectionControllerAndSetting();
        refreshDeviceControls();
        return;
    }
    if (state == Connected && exposureState == ExposureState::Verifying)
    {
        onReadExposureStatusTimerOutTime();
        return;
    }
    if (fpdConnectState == ConnectError)
        return;
    if (state == Disconnected && parameterSyncFailed)
    {
        statusBar()->showMessage(tr("参数未确认，请在系统设置中重新连接下位机。"));
        return;
    }
    if (state == Connected && canWriteParameters())
    {
        exposureState = ExposureState::CheckingIdle;
        exposureDeadline->start();
        refreshDeviceControls();
        onReadExposureStatusTimerOutTime();
        return;
    }
    switch (state)
    {
    case Connected: statusBar()->showMessage(tr("下位机控制器已连接"), 5000); break;
    case Connecting: statusBar()->showMessage(tr("下位机控制器连接中"), 5000); break;
    case Disconnecting: statusBar()->showMessage(tr("下位机控制器断开中"), 5000); break;
    case Disconnected: statusBar()->showMessage(tr("下位机控制器已断开"), 5000); break;
    }
}

/**
 * @brief MainWindow::onErrorOccurred 错误信息展示
 * @param errorInfo 错误信息
 */
void MainWindow::onErrorOccurred(QString errorInfo){
    if (fpdConnectState != ConnectError && exposureState != ExposureState::Uncertain)
        statusBar()->showMessage(errorInfo, 5000);
    DIY_LOG(LOG_ERROR, QString("onErrorOccurred: %1.").arg(errorInfo));
}


/**
 * @brief MainWindow::onReadControllerDataFinished 读取下位机控制器中的数据完成
 * @param map 返回的值
 */
void MainWindow::onReadControllerDataFinished(QMap<int, quint16> map, quint64 requestId){
    if (controllerConnectState != Connected)
        return;
    if (requestId && requestId == parameterReadId)
    {
        parameterReadId = 0;
        if (map.size() != 3 || !map.contains(VoltSet) || !map.contains(FilamentSet) || !map.contains(ExposureTime))
        {
            exposureUncertain(tr("无法核对下位机参数"));
            return;
        }
        const auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        parametersConfirmed = map.value(VoltSet) == cfg.tubeVol && map.value(FilamentSet) == cfg.tubeAmt
                && map.value(ExposureTime) == durationMs(cfg.exposureTimeIndex);
        resetExposure();
        if (exposureState != ExposureState::Idle)
            return;
        statusBar()->showMessage(parametersConfirmed ? tr("已核对空闲状态及参数") : tr("参数不一致，请重新同步参数"));
        return;
    }
    if (requestId && requestId == statusReadId)
    {
        statusReadId = 0;
        if (map.size() != 1 || !map.contains(ExposureStatus))
        {
            if (exposureState == ExposureState::CheckingIdle)
                initialCheckFailed();
            else
                exposureUncertain(tr("读取下位机状态失败"));
        }
        else
            receivedExposureStatus(map.value(ExposureStatus));
        return;
    }
    if (requestId && requestId != timeReadId)
        return;
    if (requestId)
    {
        timeReadId = 0;
        if (discardTimeRead)
        {
            discardTimeRead = false;
            return;
        }
        if (map.size() != 1 || !map.contains(ExposureTime))
        {
            parameterFailure();
            return;
        }
    }
    if (!parametersConfirmed || exposureState != ExposureState::Idle || fpdConnectState == ConnectError)
        return;
    if (!requestId)
        map.remove(ExposureTime);

    quint16 exposureTime=0;//NULL;
    //quint16 batteryVoltmeter=0;//NULL;
    //quint16 oilBoxTemperature=0;//NULL;
    quint16 baudRate=0;//NULL;
    quint16 serverAddress=0;//NULL;
    QMap<int, quint16>::Iterator iter = map.begin();
    while (iter != map.end()) {
        switch (iter.key()) {
        case Enm_Controller_Address::BaudRate://波特率
        {
            baudRate=iter.value();
        }
            break;
        case Enm_Controller_Address::ServerAddress://设备地址
        {
            serverAddress=iter.value();
        }
            break;

        case Enm_Controller_Address::ExposureTime://曝光时间低位
        {
            exposureTime=iter.value();
            quint16 roundup_value = ROUNDUP_UINT16_TO_10(exposureTime);
            /*
            DIY_LOG(LOG_INFO,
                    QString("ExposureTime read from controller: %1,"
                            " rounded up to %2.").arg(exposureTime).arg(roundup_value));
                            */
            int loop = 0;
            //for(;loop<40; loop++)
            for(;loop < MAX_EXPOSURE_DURA_STEP; loop++)
            {
                if((exposureTimeList[loop] * 1000) == roundup_value /*exposureTime*/)
                    break;
            }
            if(loop >= MAX_EXPOSURE_DURA_STEP)
            {
                DIY_LOG(LOG_WARN, QString("Undefined exposure time read...: %1").arg(roundup_value));
                parameterFailure();
                return;
            }
            else if(SettingCfg::getInstance().getSystemSettingCfg().exposureTimeIndex != loop && canWriteParameters())
            {
                DIY_LOG(LOG_INFO,
                        QString("Read exposure time %1 is diffrent from "
                                          "that of set: %2.")
                        .arg(exposureTime).arg(exposureTimeList[loop]*1000));

                /* Since exposureTime may be adjust by +/- key on device, so if the read
                 * value is valid and different from what we set, we update the cfg file
                 * and display.
                */
                SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
                // 设备回读只同步本地配置和显示，避免把旧参数写回下位机。
                const int previous = ssc.exposureTimeIndex;
                ssc.exposureTimeIndex = loop;
                if (!update_exposureSelCombox_to_manual())
                {
                    ssc.exposureTimeIndex = previous;
                    parameterFailure();
                    return;
                }
                update_exposure_parameters_display_on_main();
            }

            ui->exposureTimeRead->setText(QString("%1").arg(exposureTime));
        }
            break;
        case Enm_Controller_Address::Voltmeter://管电压
        {
            ui->voltmeter->setText(QString("%1").arg(iter.value()));
        }
            break;
        case Enm_Controller_Address::Ammeter://管电流
        {
            ui->ammeter->setText(QString("%1").arg(iter.value()));
        }
            break;
        case Enm_Controller_Address::RangeIndicationStatus://范围指示状态
        {
            //                if(rangeStatus!=iter.value()){//状态发生改变
            //                    rangeStatus=iter.value();
            //                    if(rangeStatus==1){
            //                        statusBar()->showMessage("范围指示已启动", 5000);
            //                        ui->range->setEnabled(false);
            //                    }else{
            //                        statusBar()->showMessage("范围指示已停止", 5000);
            //                        ui->range->setEnabled(true);
            //                    }
            //                }
            if(iter.value()==1){
                ui->range->setChecked(true);
                ui->range->setStyleSheet("border-image: url(:/images/range-able-check.png)");
                statusBar()->showMessage("范围指示已启动", 5000);
            }else{
                ui->range->setChecked(false);
                ui->range->setStyleSheet("border-image: url(:/images/range-able.png)");
                statusBar()->showMessage("范围指示已停止", 5000);
            }
        }
            break;
        case Enm_Controller_Address::RangeIndicationStart://范围指示启动
        {}
            break;
        case Enm_Controller_Address::ExposureStart://曝光启动
        {}
            break;
        case Enm_Controller_Address::BatteryLevel://电池电量   使用下位计算的电量
        {
            DIY_LOG(LOG_INFO, QString("DR battery level: %1").arg(iter.value()));
            ui->batteryLevel->setText(QString("%1%").arg(iter.value()));//上位计算
            if(iter.value()<=100 && iter.value()>70){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#90EE90}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-green.png)");
            }else if(iter.value()<=70 && iter.value()>20){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#FFA500}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-orange.png)");
            }else if(iter.value()<=20/* && iter.value()>=0*/){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#FF0000}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-red.png)");
            }
        }
            break;

        case Enm_Controller_Address::BatteryVoltmeter://电池电压   可上位计算电量
        {
            DIY_LOG(LOG_INFO, QString("BatteryVoltmeter: %1").arg(iter.value()));
            //int batteryLevel=0;
            int i=0;
            int index=-1;
            while(i<13){
                if(iter.value()>=(voltageList[i] * 6)){
                    //batteryLevel=batteryLevelList[i];
                    index=i;
                }
                i++;
            }
            int batteryVal=0;
            if(index>-1 && index<12){
                int startV=voltageList[index] * 6;
                int endV=voltageList[index+1] * 6;
                int startL=batteryLevelList[index];
                int endL=batteryLevelList[index+1];
                batteryVal=startL+((iter.value()-startV*6)/((endV-startV)*6/(float)(endL-startL)));
            }else if(index==12){
                batteryVal=100;
            }

            //ui->batteryLevel->setValue(iter.value());
            ui->batteryLevel->setText(QString("%1%").arg(batteryVal));
            if(batteryVal<=100 && batteryVal>70){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#90EE90}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-green.png)");
            }else if(batteryVal<=70 && batteryVal>20){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#FFA500}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-orange.png)");
            }else if(batteryVal<=20 && batteryVal>=0){
                //ui->batteryLevel->setStyleSheet("QProgressBar::chunk{background:#FF0000}");
                ui->batteryLevel->setStyleSheet("border-image: url(:/images/electric-red.png)");
            }
            SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
            if(!ssc.isAutoOff)
                break;
            if(iter.value()>(3200*6) && iter.value()<=(3700*6)){
                //对于3.7v低电量提示
                if(!promptState){
                    promptState=true;
                    maskWidget->show();
                    lowBatteryWarning->startShutdownTimer();
                    lowBatteryWarning->exec();
                }
            }else if(iter.value()<=(3200*6)){
                //低于3.2v强制关机
                system("shutdown -s -t 00");
                this->close();
            }

        }
            break;

        case Enm_Controller_Address::OilBoxTemperature://油盒温度低位
        {
            //oilBoxTemperature=iter.value();
        }
            break;
        case Enm_Controller_Address::State://充能状态
        {

            if(iter.value() == 0){//正常
                ui->chargeState->setStyleSheet("border-image: url(:/images/green.png)");
                ui->chargeState->setText("");
            }else{
                ui->chargeState->setStyleSheet("border-image: url(:/images/red.png)");
                switch(iter.value())
                {
                case 0:
                    ui->chargeState->setText("");
                    break;
                case 1:
                    ui->chargeState->setText("高温");
                    break;
                case 2:
                    ui->chargeState->setText("低温");
                    break;
                case 3:
                    ui->chargeState->setText("内部错误");
                    break;
                case 4:
                    ui->chargeState->setText("电压低");
                    break;
                }

            }
        }
            break;
        default:
            break;
        }
        ++iter;
    }
    //    if(exposureTimeHigh && exposureTimeLow){
    //        quint32 sum = (exposureTimeHigh << 16)+(exposureTimeLow & 0xFFFF);
    //        float exposureTime=*((float*)&sum);
    //    }
    //    if(batteryVoltmeterHigh && batteryVoltmeterLow){
    //        quint32 sum = (batteryVoltmeterHigh << 16)+(batteryVoltmeterLow & 0xFFFF);
    //        float batteryVoltmeter=*((float*)&sum);
    //    }
    //    if(oilBoxTemperatureHigh && oilBoxTemperatureLow){
    //        quint32 sum = (oilBoxTemperatureHigh << 16)+(oilBoxTemperatureLow & 0xFFFF);
    //        float oilBoxTemperature=*((float*)&sum);
    //    }

    if(baudRate || serverAddress){
        SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
        //FpdSettingCfg &fsc=SettingCfg::getInstance().getFpdSettingCfg();
        if(baudRate){
            ssc.serialBaudRate=baudRate;
        }
        if(serverAddress){
            ssc.serverAddress=serverAddress;
        }
        //SettingCfg::getInstance().writeSettingConfig(&ssc,&fsc);
        SettingCfg::getInstance().writeSettingConfig(&ssc, nullptr);
    }
}


/**
 * @brief MainWindow::on_exposure_clicked 曝光按钮槽函数
 */
void MainWindow::on_exposure_clicked()
{
    requestExposure();
}

/**
 * @brief MainWindow::on_range_clicked 范围指示启动
 */
void MainWindow::on_range_clicked(){
    if (!parametersConfirmed || !canWriteParameters() || !ui->range->isEnabled())
        return;
    bool checkedFlag=ui->range->isChecked();
    int val=checkedFlag?1:0;
    QVector<quint16> qv;
    qv.append(val);
    int serverAddress=SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    controller->writeData(Enm_Controller_Address::RangeIndicationStart,1,serverAddress,qv);
    //rangeStatus=0;//重置为未启动
    if(!readRangeStatusTimer->isActive()){
        readRangeStatusTimer->setInterval(1000);
        readRangeStatusTimer->start();
    }
}


/**
 * @brief MainWindow::onReadExposureStatusTimerOutTime 定时器超时调用读取曝光状态
 */
void MainWindow::onReadExposureStatusTimerOutTime(){
    // 同时最多一个未完成的状态读取，避免慢链路下排队、乱序。
    if (statusReadId || parameterReadId || !exposureDeadline->isActive() || controllerConnectState != Connected
            || (!readExposureStatusTimer->isActive() && exposureState != ExposureState::Verifying
                && exposureState != ExposureState::CheckingIdle))
        return;
    statusReadId = ++nextRequestId;
    controller->readData(Enm_Controller_Address::ExposureStatus, 1,
                         SettingCfg::getInstance().getSystemSettingCfg().serverAddress, statusReadId);
}


/**
 * @brief MainWindow::onReadRangeStatusTimerOutTime 定时器超时调用读取范围指示状态
 */
void MainWindow::onReadRangeStatusTimerOutTime(){
    int serverAddress=SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    controller->readData(Enm_Controller_Address::RangeIndicationStatus,1,serverAddress);
}


/**
 * @brief MainWindow::onReadVoltmeterAndAmmeterTimerOutTime 定时器超时调用读取管电压、管电流
 */
void MainWindow::onReadVoltmeterAndAmmeterTimerOutTime(){
    int serverAddress=SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    controller->readData(Enm_Controller_Address::Voltmeter,2,serverAddress);//读取电流电压
    if (!timeReadId && canWriteParameters() && parametersConfirmed)
    {
        timeReadId = ++nextRequestId;
        controller->readData(ExposureTime, 1, serverAddress, timeReadId);
    }
}


/**
 * @brief MainWindow::onReadBatteryLevelTimerOutTime 定时器超时调用读取电池电量
 */
void MainWindow::onReadBatteryLevelTimerOutTime(){
    int serverAddress=SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    controller->readData(Enm_Controller_Address::BatteryLevel,1,serverAddress);//读取电池电量
}

/**
 * @brief MainWindow::onReadChargeStateTimerOutTime 定时器超时调用读取充能状态
 */
void MainWindow::onReadChargeStateTimerOutTime(){
    int serverAddress=SettingCfg::getInstance().getSystemSettingCfg().serverAddress;
    controller->readData(Enm_Controller_Address::State,1,serverAddress);//读取充能状态
}


/**
 * @brief MainWindow::onCheckSleepAndShutdownTimerOutTime 定时器超时检查睡眠和关机时间是否超时
 */
void MainWindow::onCheckSleepAndShutdownTimerOutTime(){
    QDateTime currentTime= QDateTime::currentDateTime();//获取当前时间
    QString sleepTime=SettingCfg::getInstance().getSystemSettingCfg().sleepTime;
    QString shutdownTime=SettingCfg::getInstance().getSystemSettingCfg().shutdownTime;
    if(sleepTime!="off"){
        int st=sleepTime.toInt();
        if(!sleepState && timestamp.secsTo(currentTime)>(st*60)){
            //qDebug()<<"==进入睡眠模式==";
            //SetSystemPowerState(false,true);
            sleepState=SetSuspendState(true,true,false);
        }
    }
    if(shutdownTime!="off"){
        int st=shutdownTime.toInt();
        if(timestamp.secsTo(currentTime)>(st*60)){
            //qDebug()<<"==自动关机==";
            system("shutdown -s -t 00");
        }
    }
}


void MainWindow::onImageCreateFinshed(QImage *passedin_img,QString imageNum, ImageOperation::img_op_type_t op_t)
{
    DIY_LOG(LOG_INFO, "Enter onImageCreateFinished.");
    if(!passedin_img)
    {
        DIY_LOG(LOG_ERROR, "Passed in a null passedin_img ptr.");
        return;
    }
    DIY_LOG(LOG_INFO, "Now show the image.");

    *showImg=*passedin_img;
    delete passedin_img; //this is allocted by signal emitter, and we delete here.

    if(showImg->isNull())
    {
        DIY_LOG(LOG_ERROR, "This is a null image.");
    }
    else
    {
        //DIY_LOG(LOG_INFO, "Save and test the image.");
        //showImg->save("./zzzzzzzzzz.tif");
    }
    //QMatrix matrix;
    QTransform matrix;
    switch(op_t)
    {
        case ImageOperation::IMG_OP_ROTATE_R_90:
            matrix.rotate(90);
            break;

        case ImageOperation::IMG_OP_ROTATE_L_90:
            matrix.rotate(270);
            break;

        default:
            break;
    }

    *showImg = showImg->transformed(matrix, Qt::FastTransformation);
    ui->preview->loadImage(*showImg, imageNum, false, antiColorButton->isChecked());
    // brightSlider->setValue(0);
    // contrastSlider->setValue(0);
    //ui->ImageNum->setText("SN:" + imageNum);
}

void MainWindow::onKeyOrMouseEventOccurred(){
    //qDebug()<<"==key Or Mouse==";
    timestamp=QDateTime::currentDateTime();//时间戳重置为当前操作时间
    sleepState=false;
}

/**
 * @brief MainWindow::on_exitSystem_clicked 点击退出按钮
 */
void MainWindow::on_exitSystem_clicked()
{
    maskWidget->show();
    exitSystem->exec();
}

/**
 * @brief MainWindow::onQDialogClosed 关闭半透明层
 */
void MainWindow::onQDialogClosed()
{
    maskWidget->close();
}


/**
 * @brief MainWindow::on_systemSetting_clicked 点击系统设置按钮
 */
void MainWindow::on_systemSetting_clicked()
{
    if (!canChangeSettings())
        return;
    changingSettings = true;
    refreshDeviceControls();
    maskWidget->show();
    const int result = systemSetting->exec();
    maskWidget->close();
    changingSettings = false;
    refreshDeviceControls();
    if (result != QDialog::Accepted || !canChangeSettings())
        return;

    auto &cfg = SettingCfg::getInstance();
    if (!cfg.getExposureOptsCfg().contains(cfg.getSystemSettingCfg().currExposureOpt))
    {
        onErrorOccurred(tr("请先选择有效的曝光选项。"));
        return;
    }
    const auto oldSystem = cfg.getSystemSettingCfg();
    const auto oldFpd = cfg.getFpdSettingCfg();
    if (!systemSetting->applySelection())
    {
        onErrorOccurred(tr("配置无效，请检查下位机接口、通信参数、探测器型号和连接介质。"));
        return;
    }

    changingSettings = true;
    refreshDeviceControls();
    auto *model = cfg.currentFpdModel();
    const bool recovering = QFile::exists(pendingPath);
    if ((recovering && !recoveryMatches())
            || (!recovering && model != m_curr_fpd_model && !update_fpd_handler_on_new_model(model)))
    {
        cfg.getSystemSettingCfg() = oldSystem;
        cfg.getFpdSettingCfg() = oldFpd;
        changingSettings = false;
        refreshDeviceControls();
        if (recovering)
            statusBar()->showMessage(tr("未完成记录与当前接口不符，请选择原下位机接口。"));
        return;
    }
    m_curr_fpd_model = model;
    cfg.confirmSelection();
    cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), &cfg.getFpdSettingCfg());
    refresh_ip_addr();
    changingSettings = false;
    reconnectController();
    refreshDeviceControls();
}

bool MainWindow::update_fpd_handler_on_new_model(fpd_model_info_t* model)
{
    if (!model)
        return false;

    const auto media = SettingCfg::getInstance().getFpdSettingCfg().fpd_conn_media;
    CPZM_Fpd *next = nullptr;
    std::shared_ptr<FrameInbox> inbox;
    if (model->sid == FPD_SID_PZM_STATIC)
    {
        // 每个型号独立初始化，不能沿用前一个型号的 IP 成功标志。
        next = new CPZM_Fpd(this, model, media);
        if (!next->pzm_fpd_obj_init_ok())
        {
            delete next;
            QMessageBox::critical(this, tr("探测器"), tr("初始化 PZM 探测器失败。"));
            return false;
        }
        connect(next, &CPZM_Fpd::fpdErrorOccurred, this, &MainWindow::onErrorOccurred, Qt::QueuedConnection);
        inbox = std::make_shared<FrameInbox>();
        inbox->target = this;
        inbox->tag.manufacturer = model->mfg;
        inbox->tag.extension = model->img_file_ext;
        // SDK 线程只接管缓冲和复制标签。排队前冻结上下文，窗口销毁时队列也能释放缓冲。
        connect(next, &CPZM_Fpd::pzm_fpd_img_received_sig, this,
                [inbox](char *pixels, int w, int h, int bits) {
            std::shared_ptr<char> data(pixels, std::default_delete<char[]>());
            QMutexLocker lock(&inbox->mutex);
            auto *target = inbox->target;
            if (!target)
                return;
            const FrameTag tag = inbox->tag;
            QMetaObject::invokeMethod(target, [target, tag, data, w, h, bits] {
                target->receiveFrame(tag, data, w, h, bits);
            }, Qt::QueuedConnection);
        }, Qt::DirectConnection);
        connect(next, &CPZM_Fpd::pzm_fpd_batt_level_sig,
                this, &MainWindow::on_pzm_fpd_fpd_batt_level_sig, Qt::QueuedConnection);
        if (!next->pzm_ip_set_ok())
            QMessageBox::information(this, tr("探测器"), tr("固定 IP 设置失败，请检查探测器网络连接或 IP 冲突。"));
    }

    detachFrameInbox();
    frameInbox = inbox;
    delete pzm_fpd_handler;
    pzm_fpd_handler = next;
    m_cur_if_idx = -1;
    if (next)
        m_cur_if_idx = next->get_fpd_used_if_idx();
    else if (media != IP_INTF_OTHER)
        m_cur_if_idx = set_host_wifi_or_eth_ip_addr(IP_SET_TYPE_IPV4_DYNAMIC, media);
    return true;
}

void MainWindow::on_fpdSetting_clicked()
{
    if (!canChangeSettings() || !m_curr_fpd_model || m_curr_fpd_model->sid != FPD_SID_PZM_STATIC)
        return;
    maskWidget->show();
    fpdSetting->updateTriggerMode();
    fpdSetting->exec();
}

void MainWindow::reconnectController()
{
    if (controllerConnectState == Disconnected)
    {
        ConnectionControllerAndSetting();
        return;
    }
    // 串口可能同步断开，TCP 可能稍后才发出 Disconnected。
    reconnectPending = true;
    refreshDeviceControls();
    if (controller->DisconnectionController() != 0)
    {
        reconnectPending = false;
        onErrorOccurred(tr("无法断开原下位机连接。"));
    }
}

int MainWindow::ConnectionControllerAndSetting()
{
    auto &cfg = SettingCfg::getInstance();
    if (!m_curr_fpd_model || !cfg.baseConfigValid() || cfg.selectionPending()
            || !cfg.getSystemSettingCfg().communicationValid()
            || !SystemSetting::interfaceAvailable(cfg.getSystemSettingCfg().hvCtrlIntfName))
    {
        onErrorOccurred(tr("配置或下位机接口不可用，请重新选择。"));
        return 1;
    }
    if (QFile::exists(pendingPath))
    {
        exposureUncertain(tr("上次操作未完成，请核对原下位机状态"));
        return 1;
    }
    // Connected 后仍须收到本次会话的空闲回复。
    return controller->ConnectionController();
}

void MainWindow::initializeController()
{
    if (!canWriteParameters())
        return;
    const auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
    if (!cfg.exposureValid())
    {
        parameterFailure();
        return;
    }
    stopControllerMonitoring();
    parameterSyncFailed = false;
    parametersConfirmed = false;
    const QMap<int, quint16> values = {
        {VoltSet, quint16(cfg.tubeVol)}, {FilamentSet, quint16(cfg.tubeAmt)},
        {ExposureTime, durationMs(cfg.exposureTimeIndex)}
    };
    // 先记录整批编号，兼容同步完成、异步乱序和重复回复。
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        parameterWrites.insert(it.key(), ++nextRequestId);
    parameterDeadline->start();
    refreshDeviceControls();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        const auto id = parameterWrites.value(it.key());
        if (!id)
            return;
        if (!controller->writeData(it.key(), 1, cfg.serverAddress, {it.value()}, id))
        {
            parameterFailure();
            return;
        }
    }
}

void MainWindow::parameterFailure()
{
    parameterSyncFailed = true;
    parameterDeadline->stop();
    parameterWrites.clear();
    parametersConfirmed = false;
    stopControllerMonitoring();
    if (controllerConnectState == Connected)
        controller->DisconnectionController();
    refreshDeviceControls();
    if (exposureState != ExposureState::Uncertain)
        statusBar()->showMessage(tr("参数未确认，请在系统设置中重新连接下位机。"));
}

void MainWindow::invalidateTimeRead()
{
    // 原 Qt 请求仍占用同一地址，等其回复或断开后才允许下一轮读取。
    if (timeReadId)
        discardTimeRead = true;
}

void MainWindow::stopControllerMonitoring()
{
    invalidateTimeRead();
    readRangeStatusTimer->stop();
    readVoltmeterAndAmmeterTimer->stop();
    readBatteryLevelTimer->stop();
    readChargeStateTimer->stop();
}

void MainWindow::startControllerMonitoring()
{
    if (!parametersConfirmed || controllerConnectState != Connected || exposureState != ExposureState::Idle
            || fpdConnectState == ConnectError || fpdConnectState == Disconnecting)
        return;
    const auto &ssc = SettingCfg::getInstance().getSystemSettingCfg();
    readVoltmeterAndAmmeterTimer->start(1000);
    readBatteryLevelTimer->start(60000);
    readChargeStateTimer->start(1000);
    if (ui->range->isChecked())
        readRangeStatusTimer->start(1000);
    controller->readData(Enm_Controller_Address::BatteryLevel, 1, ssc.serverAddress);
}

/**
 * @brief MainWindow::on_saveImage_clicked 保存图片
 */
void MainWindow::on_saveImage_clicked()
{
    if (unsavedFrame)
    {
        const auto directory = QFileDialog::getExistingDirectory(this, tr("选择原图保存目录（AOF 和 TIFF）"));
        retryFrameSave(directory);
        return;
    }
    if (!imageShowState || imageNum.isEmpty())
        return;
    const auto selectedImage = imageNum;
    QString dir=SettingCfg::getInstance().getSystemSettingCfg().imageDir;
    QString imageName="Image"+imageNum+".tif";
    QString path=dir+imageName;
    QString fileName = QFileDialog::getSaveFileName(this,
                                                    tr("图片保存"),
                                                    path,
                                                    tr("Image Files (*.tif)"));

    if (!fileName.isEmpty() && imageShowState && imageNum == selectedImage)
    {
        //fileName是文件名
        QString dirTemp=fileName.mid(0,fileName.lastIndexOf("/")+1);
        if(dirTemp!=dir){
            SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
            ssc.imageDir=dirTemp;
            //FpdSettingCfg &fsc=SettingCfg::getInstance().getFpdSettingCfg();
            //SettingCfg::getInstance().writeSettingConfig(&ssc,&fsc);
            SettingCfg::getInstance().writeSettingConfig(&ssc, nullptr);
        }
        if(!ui->preview->saveImage(fileName))
        {
            statusBar()->showMessage("图片保存失败", 2000);
        }else{
            statusBar()->showMessage("图片保存成功", 2000);
        }
    }
    else
    {
        //点的是取消
    }
}

/**
 * @brief MainWindow::onRotateButtonClicked 旋转图片
 */
void MainWindow::onRotateButtonClicked()
{
    ui->preview->rotateImage();
}

/**
 * @brief MainWindow::onWWWLButtonClicked 窗宽窗位
 * @param checked
 */
void MainWindow::onWWWLButtonClicked(bool checked)
{
    if(checked){
        ui->preview->operateImage(Enm_OperateType::Enm_WWWL_Operat);
        wwwlButton->setStyleSheet("border-image: url(:/images/wwwl_checked.png)");
        zoomButton->setChecked(false);
        zoomButton->setStyleSheet("border-image: url(:/images/zoom.png)");
        translationButton->setChecked(false);
        translationButton->setStyleSheet("border-image: url(:/images/translation.png)");
    }else{
        wwwlButton->setStyleSheet("border-image: url(:/images/wwwl.png)");
        ui->preview->operateImage(Enm_OperateType::Enm_No_Operat);
    }
}

/**
 * @brief MainWindow::onAntiColorButtonClicked 反色
 * @param checked
 */
void MainWindow::onAntiColorButtonClicked(bool checked)
{
    ui->preview->antiColorImage(checked);
    if(checked){
        antiColorButton->setStyleSheet("border-image: url(:/images/invert_checked.png)");
    }else{
        antiColorButton->setStyleSheet("border-image: url(:/images/invert.png)");
    }
}

/**
 * @brief MainWindow::onZoomButtonClicked 缩放
 * @param checked
 */
void MainWindow::onZoomButtonClicked(bool checked)
{
    if(checked){
        ui->preview->operateImage(Enm_OperateType::Enm_Zoom_Operat);
        zoomButton->setStyleSheet("border-image: url(:/images/zoom_checked.png)");
        wwwlButton->setChecked(false);
        wwwlButton->setStyleSheet("border-image: url(:/images/wwwl.png)");
        translationButton->setChecked(false);
        translationButton->setStyleSheet("border-image: url(:/images/translation.png)");
    }else{
        ui->preview->operateImage(Enm_OperateType::Enm_No_Operat);
        zoomButton->setStyleSheet("border-image: url(:/images/zoom.png)");
    }
}

/**
 * @brief MainWindow::onTranslationButtonClicked 平移
 * @param checked
 */
void MainWindow::onTranslationButtonClicked(bool checked)
{
    if(checked){
        ui->preview->operateImage(Enm_OperateType::Enm_Translation_Operate);
        translationButton->setStyleSheet("border-image: url(:/images/translation_checked.png)");
        wwwlButton->setChecked(false);
        wwwlButton->setStyleSheet("border-image: url(:/images/wwwl.png)");
        zoomButton->setChecked(false);
        zoomButton->setStyleSheet("border-image: url(:/images/zoom.png)");
    }else{
        ui->preview->operateImage(Enm_OperateType::Enm_No_Operat);
        translationButton->setStyleSheet("border-image: url(:/images/translation.png)");
    }
}

void MainWindow::onRestButtonClicked()
{
    wwwlButton->setChecked(false);
    wwwlButton->setStyleSheet("border-image: url(:/images/wwwl.png)");
    //antiColorButton->setChecked(false);
    //antiColorButton->setStyleSheet("border-image: url(:/images/invert.png)");
    antiColorButton->setChecked(true);
    antiColorButton->setStyleSheet("width:58px;height:59px;border-image:"
                                   " url(:/images/invert_checked.png)");
    zoomButton->setChecked(false);
    zoomButton->setStyleSheet("border-image: url(:/images/zoom.png)");
    translationButton->setChecked(false);
    translationButton->setStyleSheet("border-image: url(:/images/translation.png)");
    ui->preview->resetImage();
}

/**
 * @brief MainWindow::onContrastSubClicked 对比度-
 */
void MainWindow::onContrastSubClicked()
{
    int v=contrastSlider->value()-5;
    contrastSlider->setValue(v);
    //ui->preview->contrastSubImage();
}

/**
 * @brief MainWindow::onContrastAddClicked 对比度+
 */
void MainWindow::onContrastAddClicked()
{
    int v=contrastSlider->value()+5;
    contrastSlider->setValue(v);
    //ui->preview->contrastAddImage();
}

/**
 * @brief MainWindow::onBrightSubClicked 亮度-
 */
void MainWindow::onBrightSubClicked()
{
    int v=brightSlider->value()-10;
    brightSlider->setValue(v);
    //ui->preview->brightSubImage();
}

/**
 * @brief MainWindow::onBrightAddClicked 亮度+
 */
void MainWindow::onBrightAddClicked()
{
    int v=brightSlider->value()+10;
    brightSlider->setValue(v);
    //ui->preview->brightAddImage();
}

void MainWindow::onContrastChanged(int value)
{
    ui->preview->setContrastImage((float)value/100.00);
}

void MainWindow::onBrightChanged(int value)
{
    ui->preview->setBrightImage((float)value/100.00);
}

/**
 * @brief MainWindow::onNewConnectioned 收到新的连接
 */
void MainWindow::onNewConnectioned()
{
    //    mTCPSocket = mTCPServer->nextPendingConnection();
    //    connect(mTCPSocket, SIGNAL(readyRead()), this, SLOT(onReadyReaded()));
    auto *mWebSocket = mWebSocketServer->nextPendingConnection();
    if (!mWebSocket)
        return;
    mWebSocket->setParent(this);
    connect(mWebSocket, &QWebSocket::disconnected, mWebSocket, &QObject::deleteLater);
    mWebSocket->sendTextMessage("connect success");
    connect(mWebSocket, SIGNAL(textMessageReceived(QString)), this, SLOT(onTextMessageReceived(QString)));
}

/**
 * @brief MainWindow::onReadyReaded socket数据已经读完
 */
//void MainWindow::onReadyReaded()
//{
//    QByteArray ba = mTCPSocket->readAll();
//    QJsonDocument jsonDocument = QJsonDocument::fromJson(ba);
//    const char *data;
//    if( jsonDocument.isNull() ){
//        data="error:no json";
//    }
//    QJsonObject jsonObject = jsonDocument.object();
//    int exp=jsonObject.value("exposure").toInt();
//    if(exp==1){
//        if(ui->exposure->isEnabled()){
//            on_exposure_clicked();
//            data="accepted:exposure pending";
//        }else{
//           data="error:no exposure,button not enabled";
//        }
//    }else{
//        data="error:wrong json data";
//    }
//        mTCPSocket->write(data);
//}

void MainWindow::onTextMessageReceived(QString message)
{
    //qDebug()<<message;
    QJsonDocument jsonDocument = QJsonDocument::fromJson(message.toLocal8Bit().data());
    QString data;
    if( jsonDocument.isNull() ){
        data="error:no json";
    }
    QJsonObject jsonObject = jsonDocument.object();
    int exp=jsonObject.value("exposure").toInt();
    if(exp==1){
        if(requestExposure()){
            data="accepted:exposure pending";
        }else{
            data="error:no exposure,button not enabled";
        }
    }else{
        data="error:wrong json data";
    }
    if (auto *socket = qobject_cast<QWebSocket *>(sender()))
        socket->sendTextMessage(data);
}

/**
 * @brief MainWindow::onImageLoaded 图片载入
 */
void MainWindow::onImageLoaded()
{
    imageShowState = true;
    ui->saveImage->setEnabled(true);
    ui->saveImage->setStyleSheet("border-image: url(:/images/saveImage-able.png)");
    onRestButtonClicked();
    show_image_op_info_widgets(true);
}

void MainWindow::show_image_op_info_widgets(bool show)
{
    wwVal->setVisible(show);
    wlVal->setVisible(show);
    rotateButton->setVisible(show);
    wwwlButton->setVisible(show);
    antiColorButton->setVisible(show);
    zoomButton->setVisible(show);
    translationButton->setVisible(show);
    resetButton->setVisible(show);

    px_info_lbl->setVisible(show);
    img_info_lbl->setVisible(show);
}

void MainWindow::clear_preview_area()
{
    imageShowState = false;
    imageNum.clear();
    ui->ImageNum->clear();
    ui->saveImage->setEnabled(false);
    ui->saveImage->setStyleSheet("border-image: url(:/images/saveImage-disable.png)");
    *showImg = QImage();
    ui->preview->loadImage(QImage(), QString(), true);
    show_image_op_info_widgets(false);
}

/**
 * @brief MainWindow::onWwwlChanged wwwl发生改变
 * @param ww
 * @param wl
 */
void MainWindow::onWwwlChanged(int ww, int wl)
{
    wwVal->setText("WW:"+QString("%1").arg(ww));
    wlVal->setText("WL:"+QString("%1").arg(wl));
}

void MainWindow::onPxInfoUpdate(QString info_str)
{
    px_info_lbl->setText(info_str);
}

void MainWindow::onImgInfoDisplay(QString info_str, QString img_sn)
{
    imageNum = img_sn;
    img_info_lbl->setText(info_str);
    ui->ImageNum->setText(img_sn);
}

void MainWindow::refresh_fpd_battery_display(int fpdbatteryVal)
{
    ui->fpdbatteryLevel->setText(QString("%1%").arg(fpdbatteryVal));
    if(fpdbatteryVal<=100 && fpdbatteryVal>70)
    {
        ui->fpdbatteryLevel->setStyleSheet("border-image: url(:/images/electric-green.png)");
    }else if(fpdbatteryVal<=70 && fpdbatteryVal>20)
    {
        ui->fpdbatteryLevel->setStyleSheet("border-image: url(:/images/electric-orange.png)");
    }else// if(fpdbatteryVal<=20 && fpdbatteryVal>=0)
    {
        ui->fpdbatteryLevel->setStyleSheet("border-image: url(:/images/electric-red.png)");
    }
}
/**
 * @brief MainWindow::onTenMinutesTimerStarted 开始倒计时10分钟
 */
void MainWindow::onTenMinutesTimerStarted()
{
    if(!tenMinutesTimer->isActive()){
        tenMinutesTimer->setInterval(10*60*1000);
        tenMinutesTimer->start();
    }
}

/**
 * @brief MainWindow::onTenMinutesTimerOutTime 10分钟后触发
 */
void MainWindow::onTenMinutesTimerOutTime()
{
    if(tenMinutesTimer->isActive()){
        tenMinutesTimer->stop();
    }
    maskWidget->show();
    lowBatteryWarning->startShutdownTimer();
    lowBatteryWarning->exec();
}

void MainWindow::refresh_ip_addr()
{
    QString ip_of_cur_if = get_ip_addr_by_if_idx(m_cur_if_idx);
    ui->IPaddr->setText("IP:" + ip_of_cur_if);
    DIY_LOG(LOG_INFO, QString("IP refreshed: %1").arg(ip_of_cur_if));
    /*
    QString info = QHostInfo::localHostName();
    QHostInfo ip = QHostInfo::fromName(info);
    foreach(QHostAddress addr, ip.addresses())
    {
        if(addr.protocol() == QAbstractSocket::IPv4Protocol)
        {
            ui->IPaddr->setText("IP:" + addr.toString());
            break;
        }
    }
    */
}


bool MainWindow::update_exposureSelCombox_to_manual()
{
    SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
    const auto &options = SettingCfg::getInstance().getExposureOptsCfg();
    for (const auto &opt : options)
    {
        if (opt.type != exposure_opt_type_manual)
            continue;
        const int row = ui->exposureSelCombox->findData(opt.idx);
        if (row < 0)
            return false;
        const QSignalBlocker blocker(ui->exposureSelCombox);
        ui->exposureSelCombox->setCurrentIndex(row);
        ssc.currExposureOpt = opt.idx;
        SettingCfg::getInstance().writeSettingConfig(&ssc, nullptr);
        return true;
    }
    return false;
}

void MainWindow::setup_exposure_options_combox()
{
    auto &cfg = SettingCfg::getInstance();
    auto &ssc = cfg.getSystemSettingCfg();
    const QSignalBlocker blocker(ui->exposureSelCombox);
    ui->exposureSelCombox->clear();
    for (const auto &opt : cfg.getExposureOptsCfg())
        ui->exposureSelCombox->addItem(opt.title, opt.idx);
    // 启动时仅回填界面和内存，绝不把回退项写入 INI 或下位机。
    const int row = cfg.baseConfigValid() ? ui->exposureSelCombox->findData(ssc.currExposureOpt) : -1;
    ui->exposureSelCombox->setCurrentIndex(row);
    if (row >= 0)
    {
        const auto opt = cfg.getExposureOptsCfg().value(ssc.currExposureOpt);
        if (opt.type == exposure_opt_type_auto)
        {
            ssc.tubeVol = opt.vol;
            ssc.tubeAmt = opt.amt;
            ssc.exposureTimeIndex = opt.dura;
        }
    }
    update_exposure_parameters_display_on_main();
}

void MainWindow::goto_user_input_dialog()
{
    if (editingManual)
        return;
    editingManual = true;
    invalidateTimeRead();
    refreshDeviceControls();
    maskWidget->show();

    ExpoParamSettingDialog::expo_params_collection_t params;
    SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
    params.vol = ssc.tubeVol;
    params.amt = ssc.tubeAmt;
    params.dura_idx = ssc.exposureTimeIndex;

    expo_param_setting->update_dialog_params_display(&params);
    //expo_param_setting->exec();
    expo_param_setting->open();
}

void MainWindow::on_exposureSelCombox_currentIndexChanged(int index)
{
    if (!canEditParameters())
    {
        const QSignalBlocker blocker(ui->exposureSelCombox);
        const int key = SettingCfg::getInstance().getSystemSettingCfg().currExposureOpt;
        ui->exposureSelCombox->setCurrentIndex(ui->exposureSelCombox->findData(key));
        return;
    }
    const auto &options = SettingCfg::getInstance().getExposureOptsCfg();
    const auto opt = options.constFind(ui->exposureSelCombox->itemData(index).toInt());
    if (index < 0 || opt == options.cend())
        return;
    if (opt->type == exposure_opt_type_manual)
        goto_user_input_dialog();
    else
        applyParameters(opt->idx, opt->vol, opt->amt, opt->dura);
}

void MainWindow::applyParameters(int key, int vol, int amt, int duration)
{
    auto &cfg = SettingCfg::getInstance();
    auto &ssc = cfg.getSystemSettingCfg();
    auto candidate = ssc;
    candidate.tubeVol = vol;
    candidate.tubeAmt = amt;
    candidate.exposureTimeIndex = duration;
    candidate.currExposureOpt = key;
    if (!canEditParameters() || !candidate.exposureValid() || !cfg.getExposureOptsCfg().contains(key))
        return;
    ssc = candidate;
    cfg.writeSettingConfig(&ssc, nullptr);
    update_exposure_parameters_display_on_main();
    if (canWriteParameters())
        initializeController();
}

void MainWindow::on_exposureUserInputDone(ExpoParamSettingDialog::expo_params_collection_t params)
{
    if (!editingManual)
        return;
    editingManual = false;
    applyParameters(ui->exposureSelCombox->currentData().toInt(), params.vol, params.amt, params.dura_idx);
}

void MainWindow::update_exposure_parameters_display_on_main()
{
    ui->volSet->setText(QString("%1").arg(SettingCfg::getInstance().getSystemSettingCfg().tubeVol));
    ui->volSet->setStyleSheet("color: rgb(0, 153, 0)");

    ui->amSet->setText(QString("%1").arg(SettingCfg::getInstance().getSystemSettingCfg().tubeAmt));
    ui->amSet->setStyleSheet("color: rgb(0, 153, 0)");

    ui->exposureSettingLineEdit->setText(QString("%1").arg(exposureTimeList[SettingCfg::getInstance().getSystemSettingCfg().exposureTimeIndex]));
    ui->exposureSettingLineEdit->setStyleSheet("color: rgb(0, 153, 0)");
}

void MainWindow::on_exposureSelCombox_activated(int index)
{
    if (!canEditParameters())
        return;
    const auto &options = SettingCfg::getInstance().getExposureOptsCfg();
    const auto opt = options.constFind(ui->exposureSelCombox->itemData(index).toInt());
    if (index < 0 || opt == options.cend())
        return;
    if (opt->type == exposure_opt_type_manual)
    {
        goto_user_input_dialog();
    }
}

void MainWindow::on_pzm_fpd_comm_sig(int evt, int sn_i, QString sn_str)
{
    DIY_LOG(LOG_INFO, QString("Received PZM event: %1, %2, %3").arg(evt).arg(sn_i).arg(sn_str));
    switch(evt)
    {
    case EVENT_LINKUP:
        if (fpdConnectState != Connecting || !pzm_fpd_handler || !pzm_fpd_handler->library_loaded())
            return;
        onFpdConnectStateChanged(Enm_Connect_State::Connected);
        if(m_pzm_conn_timer && m_pzm_conn_timer->isActive())
        {
            DIY_LOG(LOG_INFO, "PZM: conntion timer stopped");
            m_pzm_conn_timer->stop();
        }
        break;
    case EVENT_LINKUPEX:
        break;
    case EVENT_LINKDOWN:
    case EVENT_LINKDOWNEX:
        disconnect_works();
        break;
    default:
        ;
    }
}

void MainWindow::on_pzm_fpd_fpd_batt_level_sig(int bat_remain, int bat_full)
{
    if (!pzm_fpd_handler || sender() != pzm_fpd_handler || fpdConnectState != Connected)
        return;
    int percentage = 0;
    DIY_LOG(LOG_INFO,
            QString("PZM: fpd battery remain: %1, full: %2").arg(bat_remain).arg(bat_full));
    if((bat_remain <= bat_full) && (bat_full != 0))
    {
        percentage = (int)(100 * bat_remain / bat_full);
    }
    refresh_fpd_battery_display(percentage);
}

QString MainWindow::get_exposure_info_str()
{
    SystemSettingCfg &ssc=SettingCfg::getInstance().getSystemSettingCfg();
    return QString("%1kV-%2uA-%3s").arg(ssc.tubeVol) .arg(ssc.tubeAmt)
                                 .arg(exposureTimeList[ssc.exposureTimeIndex]);
}

void MainWindow::receiveFrame(const FrameTag &tag, const std::shared_ptr<char> &data,
                              int width, int height, int bits)
{
    if (!data || width <= 0 || height <= 0 || (bits != 8 && bits != 16)
            || qint64(width) * height > std::numeric_limits<int>::max() / (bits / 8))
    {
        DIY_LOG(LOG_ERROR, "PZM 图像尺寸或位深无效");
        return;
    }
    // 现有封装按紧密排列分配，实际 SDK 缓冲长度和行跨度仍需在适配时核对。
    const int stride = width * (bits / 8);
    const int bytes = stride * height;
    const auto format = bits == 8 ? QImage::Format_Grayscale8 : QImage::Format_Grayscale16;
    const QImage view(reinterpret_cast<const uchar *>(data.get()), width, height, stride, format);
    if (view.isNull())
    {
        DIY_LOG(LOG_ERROR, sg_img_save_fail_err_msg_1);
        return;
    }

    const auto digest = QCryptographicHash::hash(QByteArray::fromRawData(data.get(), bytes),
                                                QCryptographicHash::Sha256);
    // 相同内容只能作为疑似重复的证据，不能用内容不同来证明物理采集归属。
    const bool duplicate = recentFrameHashes.contains(digest);
    if (!duplicate)
    {
        recentFrameHashes.append(digest);
        if (recentFrameHashes.size() > 8)
            recentFrameHashes.removeFirst();
    }
    const bool current = waitingForImage && activeCapture && tag.capture == activeCapture
            && tag.attempt == connectionAttempt && fpdConnectState == Connected
            && !detectorResetRequired && !duplicate;
    const QString id = common_tool_get_curr_dt_str() + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString label = current ? tag.parameters : QStringLiteral("unconfirmed");
    const QString stem = id + "_" + label + "_" + tag.manufacturer;
    QString directory = QStringLiteral("./captures/") + common_tool_get_curr_date_str();
    if (!current)
        directory += "/unconfirmed";
    FrameFiles files{data, view, stem, tag.extension, directory};
    const bool saved = files.save(directory);
    if (!current)
    {
        // 未确认帧单独保存，不覆盖当前预览、参数或故障锁定。
        DIY_LOG(LOG_WARN, QString("收到未确认归属的 PZM 图像：%1").arg(id));
        const auto warning = tr("未确认图像保存不完整，请检查存储目录。");
        if (!saved && !statusBar()->currentMessage().contains(warning))
            statusBar()->showMessage(statusBar()->currentMessage() + warning);
        return;
    }
    if (!saved)
    {
        unsavedFrame.reset(new FrameFiles(std::move(files)));
        refreshDeviceControls();
    }
    // 预览独立持有像素。窗宽窗位逻辑以 16 位处理，原始保存保留输入位深。
    const QImage preview = bits == 16 ? view.copy() : view.convertToFormat(QImage::Format_Grayscale16);
    if (preview.isNull())
    {
        exposureUncertain(tr("创建图像预览失败"));
        return;
    }
    emit imageOperation->imageCreateFinshed(new QImage(preview), id, ImageOperation::IMG_OP_NONE);
    waitingForImage = false;
    if (exposureState == ExposureState::AwaitingImage)
        resetExposure();
}

void MainWindow::onPzmConnectionTimeout()
{
    if (fpdConnectState == Connecting)
    {
        DIY_LOG(LOG_ERROR, "PZM: connect fpd time out.");
        disconnect_works();
    }
}

void MainWindow::on_connect_pressed()
{
    refresh_ip_addr();
}

void MainWindow::on_shutdown_system()
{
    DIY_LOG(LOG_INFO, "Receive shutdown signal.");
    if (close())
        QCoreApplication::instance()->exit(MAIN_WINDOWN_NORMAL_CLOSE_AND_SHUTDOWN_SYS);
}
