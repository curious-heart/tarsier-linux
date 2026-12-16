#include <QtTest>
#include <QComboBox>
#include <QPointer>
#include <QMessageBox>
#include <QStatusBar>
#include <QFileDialog>
#include <algorithm>
#include <thread>
#include "mainwindow.h"
#include "exposure/exposure_recovery.h"
#include "exposure/exposure_coordinator.h"
#include "image/frame_storage.h"
#include "image/frame_receiver.h"
#include <limits>
#include "exitsystem.h"
#include "maskwidget.h"
#include "imagelabel.h"
#include "systemsetting.h"
#include "settingcfg.h"
#include "mycontroller.h"
#include "dr/dr_controller.h"
#include "pzm/pzm_fpd.h"

#include "offline_devices.h"

static int connections, requests, writes, polls, timeReads;
static bool automaticIdle;
static quint64 lastWrite, lastPoll, lastTimeRead, lastParameterRead;
static QMap<int, quint64> parameterIds;
static bool delayParameters;
static int rejectedParameter;
static bool delayReply, delayConnection, delayDisconnect, rejectWrite;
MyController::MyController(QObject *parent) : QObject(parent) {}
MyController::~MyController() { emit modbusStateChanged(Disconnected); }
int MyController::ConnectionController()
{
    ++connections;
    emit modbusStateChanged(delayConnection ? Connecting : Connected);
    return 0;
}
int MyController::DisconnectionController()
{
    if (!delayDisconnect)
        emit modbusStateChanged(Disconnected);
    return 0;
}
struct ReadRequest
{
    int address;
    quint16 count;
    int station;
    quint64 id;
};
static QList<ReadRequest> reads;

void MyController::readData(int address, quint16 count, int station, quint64 requestId)
{
    reads.append(ReadRequest{address, count, station, requestId});
    if (address == 7)
    {
        ++timeReads;
        lastTimeRead = requestId;
    }
    if (address == 5)
        lastParameterRead = requestId;
    if (address == 11)
    {
        if (automaticIdle && !QFile::exists("data/.exposure-pending"))
        {
            emit readDataFinished({{11, 0}}, requestId);
            return;
        }
        lastPoll = requestId;
        ++polls;
    }
}
bool MyController::writeData(int address, quint16, int, QVector<quint16>, quint64 requestId)
{
    ++writes;
    if (address >= 5 && address <= 7)
    {
        parameterIds.insert(address, requestId);
        if (address == rejectedParameter)
            return false;
        if (delayParameters)
            return true;
    }
    if (address == 13)
    {
        lastWrite = requestId;
        ++requests;
        if (rejectWrite)
            return false;
        if (delayReply)
            return true;
    }
    emit writeDataFinished(address, true, requestId);
    return true;
}
void MyController::onModbusErrorOccurred(QModbusDevice::Error) {}
void MyController::onModbusStateChanged(QModbusDevice::State) {}

class MainWindowTest : public QObject
{
    Q_OBJECT
    QTemporaryDir sandbox;
    const QString original = QDir::currentPath();

    void choose(MainWindow &window, const QString &name)
    {
        auto *dialog = window.findChild<SystemSetting *>();
        QVERIFY(dialog);
        QTimer::singleShot(0, dialog, [dialog, name] {
            dialog->findChild<QComboBox *>("fpdName")->setCurrentText(name == "None" ? QString("无") : name);
            dialog->findChild<QPushButton *>("sysOk")->click();
            if (dialog->isVisible())
                dialog->reject();
        });
        window.findChild<QPushButton *>("systemSetting")->click();
        QCOMPARE(SettingCfg::getInstance().getSystemSettingCfg().fpdName, name);
    }

    void replyStatus(MainWindow &window, quint16 status)
    {
        const int before = polls;
        QVERIFY(QMetaObject::invokeMethod(&window, "onReadExposureStatusTimerOutTime"));
        QCOMPARE(polls, before + 1);
        QVERIFY(lastPoll != 0);
        emit window.findChild<MyController *>()->readDataFinished({{11, status}}, lastPoll);
    }

    void deliverFrame(MainWindow &window, char value = 100)
    {
        auto *pixels = new char[128]();
        pixels[0] = value;
        emit window.findChild<CPZM_Fpd *>()->pzm_fpd_img_received_sig(pixels, 8, 8, 16);
        QCoreApplication::processEvents();
    }

    void connectDetector(MainWindow &window, const QString &model = "PZM4343Z")
    {
        choose(window, model);
        window.findChild<QPushButton *>("connect")->click();
        auto *fpd = window.findChild<CPZM_Fpd *>();
        QVERIFY(fpd);
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QTRY_VERIFY(window.findChild<QPushButton *>("exposure")->isEnabled());
    }

private slots:
    void initTestCase()
    {
        const QString xml = QFINDTESTDATA("../../tarsier/data/base.xml");
        QVERIFY(sandbox.isValid());
        QVERIFY(QDir::setCurrent(sandbox.path()));
        QVERIFY(QDir().mkdir("data"));
        QVERIFY(QFile::copy(xml, "data/base.xml"));
    }
    void cleanupTestCase() { QVERIFY(QDir::setCurrent(original)); }
    void init()
    {
        if (QFile::exists("data/.exposure-pending"))
            QVERIFY(QFile::remove("data/.exposure-pending"));
        automaticIdle = true;
        timeReads = 0;
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.clear();
        ini.setValue("System/hvCtrlIntfName", "NIC");
        ini.sync();
        SettingCfg::getInstance().readBaseConfig();
        SettingCfg::getInstance().readSettingConfig();
        connections = requests = acquisitions = writes = polls = 0;
        detectorConstructions = networkChecks = 0;
        allowRaw = allowTiff = true;
        lastWrite = lastPoll = lastTimeRead = lastParameterRead = 0;
        reads.clear();
        parameterIds.clear();
        rejectedParameter = 0;
        delayParameters = rejectAed = false;
        initOk = disconnectOk = captureDirectoryOk = true;
        delayReply = delayConnection = delayDisconnect = rejectWrite = false;
    }
    void exitOnlyClosesApplication()
    {
        MainWindow window;
        window.show();
        auto *dialog = window.findChild<ExitSystem *>();
        auto *exit = window.findChild<QPushButton *>("exitSystem");
        QVERIFY(dialog && exit);
        QVERIFY(!dialog->findChild<QPushButton *>("exitShutdown"));
        QVERIFY(dialog->findChild<QLabel *>("exitHint")->text().contains("仅关闭程序"));
        auto *cancel = dialog->findChild<QPushButton *>("exitCancel");
        auto *confirm = dialog->findChild<QPushButton *>("exitOk");
        QVERIFY(cancel && confirm);
        QTimer::singleShot(0, cancel, &QPushButton::click);
        exit->click();
        QVERIFY(window.isVisible());
        QVERIFY(!window.findChild<MaskWidget *>()->isVisible());
        QTimer::singleShot(0, dialog, &QDialog::reject);
        exit->click();
        QVERIFY(window.isVisible());
        QVERIFY(!window.findChild<MaskWidget *>()->isVisible());
        QTimer::singleShot(0, confirm, &QPushButton::click);
        exit->click();
        QVERIFY(!window.isVisible());
    }

    void monitoringRequests()
    {
        MyController transport;
        DrController dr(transport);
        dr.readState(17);
        dr.readMeters(17);
        dr.readRangeStatus(17);
        dr.readBatteryLevel(17);
        dr.readDuration(17);
        dr.readDuration(17); // 同一地址已有请求时不重复提交。
        const QList<int> addresses{4, 8, 10, 14, 7};
        QCOMPARE(reads.size(), addresses.size());
        for (int i = 0; i < reads.size(); ++i)
        {
            QCOMPARE(reads[i].address, addresses[i]);
            QCOMPARE(reads[i].count, quint16(i == 1 ? 2 : 1));
            QCOMPARE(reads[i].station, 17);
            QCOMPARE(reads[i].id != 0, i == 4);
        }
    }

    void monitoringTimers()
    {
        MyController transport;
        DrController dr(transport);
        auto *meters = dr.findChild<QTimer *>("drMetersTimer");
        auto *battery = dr.findChild<QTimer *>("drBatteryTimer");
        auto *state = dr.findChild<QTimer *>("drStateTimer");
        auto *range = dr.findChild<QTimer *>("drRangeTimer");
        QVERIFY(meters && battery && state && range);
        QSignalSpy due(&dr, &DrController::durationReadDue);
        int station = 17;
        dr.startMonitoring([&] { return station; }, false);
        QCOMPARE(reads.size(), 1);
        QCOMPARE(reads.first().address, 14);
        QCOMPARE(reads.first().station, 17);
        QVERIFY(meters->isActive() && battery->isActive() && state->isActive());
        QVERIFY(!range->isActive());
        QCOMPARE(meters->interval(), 1000);
        QCOMPARE(state->interval(), 1000);
        QCOMPARE(battery->interval(), 60000);
        dr.startRangeMonitoring();
        QVERIFY(range->isActive());
        QCOMPARE(range->interval(), 1000);

        station = 23;
        for (auto *timer : {meters, state, range, battery})
            QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
        const QList<int> expected{14, 8, 4, 10, 14};
        QCOMPARE(reads.size(), expected.size());
        for (int i = 1; i < reads.size(); ++i)
        {
            QCOMPARE(reads[i].address, expected[i]);
            QCOMPARE(reads[i].station, station);
        }
        QCOMPARE(due.size(), 1);
        QCOMPARE(due.first().first().toInt(), station);

        dr.stopMonitoring();
        dr.startRangeMonitoring();
        for (auto *timer : {meters, state, range, battery})
        {
            QVERIFY(!timer->isActive());
            QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
        }
        QCOMPARE(reads.size(), expected.size());
        QCOMPARE(due.size(), 1);
        dr.startMonitoring([] { return 5; }, true);
        QVERIFY(range->isActive());
        QCOMPARE(reads.size(), expected.size() + 1);
        QCOMPARE(reads.last().station, 5);
        QCOMPARE(reads.last().address, 14);
    }

    void monitoringPauseAndReconnect()
    {
        MainWindow window;
        delayParameters = true;
        choose(window, "None");
        auto *transport = window.findChild<MyController *>();
        auto *meters = window.findChild<QTimer *>("drMetersTimer");
        auto *range = window.findChild<QTimer *>("drRangeTimer");
        QVERIFY(transport && meters && range);
        QVERIFY(!meters->isActive());
        QCOMPARE(parameterIds.size(), 3);
        for (int address : parameterIds.keys())
            emit transport->writeDataFinished(address, true, parameterIds[address]);
        QVERIFY(meters->isActive());
        window.findChild<QPushButton *>("range")->click();
        QVERIFY(range->isActive());
        QVERIFY(QMetaObject::invokeMethod(meters, "timeout"));
        const auto stale = lastTimeRead;
        QVERIFY(stale);
        emit transport->modbusStateChanged(Disconnecting);
        QVERIFY(!meters->isActive() && !range->isActive());
        emit transport->modbusStateChanged(Disconnected);
        delayParameters = false;
        emit transport->modbusStateChanged(Connected);
        QVERIFY(meters->isActive());
        QCOMPARE(reads.last().address, 14);
        QVERIFY(QMetaObject::invokeMethod(meters, "timeout"));
        QVERIFY(lastTimeRead && lastTimeRead != stale);
        emit transport->readDataFinished({{7, 700}}, stale);
        QVERIFY(QMetaObject::invokeMethod(meters, "timeout"));
        QCOMPARE(timeReads, 2);
    }

    void monitoringDisplay()
    {
        MainWindow window;
        choose(window, "None");
        auto *transport = window.findChild<MyController *>();
        auto *state = window.findChild<QLabel *>("chargeState");
        auto *range = window.findChild<QPushButton *>("range");
        auto *duration = window.findChild<QLabel *>("exposureTimeRead");
        const auto previous = duration->text();
        const auto before = writes;
        emit transport->readDataFinished({{4, 1}, {7, 700}, {8, 66}, {9, 1234}, {10, 1}, {14, 71}}, 0);
        QCOMPARE(state->text(), QString("高温"));
        QCOMPARE(window.findChild<QLabel *>("voltmeter")->text(), QString("66"));
        QCOMPARE(window.findChild<QLabel *>("ammeter")->text(), QString("1234"));
        QVERIFY(range->isChecked());
        QCOMPARE(window.findChild<QLineEdit *>("batteryLevel")->text(), QString("71%"));
        QCOMPARE(duration->text(), previous);
        emit transport->readDataFinished({{4, 0}, {10, 0}}, 98765);
        QCOMPARE(state->text(), QString("高温"));
        QVERIFY(range->isChecked());
        emit transport->readDataFinished({{4, 0}, {10, 0}}, 0);
        QVERIFY(state->text().isEmpty());
        QVERIFY(!range->isChecked());
        QCOMPARE(writes, before);
    }

    void monitoringBatteryCurve()
    {
        MyController transport;
        DrController dr(transport);
        QSignalSpy levels(&dr, &DrController::batteryLevelRead);
        QSignalSpy voltages(&dr, &DrController::batteryVoltageRead);
        const QList<int> cells{2400, 2500, 3500, 3600, 3680, 3700, 3730, 3770,
                               3790, 3820, 3870, 3930, 4000, 4080, 4200, 4300};
        const QList<int> expected{0, 0, 5, 7, 10, 15, 20, 30, 40, 50, 60, 70, 80, 90, 100, 100};
        for (int i = 0; i < cells.size(); ++i)
        {
            dr.processMonitoringReply({{15, quint16(cells[i] * 6)}}, 0, true);
            QCOMPARE(levels.size(), 1);
            QCOMPARE(levels.takeFirst().first().toInt(), expected[i]);
            QCOMPARE(voltages.size(), 1);
            QCOMPARE(voltages.takeFirst().first().toInt(), cells[i] * 6);
        }
    }

    void lowBatteryOnlyWarns()
    {
        MainWindow window;
        choose(window, "None");
        window.show();
        auto *controller = window.findChild<MyController *>();
        auto *warning = window.findChild<LowBatteryWarning *>();
        QVERIFY(controller && warning);
        QVERIFY(!warning->findChild<QPushButton *>("pushButton_nowShutDown"));
        QVERIFY(!warning->findChild<QLineEdit *>("lineEdit_shutDownTime"));
        auto *later = warning->findChild<QPushButton *>("pushButton_tenMinutesLater");
        auto *dismiss = warning->findChild<QPushButton *>("pushButton_notPrompt");
        QVERIFY(later && dismiss);
        auto voltage = [controller](quint16 value) {
            emit controller->readDataFinished({{15, value}}, 0);
        };
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.isAutoOff = 0;
        voltage(3200 * 6);
        QVERIFY(!warning->isVisible());
        cfg.isAutoOff = 1;
        voltage(3700 * 6);
        QVERIFY(warning->isVisible());
        QCOMPARE(window.findChild<QLineEdit *>("batteryLevel")->text(), QString("15%"));
        later->click();
        voltage(3600 * 6);
        QCOMPARE(window.findChild<QLineEdit *>("batteryLevel")->text(), QString("7%"));
        QVERIFY(!warning->isVisible());
        voltage(3200 * 6);
        QVERIFY(warning->isVisible());
        QVERIFY(warning->findChild<QLabel *>("label_promptMsg1")->text().contains("立即"));
        QVERIFY(warning->findChild<QLabel *>("batteryHint")->text().contains("不会自动关机"));
        dismiss->click();
        voltage(3100 * 6);
        QVERIFY(!warning->isVisible());
        voltage(3800 * 6);
        voltage(3100 * 6);
        QVERIFY(warning->isVisible());
        emit controller->modbusStateChanged(Disconnected);
        QVERIFY(!warning->isVisible());
        QVERIFY(window.isVisible());
    }

    void networkSelection()
    {
        QScopedValueRollback<QList<FpdNetworkInterface>> restore(testInterfaces);
        auto &cfg = SettingCfg::getInstance();
        QVERIFY(cfg.selectFpd("3543Z"));
        auto *model = cfg.currentFpdModel();
        auto &name = cfg.getFpdSettingCfg().interfaceName;
        const auto ready = QNetworkInterface::IsUp | QNetworkInterface::IsRunning;
        testInterfaces = {
            {1, "wifi0", QNetworkInterface::Wifi, ready, {model->host_ip}},
            {2, "eth0", QNetworkInterface::Ethernet, ready, {"192.0.2.1"}},
            {3, "eth1", QNetworkInterface::Ethernet, ready, {"192.0.2.2", model->host_ip}}
        };
        CPZM_Fpd detector(nullptr, model, IP_INTF_ETHERNET);
        QCOMPARE(networkChecks, 0);
        auto attempt = [&] { return detector.connect_to_fpd(model, IP_INTF_ETHERNET); };
        QVERIFY(attempt());
        QCOMPARE(detector.get_fpd_used_if_idx(), 3);
        QVERIFY(detector.networkCheckSummary().contains("eth1"));
        QVERIFY(detector.networkCheckSummary().contains("wifi0"));
        QVERIFY(detector.networkCheckSummary().contains("核对路由"));
        QVERIFY(detector.disconnect_from_fpd(model));
        testInterfaces[1].ipv4 << model->host_ip;
        QSignalSpy errors(&detector, &CPZM_Fpd::fpdErrorOccurred);
        auto rejected = [&](const QString &reason) {
            QVERIFY(!attempt());
            QVERIFY(!detector.library_loaded());
            QCOMPARE(detector.get_fpd_used_if_idx(), -1);
            QCOMPARE(errors.size(), 1);
            QVERIFY(errors.takeFirst().first().toString().contains(reason));
        };
        rejected("interfaceName");
        name = "eth0";
        QVERIFY(attempt());
        QCOMPARE(detector.get_fpd_used_if_idx(), 2);
        QVERIFY(detector.disconnect_from_fpd(model));
        name = "missing";
        rejected("找不到");
        name = "wifi0";
        rejected("Ethernet");
        name = "eth1";
        testInterfaces[2].flags = QNetworkInterface::IsUp;
        rejected("链路");
        testInterfaces[2].flags = QNetworkInterface::IsRunning;
        rejected("未启用");
        testInterfaces[2].flags = ready | QNetworkInterface::IsLoopBack;
        rejected("有效");
        testInterfaces[2].flags = ready;
        testInterfaces[2].ipv4.clear();
        rejected(model->host_ip);
        name.clear();
        testInterfaces.clear();
        rejected("未找到");
    }

    void networkRetry()
    {
        QScopedValueRollback<QList<FpdNetworkInterface>> restore(testInterfaces);
        testInterfaces[0].ipv4.clear();
        MainWindow window;
        choose(window, "None");
        choose(window, "PZM4343Z");
        QCOMPARE(networkChecks, 0);
        auto *button = window.findChild<QPushButton *>("connect");
        auto *label = window.findChild<QLabel *>("IPaddr");
        auto *detector = window.findChild<CPZM_Fpd *>();
        QVERIFY(button && label && detector);
        const int before = connections;
        button->click();
        QTRY_VERIFY(window.statusBar()->currentMessage().contains("静态 IPv4"));
        QVERIFY(button->isEnabled());
        QVERIFY(!detector->library_loaded());
        QCOMPARE(label->text(), QString("IP:--"));
        QVERIFY(window.findChild<QPushButton *>("systemSetting")->isEnabled());
        const int reads = timeReads;
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        QCOMPARE(timeReads, reads + 1);
        testInterfaces[0].ipv4 << "192.168.11.252";
        button->click();
        QCOMPARE(networkChecks, 2);
        QCOMPARE(connections, before);
        QVERIFY(detector->library_loaded());
        QCOMPARE(label->text(), QString("IP:192.168.11.252"));
        QVERIFY(label->toolTip().contains("wifi0"));
        QVERIFY(!label->toolTip().contains("核对路由"));
        emit detector->pzm_fpd_comm_sig(EVENT_LINKUP);
        QTRY_VERIFY(window.findChild<QPushButton *>("exposure")->isEnabled());
    }

    void missingXmlAndSparseOptions()
    {
        QFile xml("data/base.xml");
        QVERIFY(xml.open(QIODevice::ReadOnly));
        const QByteArray originalXml = xml.readAll();
        QVERIFY(xml.remove());
        auto &cfg = SettingCfg::getInstance();
        cfg.readBaseConfig();
        cfg.readSettingConfig();
        {
            MainWindow window;
            QVERIFY(window.findChild<QComboBox *>("exposureSelCombox")->count() > 0);
            QCOMPARE(connections, 0);
        }
        QVERIFY(xml.open(QIODevice::WriteOnly));
        xml.write("<base><exposure_opts><opt><type>1</type><idx>7</idx><title>manual</title></opt></exposure_opts></base>");
        xml.close();
        cfg.readBaseConfig();
        cfg.readSettingConfig();
        {
            MainWindow window;
            QCOMPARE(window.findChild<QComboBox *>("exposureSelCombox")->currentData().toInt(), 7);
            QCOMPARE(connections, 0);
        }
        QVERIFY(xml.open(QIODevice::WriteOnly));
        QCOMPARE(xml.write(originalXml), qint64(originalXml.size()));
    }

    void invalidXmlPreservesManualSettings_data()
    {
        QTest::addColumn<QByteArray>("xml");
        QTest::newRow("missing") << QByteArray();
        QTest::newRow("broken") << QByteArray("<base>");
        QTest::newRow("wrong-root") << QByteArray("<other><exposure_opts><opt><type>1</type>"
                                                   "<idx>4</idx><title>manual</title></opt></exposure_opts></other>");
        QTest::newRow("no-options") << QByteArray("<base/>");
        QTest::newRow("invalid-options") << QByteArray("<base><exposure_opts><opt/></exposure_opts></base>");
    }

    void invalidXmlPreservesManualSettings()
    {
        QFETCH(QByteArray, xml);
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("UserSettings/currExposureOpt", 4);
        ini.setValue("RtuSerial/tubeVol", 65);
        ini.sync();
        QFile file("data/base.xml");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto originalXml = file.readAll();
        QVERIFY(file.remove());
        if (!xml.isEmpty())
        {
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(xml), qint64(xml.size()));
            file.close();
        }
        auto &cfg = SettingCfg::getInstance();
        cfg.readBaseConfig();
        cfg.readSettingConfig();
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(originalXml), qint64(originalXml.size()));
        file.close();
        MainWindow window;
        QVERIFY(!cfg.baseConfigValid());
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QVERIFY(!window.findChild<QComboBox *>("exposureSelCombox")->isEnabled());
        QVERIFY(window.statusBar()->currentMessage().contains("base.xml"));
        QVERIFY(!window.findChild<CPZM_Fpd *>());
        QCOMPARE(connections, 0);
        QCOMPARE(writes, 0);
        QCOMPARE(cfg.getSystemSettingCfg().currExposureOpt, 4);
        QCOMPARE(cfg.getSystemSettingCfg().tubeVol, 65);
        ini.sync();
        QCOMPARE(ini.value("UserSettings/currExposureOpt").toInt(), 4);
        QCOMPARE(ini.value("RtuSerial/tubeVol").toInt(), 65);
    }

    void missingPortNeedsExplicitSelection()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("System/hvCtrlIntfName", "missing-test-port");
        ini.setValue("Fpd/fpdName", "PZM4343Z");
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        MainWindow window;
        QCOMPARE(connections, 0);
        QCOMPARE(writes, 0);
        QVERIFY(!window.findChild<CPZM_Fpd *>());
        ini.sync();
        QCOMPARE(ini.value("System/hvCtrlIntfName").toString(), QString("missing-test-port"));
        auto *dialog = window.findChild<SystemSetting *>();
        QTimer::singleShot(0, dialog, [dialog] {
            dialog->findChild<QComboBox *>("hvCtrlIntf")->setCurrentText("NIC");
            dialog->findChild<QPushButton *>("sysOk")->click();
            if (dialog->isVisible())
                dialog->reject();
        });
        window.findChild<QPushButton *>("systemSetting")->click();
        QCOMPARE(connections, 1);
        QVERIFY(window.findChild<CPZM_Fpd *>());
        ini.sync();
        QCOMPARE(ini.value("System/hvCtrlIntfName").toString(), QString("NIC"));
    }

    void obsoleteOptionRequiresSelection()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("UserSettings/currExposureOpt", 99);
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        MainWindow window;
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        QCOMPARE(options->currentIndex(), -1);
        QCOMPARE(connections, 0);
        QCOMPARE(writes, 0);
        ini.sync();
        QCOMPARE(ini.value("UserSettings/currExposureOpt").toInt(), 99);
        options->setCurrentIndex(options->findData(1));
        QCOMPARE(connections, 0);
        choose(window, "None");
        QCOMPARE(connections, 1);
        QCOMPARE(writes, 3);
    }

    void obsoleteOptionRestart()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("UserSettings/currExposureOpt", 99);
        ini.sync();
        auto &cfg = SettingCfg::getInstance();
        cfg.readSettingConfig();
        {
            MainWindow window;
            auto *options = window.findChild<QComboBox *>("exposureSelCombox");
            options->setCurrentIndex(options->findData(4));
            window.findChild<ExpoParamSettingDialog *>()->reject();
            QCOMPARE(options->currentIndex(), -1);
            options->setCurrentIndex(options->findData(2));
            QVERIFY(cfg.selectionPending());
            ini.sync();
            QCOMPARE(ini.value("UserSettings/currExposureOpt").toInt(), 99);
        }
        cfg.readSettingConfig();
        MainWindow window;
        QCOMPARE(connections, 0);
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(2));
        choose(window, "None");
        QCOMPARE(connections, 1);
        ini.sync();
        QCOMPARE(ini.value("UserSettings/currExposureOpt").toInt(), 2);
    }

    void invalidIni_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("bad");
        QTest::newRow("vol") << QString("RtuSerial/tubeVol") << QString("-1");
        QTest::newRow("amt") << QString("RtuSerial/tubeAmt") << QString("bad");
        QTest::newRow("duration") << QString("RtuSerial/exposureTimeIndex") << QString("999");
        QTest::newRow("broadcast") << QString("RtuSerial/serverAddress") << QString("0");
        QTest::newRow("timeout") << QString("RtuSerial/timeout") << QString("bad");
        QTest::newRow("retries") << QString("RtuSerial/numberOfRetries") << QString("-1");
        QTest::newRow("ip") << QString("Mb_TCP/IP_Addr") << QString("invalid");
        QTest::newRow("port") << QString("Mb_TCP/TCP_Port") << QString("65536");
    }

    void invalidIni()
    {
        QFETCH(QString, key);
        QFETCH(QString, bad);
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "PZM3543Z");
        ini.setValue("UserSettings/currExposureOpt", 4);
        ini.setValue("RtuSerial/tubeVol", 70);
        ini.setValue("RtuSerial/tubeAmt", 3000);
        ini.setValue("RtuSerial/exposureTimeIndex", 0);
        ini.setValue(key, bad);
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        MainWindow window;
        QCOMPARE(connections, 0);
        QCOMPARE(writes, 0);
        QVERIFY(!window.findChild<CPZM_Fpd *>());
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        ini.sync();
        QCOMPARE(ini.value(key).toString(), bad);
    }

    void missingManualParameterRequiresConfirmation()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("UserSettings/currExposureOpt", 4);
        ini.setValue("RtuSerial/tubeVol", 70);
        ini.setValue("RtuSerial/exposureTimeIndex", 0);
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        MainWindow window;
        QCOMPARE(connections, 0);
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        QCOMPARE(options->currentIndex(), -1);
        options->setCurrentIndex(options->findData(4));
        auto *dialog = window.findChild<ExpoParamSettingDialog *>();
        dialog->findChild<QLineEdit *>("tubeAmtLineEdit")->setText("2000");
        dialog->findChild<QPushButton *>("okBtn")->click();
        QCOMPARE(connections, 0);
        ini.sync();
        QVERIFY(!ini.contains("RtuSerial/tubeAmt"));
        choose(window, "None");
        QCOMPARE(connections, 1);
        ini.sync();
        QCOMPARE(ini.value("RtuSerial/tubeAmt").toInt(), 2000);
    }

    void parameterBatchSynchronous()
    {
        MyController transport;
        DrController dr(transport);
        connect(&transport, &MyController::writeDataFinished, &dr, &DrController::processParameterReply);
        QSignalSpy done(&dr, &DrController::parameterSyncSucceeded);
        QSignalSpy failed(&dr, &DrController::parameterSyncFailed);
        auto *deadline = dr.findChild<QTimer *>("parameterDeadline");
        QVERIFY(deadline);
        const auto before = dr.nextRequestId();
        QVERIFY(dr.synchronizeParameters({70, 3000, 0}, 1));
        QCOMPARE(writes, 3);
        QCOMPARE(done.size(), 1);
        QCOMPARE(failed.size(), 0);
        QVERIFY(!dr.parameterSyncActive() && !deadline->isActive());
        QVERIFY(before < parameterIds[5] && parameterIds[5] < parameterIds[6]
                && parameterIds[6] < parameterIds[7] && parameterIds[7] < dr.nextRequestId());

        // 第二项提交失败，第三项不得继续发送。迟到回复不能恢复确认。
        rejectedParameter = 6;
        QVERIFY(dr.synchronizeParameters({70, 3000, 1}, 1));
        QCOMPARE(writes, 5);
        QCOMPARE(failed.size(), 1);
        QVERIFY(!dr.parameterSyncActive() && !deadline->isActive());
        emit transport.writeDataFinished(6, true, parameterIds[6]);
        QCOMPARE(done.size(), 1);
    }

    void parameterBatchMatching()
    {
        MyController transport;
        DrController dr(transport);
        QSignalSpy done(&dr, &DrController::parameterSyncSucceeded);
        QSignalSpy failed(&dr, &DrController::parameterSyncFailed);
        delayParameters = true;
        const DrParameters params{70, 3000, 0};
        QVERIFY(!dr.synchronizeParameters({70, 3000, -1}, 1));
        QVERIFY(!dr.synchronizeParameters(params, 0));
        QCOMPARE(writes, 0);
        QVERIFY(dr.synchronizeParameters(params, 1));
        QVERIFY(!dr.synchronizeParameters(params, 1));
        QCOMPARE(writes, 3);
        const auto old = parameterIds;
        dr.cancelParameterSync();
        QVERIFY(dr.synchronizeParameters(params, 1));
        for (int address : old.keys())
            dr.processParameterReply(address, false, old.value(address));
        dr.processParameterReply(5, false, 0);
        dr.processParameterReply(5, false, parameterIds[6]);
        dr.processParameterReply(7, true, parameterIds[7]);
        dr.processParameterReply(7, false, parameterIds[7]);
        dr.processParameterReply(6, true, parameterIds[6]);
        QVERIFY(dr.parameterSyncActive());
        QCOMPARE(done.size(), 0);
        QCOMPARE(failed.size(), 0);
        dr.processParameterReply(5, true, parameterIds[5]);
        dr.processParameterReply(5, true, parameterIds[5]);
        QCOMPARE(done.size(), 1);
        QVERIFY(!dr.parameterSyncActive());
    }

    void parameterBatchReentrantCancel()
    {
        MyController transport;
        DrController dr(transport);
        QSignalSpy done(&dr, &DrController::parameterSyncSucceeded);
        const DrParameters params{70, 3000, 0};
        connect(&transport, &MyController::writeDataFinished, &dr, [&](int, bool, quint64) {
            // 在第一项同步回复时替换批次，旧调用栈返回后不得继续发送。
            dr.cancelParameterSync();
            delayParameters = true;
            QVERIFY(dr.synchronizeParameters(params, 1));
        });
        QVERIFY(dr.synchronizeParameters(params, 1));
        QCOMPARE(writes, 4);
        QVERIFY(dr.parameterSyncActive());
        for (int address : parameterIds.keys())
            dr.processParameterReply(address, true, parameterIds.value(address));
        QCOMPARE(done.size(), 1);
    }

    void durationReplyAcrossSessions()
    {
        MyController transport;
        DrController dr(transport);
        dr.readDuration(1);
        QSignalSpy received(&dr, &DrController::durationRead);
        const auto paused = lastTimeRead;
        dr.stopMonitoring();
        dr.readDuration(1);
        QCOMPARE(timeReads, 1);
        dr.processMonitoringReply({{7, 500}}, paused, true);
        QCOMPARE(received.size(), 0);
        dr.readDuration(1);
        const auto old = lastTimeRead;
        QVERIFY(old != paused);
        emit transport.modbusStateChanged(Disconnecting);
        emit transport.modbusStateChanged(Disconnected);
        emit transport.modbusStateChanged(Connected);
        dr.readDuration(1);
        QCOMPARE(timeReads, 3);
        QVERIFY(lastTimeRead != old);
        dr.processMonitoringReply({{7, 500}}, old, true);
        dr.processMonitoringReply({{7, 500}}, 0, true);
        QCOMPARE(received.size(), 0);
        dr.processMonitoringReply({{7, 699}}, lastTimeRead, true);
        dr.processMonitoringReply({{7, 699}}, lastTimeRead, true);
        QCOMPARE(received.size(), 1);
        QCOMPARE(received.first().at(0).toInt(), 699);
        QCOMPARE(received.first().at(1).toInt(), 4);
    }

    void durationReplyValidation()
    {
        MyController transport;
        DrController dr(transport);
        QSignalSpy unmatched(&dr, &DrController::durationUnmatched);
        QSignalSpy received(&dr, &DrController::durationRead);
        QSignalSpy failed(&dr, &DrController::parameterSyncFailed);
        dr.readDuration(1);
        dr.processMonitoringReply({{7, 700}}, lastTimeRead, false);
        QCOMPARE(received.size(), 0);
        QCOMPARE(failed.size(), 0);
        dr.readDuration(1);
        dr.processMonitoringReply({{8, 700}}, lastTimeRead, true);
        QCOMPARE(failed.size(), 1);
        dr.readDuration(1);
        dr.processMonitoringReply({{7, 725}}, lastTimeRead, true);
        QCOMPARE(unmatched.size(), 1);
        QCOMPARE(unmatched.first().first().toInt(), 725);
        QCOMPARE(failed.size(), 2);
        QCOMPARE(received.size(), 0);
    }

    void interruptedParameterBatch()
    {
        MyController transport;
        DrController dr(transport);
        QSignalSpy failed(&dr, &DrController::parameterSyncFailed);
        QSignalSpy done(&dr, &DrController::parameterSyncSucceeded);
        delayParameters = true;
        const DrParameters params{70, 3000, 0};
        QVERIFY(dr.synchronizeParameters(params, 1));
        const auto old = parameterIds;
        emit transport.modbusStateChanged(Disconnecting);
        QVERIFY(!dr.parameterSyncActive());
        QVERIFY(dr.hasParameterFailure());
        QVERIFY(!dr.findChild<QTimer *>("parameterDeadline")->isActive());
        emit transport.modbusStateChanged(Disconnected);
        QVERIFY(dr.hasParameterFailure());
        QCOMPARE(failed.size(), 0); // 断开通知本身不能再触发一次主动断开。
        QCOMPARE(writes, 3);
        emit transport.modbusStateChanged(Connected);
        QVERIFY(dr.synchronizeParameters(params, 1));
        QVERIFY(!dr.hasParameterFailure());
        for (int address : old.keys())
            dr.processParameterReply(address, true, old.value(address));
        QCOMPARE(done.size(), 0);
        for (int address : parameterIds.keys())
            dr.processParameterReply(address, true, parameterIds.value(address));
        QCOMPARE(done.size(), 1);
        QVERIFY(!dr.hasParameterFailure());
    }

    void parameterFailureKeepsFirstError()
    {
        MainWindow window;
        delayParameters = true;
        choose(window, "None");
        auto *transport = window.findChild<MyController *>();
        emit transport->modbusErrorOccurred("first-error");
        emit transport->modbusErrorOccurred("later-error");
        emit transport->writeDataFinished(6, false, parameterIds.value(6));
        const auto message = window.statusBar()->currentMessage();
        QVERIFY(message.contains("first-error"));
        QVERIFY(!message.contains("later-error"));
        QVERIFY(message.contains("参数未确认"));
        for (int address : parameterIds.keys())
            emit transport->writeDataFinished(address, true, parameterIds.value(address));
        QCOMPARE(window.statusBar()->currentMessage(), message);
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QVERIFY(!window.findChild<QTimer *>("drMetersTimer")->isActive());
    }

    void parameterConfirmation()
    {
        MainWindow window;
        delayParameters = true;
        choose(window, "None");
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *controller = window.findChild<MyController *>();
        QCOMPARE(parameterIds.size(), 3);
        QVERIFY(!expose->isEnabled());
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QCOMPARE(requests, 0);
        emit controller->writeDataFinished(7, true, parameterIds[7]);
        emit controller->writeDataFinished(7, true, parameterIds[7]);
        emit controller->writeDataFinished(5, true, parameterIds[5]);
        QVERIFY(!expose->isEnabled());
        emit controller->writeDataFinished(6, true, parameterIds[6]);
        QVERIFY(expose->isEnabled());
        const auto old = parameterIds;
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(2));
        QVERIFY(!expose->isEnabled());
        for (int address : old.keys())
            emit controller->writeDataFinished(address, true, old[address]);
        QVERIFY(!expose->isEnabled());
        emit controller->writeDataFinished(6, false, parameterIds[6]);
        QVERIFY(window.statusBar()->currentMessage().contains("参数未确认"));
        QVERIFY(!expose->isEnabled());
        QVERIFY(window.findChild<QPushButton *>("systemSetting")->isEnabled());
    }

    void parameterTimeout()
    {
        MainWindow window;
        delayParameters = true;
        window.findChild<QTimer *>("parameterDeadline")->setInterval(50);
        choose(window, "None");
        QTRY_VERIFY(window.findChild<QPushButton *>("systemSetting")->isEnabled());
        for (int address : parameterIds.keys())
            emit window.findChild<MyController *>()->writeDataFinished(address, true, parameterIds[address]);
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
    }

    void staleReadAndManualCancel()
    {
        MainWindow window;
        choose(window, "None");
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        QVERIFY(lastTimeRead);
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(0));
        emit window.findChild<MyController *>()->readDataFinished({{7, 700}}, lastTimeRead);
        QCOMPARE(options->currentData().toInt(), 0);
        QCOMPARE(SettingCfg::getInstance().getSystemSettingCfg().exposureTimeIndex, 10);
        options->setCurrentIndex(options->findData(4));
        QVERIFY(QMetaObject::invokeMethod(&window, "onTextMessageReceived",
                                          Q_ARG(QString, QString("{\"exposure\":1}"))));
        window.findChild<ExpoParamSettingDialog *>()->reject();
        QCOMPARE(options->currentData().toInt(), 0);
        QKeyEvent event(QEvent::KeyPress, Qt::Key_VolumeUp, Qt::NoModifier, "", true);
        QCoreApplication::sendEvent(&window, &event);
        QCOMPARE(requests, 0);
        QVERIFY(window.findChild<QPushButton *>("exposure")->isEnabled());
    }

    void startupBusy()
    {
        automaticIdle = false;
        MainWindow window;
        choose(window, "None");
        QCOMPARE(writes, 0);
        QVERIFY(lastPoll);
        auto *controller = window.findChild<MyController *>();
        emit controller->readDataFinished({{11, 1}}, lastPoll);
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QCOMPARE(writes, 0);
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("verifyIdle")->isHidden());
        QVERIFY(!window.findChild<QPushButton *>("systemSetting")->isEnabled());
    }

    void initialReadFailure_data()
    {
        QTest::addColumn<QString>("failure");
        QTest::newRow("empty") << QString("empty");
        QTest::newRow("disconnect") << QString("disconnect");
        QTest::newRow("deadline") << QString("deadline");
    }

    void initialReadFailure()
    {
        QFETCH(QString, failure);
        automaticIdle = false;
        MainWindow window;
        choose(window, "None");
        auto *controller = window.findChild<MyController *>();
        auto *settings = window.findChild<QPushButton *>("systemSetting");
        const auto old = lastPoll;
        QVERIFY(old);
        if (failure == "deadline")
            window.findChild<QTimer *>("exposureDeadline")->start(30);
        else if (failure == "disconnect")
        {
            emit controller->modbusStateChanged(Disconnecting);
            QVERIFY(!settings->isEnabled());
            emit controller->modbusStateChanged(Disconnected);
        }
        else
            emit controller->readDataFinished({}, old);
        QTRY_VERIFY(settings->isEnabled());
        QCOMPARE(writes, 0);
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        choose(window, "None");
        QVERIFY(lastPoll != old);
        emit controller->readDataFinished({{11, 0}}, old);
        QCOMPARE(writes, 0);
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QCOMPARE(writes, 3);
    }

    void restartBeforeNetworkSetup_data()
    {
        QTest::addColumn<QString>("model");
        QTest::newRow("none") << QString("None");
        QTest::newRow("pzm") << QString("PZM4343Z");
    }

    void restartBeforeNetworkSetup()
    {
        QFETCH(QString, model);
        {
            MainWindow first;
            if (model == "None")
                choose(first, model);
            else
                connectDetector(first);
            first.findChild<QPushButton *>("exposure")->click();
            QVERIFY(QFile::exists("data/.exposure-pending"));
        }
        detectorConstructions = networkChecks = 0;
        SettingCfg::getInstance().readSettingConfig();
        MainWindow second;
        auto *verify = second.findChild<QPushButton *>("verifyIdle");
        auto *controller = second.findChild<MyController *>();
        auto *settings = second.findChild<QPushButton *>("systemSetting");
        auto *link = second.findChild<QPushButton *>("connect");
        QVERIFY(!settings->isEnabled() && !link->isEnabled());
        QCOMPARE(connections, 1);
        verify->click();
        emit controller->modbusStateChanged(Disconnected);
        QVERIFY(!settings->isEnabled() && !link->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(!QFile::exists("data/.exposure-pending"));
        QCOMPARE(networkChecks, 0);
        QCOMPARE(detectorConstructions, 0);
        QVERIFY(settings->isEnabled());
        if (model != "None")
        {
            QVERIFY(link->isEnabled());
            link->click();
            QCOMPARE(detectorConstructions, 1);
            auto *fpd = second.findChild<CPZM_Fpd *>();
            QVERIFY(fpd);
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        }
        QTRY_VERIFY(second.findChild<QPushButton *>("exposure")->isEnabled());
    }

    void unfinishedRestart()
    {
        {
            MainWindow first;
            choose(first, "None");
            delayReply = true;
            first.findChild<QPushButton *>("exposure")->click();
            QVERIFY(QFile::exists("data/.exposure-pending"));
        }
        auto &cfg = SettingCfg::getInstance();
        cfg.readSettingConfig();
        MainWindow second;
        QCOMPARE(connections, 1);
        QCOMPARE(writes, 4);
        auto *controller = second.findChild<MyController *>();
        auto *verify = second.findChild<QPushButton *>("verifyIdle");
        auto *expose = second.findChild<QPushButton *>("exposure");
        QVERIFY(!expose->isEnabled());
        cfg.getSystemSettingCfg().serverAddress = 2;
        verify->click();
        QCOMPARE(connections, 1);
        cfg.getSystemSettingCfg().serverAddress = 1;
        verify->click();
        QCOMPARE(connections, 2);
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QVERIFY(!expose->isEnabled());
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(expose->isEnabled());
        QCOMPARE(writes, 4);
        QVERIFY(!QFile::exists("data/.exposure-pending"));
    }

    void cancelledEditorWithPendingRead()
    {
        MainWindow window;
        choose(window, "None");
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(4));
        window.findChild<ExpoParamSettingDialog *>()->reject();
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        QCOMPARE(timeReads, 1);
        emit window.findChild<MyController *>()->readDataFinished({{7, 700}}, lastTimeRead);
        QCOMPARE(options->currentData().toInt(), 1);
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        QCOMPARE(timeReads, 2);
        QVERIFY(window.findChild<QPushButton *>("exposure")->isEnabled());
    }

    void readOnlyRecoveryFailures()
    {
        MainWindow window;
        choose(window, "None");
        auto *controller = window.findChild<MyController *>();
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        emit controller->modbusStateChanged(Disconnected);
        const int before = writes;
        reads.clear();

        verify->click();
        emit controller->readDataFinished({{11, 1}}, lastPoll);
        QCOMPARE(reads.size(), 1);
        verify->click();
        emit controller->readDataFinished({{11, 0}, {12, 0}}, lastPoll);
        QCOMPARE(reads.size(), 2);
        verify->click();
        const auto status = lastPoll;
        emit controller->readDataFinished({{11, 0}}, status);
        QCOMPARE(reads.size(), 4);
        QCOMPARE(reads.last().address, 5);
        QCOMPARE(int(reads.last().count), 3);
        const auto old = lastParameterRead;
        QVERIFY(old && old != status);
        emit controller->readDataFinished({{11, 0}}, status);
        QCOMPARE(reads.size(), 4);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {8, 500}}, old);
        QVERIFY(verify->isEnabled() && !verify->isHidden());
        QVERIFY(ExposureRecovery::hasPending());

        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        const auto expired = lastParameterRead;
        window.findChild<QTimer *>("exposureDeadline")->start(30);
        QTRY_VERIFY(verify->isEnabled() && !verify->isHidden());
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QVERIFY(lastParameterRead != expired);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, expired);
        QVERIFY(ExposureRecovery::hasPending());
        QVERIFY(!expose->isEnabled());
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 501}}, lastParameterRead);
        QVERIFY(window.findChild<QPushButton *>("syncParameters")->isEnabled());
        QVERIFY(ExposureRecovery::hasPending());
        QVERIFY(!expose->isEnabled());
        QCOMPARE(writes, before);
    }

    void resyncFailureKeepsRecovery()
    {
        MainWindow window;
        choose(window, "None");
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        auto *settings = window.findChild<QPushButton *>("systemSetting");
        auto *controller = window.findChild<MyController *>();
        expose->click();
        emit controller->modbusStateChanged(Disconnected);
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        emit controller->readDataFinished({{5, 60}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(!settings->isEnabled() && !expose->isEnabled());
        delayParameters = true;
        window.findChild<QPushButton *>("syncParameters")->click();
        emit controller->writeDataFinished(6, false, parameterIds[6]);
        QVERIFY(!verify->isHidden() && verify->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
        QVERIFY(!settings->isEnabled() && !expose->isEnabled());
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(settings->isEnabled() && expose->isEnabled());
        QVERIFY(!QFile::exists("data/.exposure-pending"));
    }

    void pendingRecordCompatibility()
    {
        SystemSettingCfg cfg;
        cfg.hvCtrlIntfName = "NIC";
        cfg.mb_tcp_ip_addr = "127.0.0.1";
        cfg.mb_tcp_port = 502;
        cfg.serverAddress = 1;
        QVERIFY(ExposureRecovery::matches(cfg));
        QVERIFY(ExposureRecovery::clearPending(cfg));
        QVERIFY(ExposureRecovery::markPending(cfg));
        QFile file("data/.exposure-pending");
        QVERIFY(file.open(QIODevice::ReadOnly));
        // 独立计算的历史摘要，输入 NIC/127.0.0.1/502/1，无换行。
        QCOMPARE(file.readAll(), QByteArray("9bcee487b62b65b79849d012ed30a05ff43182bb0643bb3b5a079f85c387aced"));
        file.close();
        auto other = cfg;
        other.mb_tcp_port++;
        QVERIFY(!ExposureRecovery::markPending(other));
        QVERIFY(!ExposureRecovery::clearPending(other));
        other = cfg;
        other.mb_tcp_ip_addr = "127.0.0.2";
        QVERIFY(!ExposureRecovery::matches(other));
        QVERIFY(ExposureRecovery::clearPending(cfg));

        cfg.hvCtrlIntfName = "ttyUSB0";
        QVERIFY(ExposureRecovery::markPending(cfg));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("778513da221e11140be51a404df33a58e93248efdabc837ddaf806a9b23cdc1f"));
        file.close();
        cfg.mb_tcp_port++;
        QVERIFY(ExposureRecovery::matches(cfg));
        cfg.serverAddress++;
        QVERIFY(!ExposureRecovery::clearPending(cfg));
        cfg.serverAddress--;
        cfg.hvCtrlIntfName = "/dev/ttyUSB0";
        QVERIFY(!ExposureRecovery::matches(cfg));
        cfg.hvCtrlIntfName = "ttyUSB0";
        QVERIFY(file.open(QIODevice::Append));
        QCOMPARE(file.write("\n"), qint64(1));
        file.close();
        QVERIFY(!ExposureRecovery::matches(cfg));
        QVERIFY(!ExposureRecovery::clearPending(cfg));
        QVERIFY(ExposureRecovery::hasPending());
    }

    void cannotMarkPending()
    {
        MainWindow window;
        choose(window, "None");
        const QString path = "data/.exposure-pending";
        QVERIFY(QDir().mkdir(path));
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        QVERIFY(QDir().rmdir(path));
        QCOMPARE(requests, 0);
        QVERIFY(!expose->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("verifyIdle")->isHidden());
    }

    void detectorFaultDuringParameterSync()
    {
        MainWindow window;
        connectDetector(window);
        delayParameters = true;
        disconnectOk = false;
        auto *options = window.findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(2));
        auto *fpd = window.findChild<CPZM_Fpd *>();
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKDOWN);
        QCoreApplication::processEvents();
        auto *controller = window.findChild<MyController *>();
        for (int address : parameterIds.keys())
            emit controller->writeDataFinished(address, true, parameterIds[address]);
        QVERIFY(window.statusBar()->currentMessage().contains("断开失败"));
        QVERIFY(!window.findChild<QTimer *>("parameterDeadline")->isActive());
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QVERIFY(!options->isEnabled());
    }

    void frameBeforeIdleAndDuplicate()
    {
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        deliverFrame(window);
        QVERIFY(!expose->isEnabled());
        replyStatus(window, 1);
        replyStatus(window, 0);
        QVERIFY(expose->isEnabled());
        // 在下一次操作前已经排队的帧，不能在下一次操作中放行。
        auto *queued = new char[128]();
        emit window.findChild<CPZM_Fpd *>()->pzm_fpd_img_received_sig(queued, 8, 8, 16);
        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        QCoreApplication::processEvents();
        QVERIFY(!expose->isEnabled());
        deliverFrame(window, 0); // 与上一帧隔离保存的内容相同
        QVERIFY(!expose->isEnabled());
        deliverFrame(window);
        QVERIFY(!expose->isEnabled());
        deliverFrame(window, 101);
        QVERIFY(expose->isEnabled());
    }

    void frameHistoryAndPreview()
    {
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *number = window.findChild<QLineEdit *>("ImageNum");
        auto *preview = window.findChild<ImageLabel *>("preview");
        QSignalSpy loaded(preview, &ImageLabel::imageLoaded);

        // 等待操作前收到的帧也进入摘要历史，不能因此产生预览。
        for (int value = 1; value <= 8; ++value)
            deliverFrame(window, char(value));
        QCOMPARE(loaded.count(), 0);
        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        deliverFrame(window, 1);
        QVERIFY(!expose->isEnabled());
        QVERIFY(number->text().isEmpty());
        QCOMPARE(loaded.count(), 0);

        // 重复的 1 不刷新顺序。第九个不同摘要挤出 1，保留 2。
        deliverFrame(window, 9);
        QVERIFY(expose->isEnabled());
        QCOMPARE(loaded.count(), 1);
        const auto firstId = number->text();
        QVERIFY(!firstId.isEmpty());
        deliverFrame(window, 9);
        QCOMPARE(number->text(), firstId);
        QCOMPARE(loaded.count(), 1);

        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        deliverFrame(window, 2);
        QVERIFY(!expose->isEnabled());
        QCOMPARE(loaded.count(), 1);
        deliverFrame(window, 1);
        QVERIFY(expose->isEnabled());
        QCOMPARE(loaded.count(), 2);
        QVERIFY(!number->text().isEmpty() && number->text() != firstId);
    }

    void previewPixels()
    {
        ImageLabel label;
        QSignalSpy window(&label, &ImageLabel::wwwlChanged);
        QSignalSpy info(&label, &ImageLabel::imgInfoDisplay);
        QImage image(3, 2, QImage::Format_Grayscale16);
        const quint16 pixels[] = {100, 101, 102, 103, 104, 105};
        for (int y = 0; y < 2; ++y)
        {
            auto *row = reinterpret_cast<quint16 *>(image.scanLine(y));
            std::copy_n(pixels + 3*y, 3, row);
            row[3] = 65535; // 行尾填充不得参与极值计算。
        }
        label.loadImage(image, "odd");
        QCOMPARE(info.last().first().toString(), QString("w:3,h:2\nmin:100,max:105"));
        QCOMPARE(window.last(), QVariantList({5, 102}));
        for (bool invert : {false, true, true, false})
        {
            label.antiColorImage(invert);
            QVERIFY(label.saveImage("preview.tif"));
            QImage preview("preview.tif");
            QCOMPARE(preview.format(), QImage::Format_Grayscale16);
            for (int i = 0; i < 6; ++i)
            {
                auto *row = reinterpret_cast<const quint16 *>(preview.constScanLine(i / 3));
                QCOMPARE(row[i % 3], quint16((invert ? 5-i : i)*13107));
            }
        }
        label.operateImage(Enm_WWWL_Operat);
        QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(10, 10));
        QMouseEvent drag(QEvent::MouseMove, QPointF(13, 11), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&label, &drag);
        QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(13, 11));
        QCOMPARE(window.last(), QVariantList({35, 112}));
        QVERIFY(label.saveImage("preview.tif"));
        const QImage adjusted("preview.tif");
        QCOMPARE(adjusted.pixelColor(2, 1).rgba64().red(), quint16(10 * 65535 / 35));

        label.setBrightImage(0.5f);
        QVERIFY(label.saveImage("preview.tif"));
        const QImage bright("preview.tif");
        QCOMPARE(bright.pixelColor(2, 1).rgba64().red(), quint16(105 + 32767));
        QCOMPARE(image.pixelColor(2, 1).rgba64().red(), quint16(105));

        QImage flat(7, 5, QImage::Format_Grayscale8);
        flat.fill(83);
        label.loadImage(flat, "flat");
        QCOMPARE(window.last(), QVariantList({65535, 32767}));
        QVERIFY(label.saveImage("preview.tif"));
        const QImage uniform("preview.tif");
        QCOMPARE(uniform.pixelColor(6, 4).rgba64().red(), quint16(83 * 257));
    }

    void previewGeometry()
    {
        ImageLabel label;
        label.resize(300, 300);
        QImage image(3, 2, QImage::Format_Grayscale16);
        image.fill(0);
        reinterpret_cast<quint16 *>(image.scanLine(1))[2] = 65535;
        label.loadImage(image, "geometry");
        QSignalSpy value(&label, &ImageLabel::pxInfoUpdate);
        auto verify = [&](QPoint point) {
            const auto rendered = label.grab().toImage();
            QCOMPARE(rendered.pixelColor(point * label.devicePixelRatioF()), QColor(Qt::white));
            QMouseEvent move(QEvent::MouseMove, point, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&label, &move);
            QCOMPARE(value.last().first().toString(), QString("x=2,y=1\nvalue:65535"));
        };
        verify({250, 200});
        label.rotateImage();
        verify({100, 250});
        for (int i = 0; i < 20; ++i)
            label.OnZoomOutImage();
        verify({125, 200});
        for (int i = 0; i < 20; ++i)
            label.OnZoomInImage();
        verify({100, 250});
        for (int i = 0; i < 3; ++i)
            label.rotateImage();
        verify({250, 200});
    }

    void previewLifetime()
    {
        int released = 0;
        quint16 pixels[64] = {};
        ImageLabel label;
        for (int i = 0; i < 64; ++i)
        {
            QImage frame(reinterpret_cast<uchar *>(pixels), 8, 8, QImage::Format_Grayscale16,
                         [](void *counter) { ++*static_cast<int *>(counter); }, &released);
            label.loadImage(frame);
            QCOMPARE(released, i);
        }
        label.loadImage({}, {}, true);
        QCOMPARE(released, 64);
    }

    void frameReceiverSnapshots()
    {
        QObject target;
        QList<FrameTag> tags;
        QThread *deliveryThread = nullptr;
        {
            FrameReceiver receiver(target, [&](const FrameTag &tag, const ImageFrame &frame) {
                deliveryThread = QThread::currentThread();
                QVERIFY(!frame.isNull());
                tags.append(tag);
            }, "PZM", ".aof");
            receiver.beginConnection(3);
            receiver.beginCapture(17, "first");
            const std::shared_ptr<char> pixels(new char[4](), std::default_delete<char[]>());
            std::thread worker([&] { receiver.post(pixels, 2, 2, 8); });
            worker.join();
            receiver.beginConnection(4);
            receiver.post(pixels, 2, 2, 8);
            receiver.beginCapture(18, "second");
            receiver.detach();
            receiver.post(pixels, 2, 2, 8);
            QVERIFY(tags.isEmpty());
        }
        // 接收器已销毁，队列仍应按收到帧时的快照投递到目标线程。
        QCoreApplication::sendPostedEvents(&target, QEvent::MetaCall);
        QCOMPARE(deliveryThread, target.thread());
        QCOMPARE(tags.size(), 2);
        QCOMPARE(tags.first().attempt, quint64(3));
        QCOMPARE(tags.first().capture, quint64(17));
        QCOMPARE(tags.first().parameters, QString("first"));
        QCOMPARE(tags.last().attempt, quint64(4));
        QCOMPARE(tags.last().capture, quint64(0));
        QVERIFY(tags.last().parameters.isEmpty());
        QCOMPARE(tags.last().manufacturer, QString("PZM"));
        QCOMPARE(tags.last().extension, QString(".aof"));
    }

    void frameReceiverTargetDestroyed()
    {
        int deliveries = 0;
        std::unique_ptr<QObject> target(new QObject);
        FrameReceiver receiver(*target, [&](const FrameTag &, const ImageFrame &) {
            ++deliveries;
        }, "PZM", ".aof");
        std::shared_ptr<char> pixels(new char[4](), std::default_delete<char[]>());
        const std::weak_ptr<char> queued = pixels;
        receiver.post(pixels, 2, 2, 8);
        pixels.reset();
        receiver.detach();
        QVERIFY(!queued.expired());
        target.reset();
        QVERIFY(queued.expired());

        // 已分离的接收器仍可能收到在途 SDK 回调，不能再访问已销毁的目标。
        pixels.reset(new char[4](), std::default_delete<char[]>());
        const std::weak_ptr<char> late = pixels;
        std::thread worker([&] { receiver.post(pixels, 2, 2, 8); });
        worker.join();
        pixels.reset();
        QVERIFY(late.expired());
        QCOMPARE(deliveries, 0);
    }

    void invalidImageFrame()
    {
        const std::shared_ptr<char> data(new char[2](), std::default_delete<char[]>());
        QVERIFY(ImageFrame({}, 1, 1, 8).isNull());
        QVERIFY(ImageFrame(data, 0, 1, 8).isNull());
        QVERIFY(ImageFrame(data, 1, -1, 8).isNull());
        QVERIFY(ImageFrame(data, 1, 1, 14).isNull());
        const ImageFrame oversized(data, std::numeric_limits<int>::max(), 1, 16);
        QVERIFY(oversized.isNull());
        const FrameStorage files(oversized, true, "test", "PZM", ".aof");
        QVERIFY(!files.save(files.directory()));
    }

    void originalFrameLifetime()
    {
        const QByteArray expected = QByteArray::fromHex("0102030405060708090a0b0c");
        std::shared_ptr<char> data(new char[expected.size()], std::default_delete<char[]>());
        std::copy(expected.cbegin(), expected.cend(), data.get());
        const std::weak_ptr<char> owner = data;
        QImage preview;
        {
            ImageFrame frame(data, 3, 2, 16);
            QVERIFY(!frame.isNull());
            preview = frame.preview();
            QVERIFY(!preview.isNull());
            preview.fill(0);
            const FrameStorage files(frame, true, "test", "PZM", ".aof");
            data.reset();
            frame = ImageFrame({}, 0, 0, 0);
            QVERIFY(!owner.expired());
            QVERIFY(files.save(files.directory()));
            QFile raw(files.directory() + "/aof/" + files.imageId() + "_test_PZM.aof");
            QVERIFY(raw.open(QIODevice::ReadOnly));
            QCOMPARE(raw.readAll(), expected);
        }
        QVERIFY(owner.expired());
        QCOMPARE(preview.size(), QSize(3, 2));
    }

    void packedFrame_data()
    {
        QTest::addColumn<int>("bits");
        QTest::addColumn<QString>("model");
        for (const auto &model : QStringList{"PZM4343Z", "PZM3543Z"})
            for (int bits : {8, 16})
                QTest::newRow(qPrintable(model + "-" + QString::number(bits))) << bits << model;
    }

    void packedFrame()
    {
        QFETCH(int, bits);
        QFETCH(QString, model);
        MainWindow window;
        connectDetector(window, model);
        auto *preview = window.findChild<ImageLabel *>("preview");
        QSignalSpy loaded(preview, &ImageLabel::imageLoaded);
        const QDir raw("captures/offline/aof");
        const auto before = raw.entryList(QDir::Files);
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        const int width = 7, height = 8;
        QByteArray expected(width * height * (bits / 8), 0);
        for (int i = 0; i < expected.size(); ++i)
            expected[i] = char(i + 1);
        auto *pixels = new char[expected.size()];
        std::copy(expected.cbegin(), expected.cend(), pixels);
        auto *fpd = window.findChild<CPZM_Fpd *>();
        std::thread worker([=] {
            emit fpd->pzm_fpd_img_received_sig(pixels, width, height, bits);
        });
        worker.join();
        QVERIFY(!expose->isEnabled());
        QTRY_VERIFY(expose->isEnabled());
        QCOMPARE(loaded.count(), 1);
        QVERIFY(preview->saveImage("rendered.tif"));
        const QImage rendered("rendered.tif");
        QCOMPARE(rendered.size(), QSize(width, height));
        QCOMPARE(rendered.depth(), 16);
        // 预览默认反色。递增梯度的首尾应映射至白和黑。
        QCOMPARE(rendered.pixelColor(0, 0).rgba64().red(), quint16(65535));
        QCOMPARE(rendered.pixelColor(width-1, height-1).rgba64().red(), quint16(0));
        auto saved = raw.entryList(QDir::Files);
        for (const auto &file : before)
            saved.removeAll(file);
        QCOMPARE(saved.size(), 1);
        QFile aof(raw.filePath(saved.first()));
        QVERIFY(aof.open(QIODevice::ReadOnly));
        QCOMPARE(aof.readAll(), expected);
        const QImage tiff("captures/offline/" + QFileInfo(aof).completeBaseName() + ".tif");
        QCOMPARE(tiff.size(), QSize(width, height));
        QCOMPARE(tiff.depth(), bits);
        for (int y = 0; y < height; ++y)
        {
            const int stride = width * (bits / 8);
            QCOMPARE(QByteArray(reinterpret_cast<const char *>(tiff.constScanLine(y)), stride),
                     expected.mid(y * stride, stride));
        }
    }

    void currentFrameStorageFailure_data()
    {
        QTest::addColumn<bool>("raw");
        QTest::addColumn<bool>("tiff");
        QTest::addColumn<bool>("frameFirst");
        QTest::newRow("both-failed-frame-first") << false << false << true;
        QTest::newRow("raw-failed") << false << true << false;
        QTest::newRow("tiff-failed") << true << false << false;
    }

    void currentFrameStorageFailure()
    {
        QFETCH(bool, raw);
        QFETCH(bool, tiff);
        QFETCH(bool, frameFirst);
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *actions = window.findChild<QWidget *>("unsavedFrameActions");
        auto *retry = window.findChild<QPushButton *>("retryFrameSave");
        QVERIFY(actions && retry && actions->isHidden());
        expose->click();
        if (!frameFirst)
        {
            replyStatus(window, 1);
            replyStatus(window, 0);
        }
        allowRaw = raw;
        allowTiff = tiff;
        QByteArray expected(64, 0);
        for (int i = 0; i < expected.size(); ++i)
            expected[i] = char(i + 1);
        auto *pixels = new char[expected.size()];
        std::copy(expected.cbegin(), expected.cend(), pixels);
        emit window.findChild<CPZM_Fpd *>()->pzm_fpd_img_received_sig(pixels, 8, 8, 8);
        QTRY_VERIFY(!actions->isHidden());
        if (frameFirst)
        {
            replyStatus(window, 1);
            replyStatus(window, 0);
        }
        const auto id = window.findChild<QLineEdit *>("ImageNum")->text();
        QVERIFY(!id.isEmpty());
        const QDir dir("captures/offline");
        const QDir rawDir(dir.filePath("aof"));
        QCOMPARE(rawDir.entryList({id + "*.aof"}).size(), int(raw));
        QCOMPARE(dir.entryList({id + "*.tif"}).size(), int(tiff));
        retry->click();
        QVERIFY(!actions->isHidden());
        QVERIFY(QFile::exists("data/.exposure-pending"));
        QVERIFY(!window.close());
        QVERIFY(!expose->isEnabled());
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QVERIFY(QMetaObject::invokeMethod(&window, "on_exposure_clicked"));
        QVERIFY(QMetaObject::invokeMethod(&window, "onTextMessageReceived",
                                         Q_ARG(QString, QString("{\"exposure\":1}"))));
        QCOMPARE(requests, 1);
        QVERIFY(!window.findChild<QComboBox *>("exposureSelCombox")->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("range")->isEnabled());
        QVERIFY(window.findChild<QPushButton *>("connect")->isEnabled());
        const int before = writes;
        QTest::keyClick(&window, Qt::Key_Pause);
        QVERIFY(QMetaObject::invokeMethod(&window, "on_range_clicked"));
        QCOMPARE(writes, before);
        // 迟到帧不得替换保留的原始像素和参数快照。
        deliverFrame(window, 99);
        allowRaw = allowTiff = true;
        retry->click();
        QVERIFY(actions->isHidden());
        QVERIFY(expose->isEnabled());
        QVERIFY(!QFile::exists("data/.exposure-pending"));
        const auto files = rawDir.entryList({id + "*.aof"});
        QCOMPARE(files.size(), 1);
        QVERIFY(files.first().contains("70kV-3000uA-0.5s"));
        QFile aof(rawDir.filePath(files.first()));
        QVERIFY(aof.open(QIODevice::ReadOnly));
        QCOMPARE(aof.readAll(), expected);
        const QImage saved(dir.filePath(QFileInfo(aof).completeBaseName() + ".tif"));
        QCOMPARE(saved.size(), QSize(8, 8));
        QCOMPARE(saved.depth(), 8);
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(saved.constBits()), 64), expected);
    }

    void saveElsewhereBeforeIdle()
    {
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        captureDirectoryOk = false;
        deliverFrame(window);
        captureDirectoryOk = true;
        const QString directory = QDir::current().absoluteFilePath("captures/offline/recovered");
        QVERIFY(QDir().mkpath(directory));
        QTimer::singleShot(0, &window, [directory] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(1000, dialog, &QDialog::reject);
            dialog->selectFile(directory);
            static_cast<QDialog *>(dialog)->accept();
        });
        window.findChild<QPushButton *>("saveFrameAs")->click();
        QVERIFY(window.findChild<QWidget *>("unsavedFrameActions")->isHidden());
        QCOMPARE(QDir(directory).entryList({"*.tif"}).size(), 1);
        QDir raw(directory + "/aof");
        const auto files = raw.entryList({"*.aof"});
        QCOMPARE(files.size(), 1);
        QFile file(raw.filePath(files.first()));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray expected(128, 0);
        expected[0] = 100;
        QCOMPARE(file.readAll(), expected);
        QVERIFY(!expose->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
        replyStatus(window, 1);
        replyStatus(window, 0);
        QVERIFY(expose->isEnabled());
        QVERIFY(!QFile::exists("data/.exposure-pending"));
    }

    void discardDuringFault_data()
    {
        QTest::addColumn<bool>("idle");
        QTest::newRow("before-idle") << false;
        QTest::newRow("after-idle") << true;
    }

    void discardDuringFault()
    {
        QFETCH(bool, idle);
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *discard = window.findChild<QPushButton *>("discardFrame");
        expose->click();
        captureDirectoryOk = false;
        deliverFrame(window);
        if (idle)
        {
            replyStatus(window, 1);
            replyStatus(window, 0);
        }
        emit window.findChild<MyController *>()->modbusStateChanged(Disconnected);
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        QVERIFY(verify->isHidden());
        const auto fault = window.statusBar()->currentMessage();
        window.findChild<QPushButton *>("retryFrameSave")->click();
        QCOMPARE(window.statusBar()->currentMessage(), fault);
        for (auto answer : {QMessageBox::Cancel, QMessageBox::Yes})
        {
            QTimer::singleShot(0, &window, [answer] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->button(answer)->click();
            });
            discard->click();
            QCOMPARE(verify->isHidden(), answer == QMessageBox::Cancel);
            QVERIFY(!expose->isEnabled());
            QVERIFY(QFile::exists("data/.exposure-pending"));
        }
    }

    void previewCleared()
    {
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *save = window.findChild<QPushButton *>("saveImage");
        auto *preview = window.findChild<ImageLabel *>("preview");
        auto *number = window.findChild<QLineEdit *>("ImageNum");
        QSignalSpy loaded(preview, &ImageLabel::imageLoaded);
        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        deliverFrame(window);
        QVERIFY(save->isEnabled() && !number->text().isEmpty());
        QCOMPARE(loaded.count(), 1);
        expose->click();
        QCOMPARE(loaded.count(), 1);
        QVERIFY(!save->isEnabled() && number->text().isEmpty());
        QVERIFY(!preview->saveImage("empty.tif"));
        QVERIFY(!QFile::exists("empty.tif"));
        QVERIFY(QMetaObject::invokeMethod(&window, "on_saveImage_clicked"));
        emit window.findChild<MyController *>()->modbusStateChanged(Disconnected);
        QVERIFY(!save->isEnabled());
    }

    void lateFrameStorageFailure()
    {
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        emit window.findChild<MyController *>()->modbusStateChanged(Disconnected);
        const auto fault = window.statusBar()->currentMessage();
        QVERIFY(!fault.isEmpty());
        captureDirectoryOk = false;
        deliverFrame(window);
        const auto message = window.statusBar()->currentMessage();
        QVERIFY(message.startsWith(fault));
        QVERIFY(message.contains("保存不完整"));
        QVERIFY(!expose->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
    }

    void lateFrame_data()
    {
        QTest::addColumn<bool>("timeout");
        QTest::newRow("controller-lost") << false;
        QTest::newRow("image-timeout") << true;
    }

    void lateFrame()
    {
        QFETCH(bool, timeout);
        MainWindow window;
        connectDetector(window);
        auto *expose = window.findChild<QPushButton *>("exposure");
        window.findChild<QTimer *>("exposureDeadline")->setInterval(100);
        expose->click();
        if (timeout)
        {
            replyStatus(window, 1);
            replyStatus(window, 0);
            QTRY_VERIFY(!window.findChild<QTimer *>("exposureDeadline")->isActive());
        }
        else
            emit window.findChild<MyController *>()->modbusStateChanged(Disconnected);
        const auto message = window.statusBar()->currentMessage();
        const QDir raw("captures/offline/unconfirmed/aof");
        const auto before = raw.entryList(QDir::Files);
        deliverFrame(window);
        auto saved = raw.entryList(QDir::Files);
        for (const auto &file : before)
            saved.removeAll(file);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(QFileInfo(raw.filePath(saved.first())).size(), qint64(128));
        const QImage tiff("captures/offline/unconfirmed/" + QFileInfo(saved.first()).completeBaseName() + ".tif");
        QCOMPARE(tiff.size(), QSize(8, 8));
        QVERIFY(!expose->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
        QCOMPARE(window.statusBar()->currentMessage(), message);
    }

    void acquisitionFailure()
    {
        MainWindow window;
        connectDetector(window);
        rejectAed = true;
        window.findChild<QPushButton *>("exposure")->click();
        QCOMPARE(acquisitions, 1);
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QVERIFY(window.findChild<QPushButton *>("verifyIdle")->isHidden());
        QVERIFY(window.findChild<QPushButton *>("connect")->isEnabled());
    }

    void missingReplyTimesOut()
    {
        MainWindow window;
        choose(window, "None");
        delayReply = true;
        window.findChild<QTimer *>("exposureDeadline")->setInterval(100);
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        QVERIFY(QMetaObject::invokeMethod(&window, "onReadExposureStatusTimerOutTime"));
        const auto expired = lastPoll;
        QTRY_VERIFY(!window.findChild<QPushButton *>("verifyIdle")->isHidden());
        auto *controller = window.findChild<MyController *>();
        emit controller->writeDataFinished(13, true, lastWrite);
        emit controller->readDataFinished({{11, 0}}, expired);
        QVERIFY(!expose->isEnabled());
        QCOMPARE(requests, 1);
        QCOMPARE(polls, 1);
    }

    void busyAndVerifyTimeout()
    {
        MainWindow window;
        choose(window, "None");
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *controller = window.findChild<MyController *>();
        window.findChild<QTimer *>("exposureDeadline")->setInterval(100);
        expose->click();
        replyStatus(window, 1);
        QTRY_VERIFY(!verify->isHidden());
        verify->click();
        const auto expired = lastPoll;
        QTRY_VERIFY(!verify->isHidden());
        emit controller->readDataFinished({{11, 0}}, expired);
        QVERIFY(!expose->isEnabled());
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        emit controller->readDataFinished({{5, 60}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(!expose->isEnabled());
        QCOMPARE(writes, 4);
        QVERIFY(QFile::exists("data/.exposure-pending"));
        delayParameters = true;
        window.findChild<QPushButton *>("syncParameters")->click();
        QCOMPARE(writes, 7);
        emit controller->writeDataFinished(6, true, parameterIds[6]);
        emit controller->writeDataFinished(5, true, parameterIds[5]);
        QVERIFY(QFile::exists("data/.exposure-pending"));
        emit controller->writeDataFinished(7, true, parameterIds[7]);
        QVERIFY(!QFile::exists("data/.exposure-pending"));
        QVERIFY(expose->isEnabled());
    }

    void delayedControllerConnection()
    {
        MainWindow window;
        delayConnection = true;
        choose(window, "PZM4343Z");
        auto *link = window.findChild<QPushButton *>("connect");
        QVERIFY(!link->isEnabled());
        QCOMPARE(writes, 0);
        emit window.findChild<MyController *>()->modbusStateChanged(Connected);
        QCOMPARE(writes, 3);
        QVERIFY(link->isEnabled());
    }

    void delayedControllerDisconnect()
    {
        MainWindow window;
        choose(window, "PZM4343Z");
        delayDisconnect = true;
        choose(window, "None");
        auto *expose = window.findChild<QPushButton *>("exposure");
        QVERIFY(!expose->isEnabled());
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QCOMPARE(requests, 0);
        QCOMPARE(connections, 1);
        QCOMPARE(writes, 3);
        emit window.findChild<MyController *>()->modbusStateChanged(Disconnected);
        QCOMPARE(connections, 2);
        QCOMPARE(writes, 6);
        QVERIFY(expose->isEnabled());
    }

    void switchAndExpose()
    {
        MainWindow window;
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *link = window.findChild<QPushButton *>("connect");
        auto *settings = window.findChild<QPushButton *>("systemSetting");
        QVERIFY(expose && link && settings);
        QCOMPARE(connections, 0);
        QVERIFY(!link->isEnabled() && !expose->isEnabled());
        choose(window, "PZM4343Z");
        QPointer<CPZM_Fpd> old = window.findChild<CPZM_Fpd *>();
        QVERIFY(old);
        choose(window, "PZM3543Z");
        QVERIFY(!old);
        auto *fpd = window.findChild<CPZM_Fpd *>();
        QVERIFY(fpd);
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QVERIFY(QMetaObject::invokeMethod(&window, "on_exposure_clicked"));
        QVERIFY(QMetaObject::invokeMethod(&window, "onTextMessageReceived",
                                          Q_ARG(QString, QString("{\"exposure\":1}"))));
        QCOMPARE(requests, 0);
        link->click();
        QVERIFY(!settings->isEnabled() && !expose->isEnabled());
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QTRY_VERIFY(expose->isEnabled());
        expose->click();
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QCOMPARE(requests, 1);
        QCOMPARE(acquisitions, 1);
        auto *controller = window.findChild<MyController *>();
        replyStatus(window, 1);
        replyStatus(window, 0);
        QVERIFY(!expose->isEnabled());
        deliverFrame(window);
        QVERIFY(expose->isEnabled());
        emit controller->modbusStateChanged(Disconnected);
        emit controller->readDataFinished({{11, 1}}, lastPoll);
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QVERIFY(!expose->isEnabled());
    }
    void delayedReplyAfterDisconnect()
    {
        MainWindow window;
        choose(window, "PZM3543Z");
        window.findChild<QPushButton *>("connect")->click();
        auto *fpd = window.findChild<CPZM_Fpd *>();
        QVERIFY(fpd);
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        auto *expose = window.findChild<QPushButton *>("exposure");
        QTRY_VERIFY(expose->isEnabled());
        delayReply = true;
        expose->click();
        auto *controller = window.findChild<MyController *>();
        emit controller->modbusStateChanged(Disconnected);
        emit controller->writeDataFinished(13, true, lastWrite);
        QCOMPARE(requests, 1);
        QCOMPARE(acquisitions, 0);
        QVERIFY(!expose->isEnabled());
    }

    void idleOnlyTimesOutThenVerifies()
    {
        MainWindow window;
        choose(window, "None");
        auto *controller = window.findChild<MyController *>();
        auto *expose = window.findChild<QPushButton *>("exposure");
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        auto *deadline = window.findChild<QTimer *>("exposureDeadline");
        QVERIFY(deadline && verify);
        deadline->setInterval(100);
        expose->click();
        for (int i = 0; i < 10; ++i)
            replyStatus(window, 0);
        QVERIFY(!expose->isEnabled());
        QTRY_VERIFY(!verify->isHidden());
        const int before = polls;
        QTest::qWait(250);
        QCOMPARE(polls, before);
        QVERIFY(!expose->isEnabled());
        verify->click();
        emit controller->readDataFinished({{11, 1}}, lastPoll);
        QVERIFY(!expose->isEnabled());
        verify->click();
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QVERIFY(!expose->isEnabled());
        QVERIFY(lastParameterRead);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(expose->isEnabled());
        QVERIFY(window.findChild<QPushButton *>("systemSetting")->isEnabled());
    }

    void oldRepliesAfterReconnect()
    {
        MainWindow window;
        connectDetector(window);
        auto *controller = window.findChild<MyController *>();
        auto *expose = window.findChild<QPushButton *>("exposure");
        delayReply = true;
        expose->click();
        const auto first = lastWrite;
        QVERIFY(QMetaObject::invokeMethod(&window, "onReadExposureStatusTimerOutTime"));
        const auto oldRead = lastPoll;
        QVERIFY(QMetaObject::invokeMethod(&window, "onReadExposureStatusTimerOutTime"));
        QCOMPARE(polls, 1);
        const int before = writes;
        emit controller->modbusStateChanged(Disconnected);
        window.findChild<QPushButton *>("verifyIdle")->click();
        QVERIFY(lastPoll != oldRead);
        emit controller->readDataFinished({{11, 0}}, oldRead);
        QVERIFY(!expose->isEnabled());
        emit controller->readDataFinished({{11, 0}}, lastPoll);
        QVERIFY(!expose->isEnabled());
        QVERIFY(lastParameterRead);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(expose->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(window.findChild<QTimer *>("drMetersTimer"), "timeout"));
        QVERIFY(lastTimeRead);
        emit controller->readDataFinished({{7, 700}}, lastTimeRead);
        QCOMPARE(SettingCfg::getInstance().getSystemSettingCfg().exposureTimeIndex, 4);
        QCOMPARE(writes, before);
        expose->click();
        QVERIFY(lastWrite != first);
        emit controller->writeDataFinished(13, true, first);
        QCOMPARE(acquisitions, 0);
        emit controller->writeDataFinished(13, true, lastWrite);
        emit controller->writeDataFinished(13, true, lastWrite);
        QCOMPARE(acquisitions, 1);
    }

    void coordinatorDevicePermissions()
    {
        using Detector = ExposureCoordinator::Detector;
        ExposureCoordinator operation;
        ExposureCoordinator::Conditions c;
        c.configValid = true;
        c.controller = Connected;
        c.confirmed = true;
        QVERIFY(!operation.permissions(c).expose);
        c.model = Detector::None;
        c.modelMatches = true;
        QVERIFY(operation.permissions(c).expose);
        c.detector = Connected;
        QVERIFY(!operation.permissions(c).expose);
        c.model = Detector::Pzm;
        QVERIFY(!operation.permissions(c).expose);
        c.pzmReady = true;
        QVERIFY(operation.permissions(c).expose);
        c.settingsBusy = true;
        QVERIFY(!operation.permissions(c).expose);
        c.settingsBusy = false;
        c.modelMatches = false;
        QVERIFY(!operation.permissions(c).writeParameters);
        QVERIFY(!operation.permissions(c).expose);
        c.modelMatches = true;
        QVERIFY(operation.begin(1));
        const auto busy = operation.permissions(c);
        QVERIFY(busy.devicesReady);
        QVERIFY(!busy.expose && !busy.editParameters && !busy.toggleDetector);
        c.detector = Disconnecting;
        QVERIFY(!operation.permissions(c).devicesReady);
    }

    void coordinatorRecoveryPermissions()
    {
        ExposureCoordinator operation;
        ExposureCoordinator::Conditions c;
        c.controller = Connected;
        c.detector = Connected;
        c.model = ExposureCoordinator::Detector::Pzm;
        c.configValid = c.modelMatches = c.pzmReady = c.confirmed = true;
        c.pendingRecord = c.unsavedFrame = true;
        const auto blocked = operation.permissions(c);
        QVERIFY(!blocked.expose && !blocked.editParameters && !blocked.writeParameters);
        QVERIFY(blocked.toggleDetector);
        operation.markUncertain();
        c.controller = Disconnected;
        QVERIFY(!operation.permissions(c).showVerification);
        c.unsavedFrame = false;
        c.resetRequired = true;
        QVERIFY(operation.permissions(c).toggleDetector);
        QVERIFY(!operation.permissions(c).verify);
        c.resetRequired = false;
        c.detector = Disconnected;
        QVERIFY(operation.permissions(c).verify);
        operation.reset();
        c.controller = Connected;
        c.confirmed = false;
        const auto mismatch = operation.permissions(c);
        QVERIFY(mismatch.writeParameters && !mismatch.changeSettings && !mismatch.toggleDetector);
        c.syncing = true;
        QVERIFY(!operation.permissions(c).writeParameters);
        c.syncing = false;
        c.pendingRecord = false;
        QVERIFY(operation.permissions(c).changeSettings);
        QVERIFY(operation.permissions(c).toggleDetector);
    }

    void coordinatorStatusRequests()
    {
        ExposureCoordinator operation;
        QVERIFY(!operation.beginStatusRead(1));
        operation.checkIdle();
        QVERIFY(!operation.beginStatusRead(0));
        QVERIFY(operation.beginStatusRead(1));
        QVERIFY(!operation.beginStatusRead(2));
        QVERIFY(!operation.takeStatusReply(0));
        QVERIFY(!operation.takeStatusReply(2));
        QVERIFY(!operation.canReadStatus());
        operation.initialCheckFailed();
        QVERIFY(!operation.takeStatusReply(1));
        QVERIFY(!operation.canReadStatus());

        operation.reset();
        QVERIFY(operation.begin(2));
        QVERIFY(operation.beginStatusRead(3));
        QVERIFY(!operation.takeStatusReply(1));
        QVERIFY(operation.takeStatusReply(3));
        QVERIFY(!operation.takeStatusReply(3));
        QCOMPARE(operation.observeStatus(1), ExposureCoordinator::Status::Busy);
        QVERIFY(operation.beginStatusRead(4));
        operation.markUncertain();
        QVERIFY(!operation.takeStatusReply(4));
        QVERIFY(!operation.canReadStatus());
        operation.verify();
        QVERIFY(!operation.beginStatusRead(5));
        operation.reset();
        operation.checkIdle();
        QVERIFY(operation.beginStatusRead(6));
        QVERIFY(!operation.takeStatusReply(4));
        QVERIFY(operation.takeStatusReply(6));
    }

    void invalidOperationStatus()
    {
        MainWindow window;
        choose(window, "None");
        auto *controller = window.findChild<MyController *>();
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        QVERIFY(QMetaObject::invokeMethod(&window, "onReadExposureStatusTimerOutTime"));
        const auto readId = lastPoll;
        QVERIFY(readId);
        emit controller->readDataFinished({{11, 0}, {12, 0}}, readId);
        QVERIFY(!expose->isEnabled());
        QVERIFY(!window.findChild<QTimer *>("exposureDeadline")->isActive());
        QVERIFY(ExposureRecovery::hasPending());
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        QVERIFY(verify->isEnabled() && !verify->isHidden());
        verify->click();
        const auto recoveryId = lastPoll;
        QVERIFY(recoveryId && recoveryId != readId);
        emit controller->readDataFinished({{11, 0}}, readId);
        QCOMPARE(lastParameterRead, quint64(0));
        emit controller->readDataFinished({{11, 0}}, recoveryId);
        QVERIFY(lastParameterRead);
        emit controller->readDataFinished({{5, 70}, {6, 3000}, {7, 500}}, lastParameterRead);
        QVERIFY(expose->isEnabled());
        QCOMPARE(writes, 4);
    }

    void coordinatorReplyOrder()
    {
        using State = ExposureCoordinator::State;
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(!operation.begin(0));
        QVERIFY(operation.begin(1));
        QVERIFY(!operation.begin(2));
        QCOMPARE(operation.writeReply(2, WriteResult::Failed), Reply::Ignored);
        QCOMPARE(operation.observeStatus(0), Status::Unchanged);
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.writeReply(1, WriteResult::Failed), Reply::Ignored);
        QCOMPARE(operation.observeStatus(0), Status::Unchanged);
        QCOMPARE(operation.state(), State::AwaitingBusy);
        QCOMPARE(operation.observeStatus(2), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::WaitForImage);
        QCOMPARE(operation.state(), State::AwaitingImage);
        QVERIFY(!operation.begin(2));

        operation.reset();
        QVERIFY(operation.begin(2));
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.writeReply(2, WriteResult::ControllerOnly), Reply::Accepted);
        QCOMPARE(operation.state(), State::Busy);
        QCOMPARE(operation.observeStatus(0), Status::Complete);
        QVERIFY(!operation.begin(3));
    }

    void coordinatorLateReply()
    {
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(operation.begin(1));
        operation.markUncertain();
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Ignored);
        QVERIFY(!operation.begin(2));
        operation.reset();
        QVERIFY(operation.begin(2));
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Ignored);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::StopPolling);
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::TooLate);
        QCOMPARE(operation.state(), ExposureCoordinator::State::Uncertain);
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::Ignored);
    }

    void coordinatorFrameOrder()
    {
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(operation.begin(1));
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.pendingCapture(), quint64(1));
        QVERIFY(operation.recordAndMatchFrame(1, true, "first"));
        QVERIFY(!operation.finishFrame(1)); // 先到图，仍须等忙闲周期。
        QCOMPARE(operation.pendingCapture(), quint64(0));
        QVERIFY(!operation.recordAndMatchFrame(1, true, "extra"));
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::Complete);
        operation.reset();

        QVERIFY(operation.begin(2));
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::WaitForImage);
        QVERIFY(!operation.recordAndMatchFrame(2, true, "first"));
        QVERIFY(!operation.recordAndMatchFrame(2, true, "extra"));
        QVERIFY(!operation.recordAndMatchFrame(2, false, "old connection"));
        QVERIFY(!operation.recordAndMatchFrame(2, true, "old connection"));
        QVERIFY(!operation.recordAndMatchFrame(1, true, "old capture"));
        QVERIFY(!operation.finishFrame(1));
        QCOMPARE(operation.pendingCapture(), quint64(2));
        QVERIFY(operation.recordAndMatchFrame(2, true, "second"));
        QVERIFY(operation.finishFrame(2));
        QVERIFY(!operation.finishFrame(2));
    }

    void coordinatorCancelledCapture()
    {
        ExposureCoordinator operation;
        QVERIFY(operation.begin(3));
        QCOMPARE(operation.writeReply(3, ExposureCoordinator::WriteResult::WithDetector),
                 ExposureCoordinator::Reply::Accepted);
        operation.markUncertain();
        QCOMPARE(operation.pendingCapture(), quint64(0));
        QVERIFY(!operation.recordAndMatchFrame(3, true, "late"));
        QVERIFY(!operation.finishFrame(3));
        QCOMPARE(operation.state(), ExposureCoordinator::State::Uncertain);
        operation.reset();
        QVERIFY(operation.begin(4));
        QCOMPARE(operation.writeReply(4, ExposureCoordinator::WriteResult::WithDetector),
                 ExposureCoordinator::Reply::Accepted);
        QVERIFY(!operation.recordAndMatchFrame(4, true, "late"));
        QCOMPARE(operation.pendingCapture(), quint64(4));
    }

    void busyBeforeWriteReply()
    {
        MainWindow window;
        connectDetector(window);
        delayReply = true;
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        replyStatus(window, 1);
        QCOMPARE(acquisitions, 0);
        emit window.findChild<MyController *>()->writeDataFinished(13, true, lastWrite);
        QCOMPARE(acquisitions, 1);
        QVERIFY(!expose->isEnabled());
        replyStatus(window, 0);
        QVERIFY(!expose->isEnabled());
        deliverFrame(window);
        QVERIFY(expose->isEnabled());
    }

    void statusBeforeWriteReply()
    {
        MainWindow window;
        connectDetector(window);
        auto *controller = window.findChild<MyController *>();
        auto *expose = window.findChild<QPushButton *>("exposure");
        delayReply = true;
        expose->click();
        replyStatus(window, 1);
        replyStatus(window, 0);
        QVERIFY(!expose->isEnabled());
        emit controller->writeDataFinished(13, true, lastWrite);
        QCOMPARE(acquisitions, 0);
        QVERIFY(!expose->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("verifyIdle")->isHidden());
    }

    void synchronousWriteFailure()
    {
        MainWindow window;
        choose(window, "None");
        rejectWrite = true;
        auto *expose = window.findChild<QPushButton *>("exposure");
        expose->click();
        QVERIFY(!expose->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("verifyIdle")->isHidden());
        QVERIFY(!window.findChild<QTimer *>("exposureDeadline")->isActive());
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QCOMPARE(requests, 1);
    }

    void failedWriteWhileBusy()
    {
        MainWindow window;
        choose(window, "None");
        auto *controller = window.findChild<MyController *>();
        auto *expose = window.findChild<QPushButton *>("exposure");
        delayReply = true;
        expose->click();
        replyStatus(window, 1);
        emit controller->writeDataFinished(13, false, lastWrite);
        QVERIFY(!expose->isEnabled());
        auto *verify = window.findChild<QPushButton *>("verifyIdle");
        QVERIFY(!verify->isHidden());
        verify->click();
        emit controller->readDataFinished({}, lastPoll);
        QVERIFY(!expose->isEnabled());
        QVERIFY(!verify->isHidden());
    }

    void failedSwitchKeepsOldModel()
    {
        MainWindow window;
        choose(window, "PZM4343Z");
        QPointer<CPZM_Fpd> old = window.findChild<CPZM_Fpd *>();
        QVERIFY(old);
        initOk = false;
        auto *dialog = window.findChild<SystemSetting *>();
        QTimer::singleShot(0, dialog, [dialog, &window] {
            dialog->findChild<QComboBox *>("fpdName")->setCurrentText("PZM3543Z");
            dialog->findChild<QPushButton *>("sysOk")->click();
            QTimer::singleShot(0, &window, [&window] {
                if (auto *box = window.findChild<QMessageBox *>())
                    box->accept();
            });
        });
        window.findChild<QPushButton *>("systemSetting")->click();
        QVERIFY(old && window.findChild<CPZM_Fpd *>() == old);
        QCOMPARE(SettingCfg::getInstance().getSystemSettingCfg().fpdName, QString("PZM4343Z"));
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        QCOMPARE(ini.value("Fpd/fpdName").toString(), QString("PZM4343Z"));
        QCOMPARE(connections, 1);
    }

    void timeoutAndLateEvent()
    {
        MainWindow window;
        choose(window, "PZM4343Z");
        window.findChild<QPushButton *>("connect")->click();
        auto *fpd = window.findChild<CPZM_Fpd *>();
        QVERIFY(fpd);
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QVERIFY(QMetaObject::invokeMethod(&window, "onPzmConnectionTimeout"));
        QCoreApplication::processEvents();
        auto *settings = window.findChild<QPushButton *>("systemSetting");
        QVERIFY(!settings->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("exposure")->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(settings->isEnabled(), 6500);
        choose(window, "None");
        QVERIFY(!window.findChild<CPZM_Fpd *>());
        window.findChild<QPushButton *>("exposure")->click();
        QCOMPARE(requests, 1);
        QCOMPARE(acquisitions, 0);
    }
    void failedDisconnect()
    {
        MainWindow window;
        choose(window, "PZM4343Z");
        auto *link = window.findChild<QPushButton *>("connect");
        link->click();
        auto *fpd = window.findChild<CPZM_Fpd *>();
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QTRY_VERIFY(link->isEnabled());
        disconnectOk = false;
        link->click();
        const int before = writes;
        auto *params = window.findChild<QComboBox *>("exposureSelCombox");
        QVERIFY(!params->isEnabled());
        params->setCurrentIndex(2);
        emit window.findChild<MyController *>()->readDataFinished({{7, 700}}, 0);
        QCOMPARE(writes, before);
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QCoreApplication::processEvents();
        QVERIFY(!link->isEnabled());
        QVERIFY(!window.findChild<QPushButton *>("systemSetting")->isEnabled());
        QTest::keyClick(&window, Qt::Key_VolumeUp);
        QCOMPARE(requests, 0);
    }
};

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
