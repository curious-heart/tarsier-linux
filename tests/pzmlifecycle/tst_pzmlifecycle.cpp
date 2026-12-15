#include <QtTest>
#include <thread>
#include <dlfcn.h>
#include "logger.h"
#include "pzm/pzm_fpd.h"
#include "mock.h"
#include "settingcfg.h"

static Mock sdk;
extern "C" Mock *mockState() { return &sdk; }

// 正式网络校验和正式 SDK 封装，仅替换网卡快照和动态库。
static QList<FpdNetworkInterface> interfaces;
QList<FpdNetworkInterface> fpdNetworkInterfaces() { return interfaces; }
bool mkpth_if_not_exists(QString &) { return true; }

class LifecycleTest : public QObject
{
    Q_OBJECT
    fpd_model_info_t model = {};

    bool mockLoaded() const
    {
        void *handle = dlopen(QFile::encodeName(model.api_lib_pfn).constData(), RTLD_NOLOAD | RTLD_NOW);
        if (handle)
            dlclose(handle);
        return handle != nullptr;
    }

    QTemporaryDir sandbox;
    const QString original = QDir::currentPath();

private slots:
    void initTestCase()
    {
        QVERIFY(sandbox.isValid() && QDir::setCurrent(sandbox.path()));
    }

    void cleanupTestCase() { QVERIFY(QDir::setCurrent(original)); }

    void init()
    {
        sdk = Mock();
        model.host_ip = "192.0.2.10";
        SettingCfg::getInstance().getFpdSettingCfg().interfaceName.clear();
        interfaces = {{3, "wifi0", QNetworkInterface::Wifi,
                       QNetworkInterface::IsUp | QNetworkInterface::IsRunning, {model.host_ip}}};
        model.api_lib_pfn = QCoreApplication::applicationDirPath() + "/libMockComApi.so";
        QVERIFY(QFileInfo::exists(model.api_lib_pfn));
    }

    void networkBeforeSdk()
    {
        CPZM_Fpd fpd;
        auto &name = SettingCfg::getInstance().getFpdSettingCfg().interfaceName;
        interfaces.append({4, "wifi1", QNetworkInterface::Wifi, interfaces.first().flags, {model.host_ip}});
        QVERIFY(!fpd.connect_to_fpd(&model));
        QVERIFY(!mockLoaded());
        QCOMPARE(sdk.init, 0);
        name = "wifi1";
        QVERIFY(fpd.connect_to_fpd(&model));
        QCOMPARE(fpd.get_fpd_used_if_idx(), 4);
        QCOMPARE(sdk.open, 1);
        QVERIFY(fpd.disconnect_from_fpd(&model));

        // 原接口消失，另一网卡仍同址。指定名称时不得自动回退。
        interfaces.removeLast();
        QVERIFY(!fpd.connect_to_fpd(&model));
        QVERIFY(fpd.networkCheckSummary().isEmpty());
        QVERIFY(!fpd.pzm_ip_set_ok());
        QCOMPARE(sdk.init, 1);
        QCOMPARE(sdk.open, 1);
        interfaces.append({7, name, QNetworkInterface::Ethernet, interfaces.first().flags, {model.host_ip}});
        QVERIFY(fpd.connect_to_fpd(&model, IP_INTF_ETHERNET));
        QCOMPARE(fpd.get_fpd_used_if_idx(), 7);
        QCOMPARE(sdk.open, 2);
        QVERIFY(fpd.disconnect_from_fpd(&model));
    }

    void rollback_data()
    {
        QTest::addColumn<int>("step");
        QTest::newRow("register") << 0;
        QTest::newRow("config") << 1;
        QTest::newRow("init") << 2;
        QTest::newRow("open") << 3;
    }

    void rollback()
    {
        QFETCH(int, step);
        sdk.failRegister = step == 0;
        sdk.failConfig = step == 1;
        sdk.failInit = step == 2;
        sdk.failOpen = step == 3;
        CPZM_Fpd fpd;
        QSignalSpy errors(&fpd, &CPZM_Fpd::fpdErrorOccurred);
        QVERIFY(!fpd.connect_to_fpd(&model));
        QCOMPARE(errors.size(), 1);
        QVERIFY(!fpd.library_loaded());
        QVERIFY(!mockLoaded());
        QVERIFY(!fpd.start_aed_acquiring());
        QCOMPARE(sdk.init, int(step >= 2));
        QCOMPARE(sdk.open, int(step == 3));
        QCOMPARE(sdk.close, 0);
        QCOMPARE(sdk.uninit, int(step == 3));
        QVERIFY(!sdk.duringUninit);
        QVERIFY(!sdk.cb[EVENT_LINKUP](0));
        sdk = Mock();
        QVERIFY(fpd.connect_to_fpd(&model));
        QVERIFY(fpd.disconnect_from_fpd(&model));
        QVERIFY(fpd.disconnect_from_fpd(&model));
        QCOMPARE(sdk.close, 1);
        QCOMPARE(sdk.uninit, 1);
        QVERIFY(!sdk.wrongOrder && !sdk.duringClose && !sdk.duringUninit);
    }

    void eventsAndOwnership()
    {
        {
            CPZM_Fpd fpd;
            QSignalSpy events(&fpd, &CPZM_Fpd::pzm_fpd_comm_sig);
            QVERIFY(fpd.connect_to_fpd(&model));
            QVERIFY(mockLoaded());
            QCOMPARE(events.takeFirst().first().toInt(), int(EVENT_LINKUP));
            {
                CPZM_Fpd other;
                QVERIFY(!other.connect_to_fpd(&model));
                QVERIFY(!fpd.connect_to_fpd(&model));
            }
            QVERIFY(!sdk.cb[EVENT_LINKUPEX](256));
            for (int event : {EVENT_LINKUPEX, EVENT_LINKDOWN, EVENT_LINKDOWNEX})
            {
                QVERIFY(sdk.cb[event](1));
                QCOMPARE(events.takeFirst().first().toInt(), event);
            }
        }
        QCOMPARE(sdk.close, 1);
        QCOMPARE(sdk.uninit, 1);
        QVERIFY(!mockLoaded());
        for (auto fn : sdk.cb)
            if (fn)
                QVERIFY(!fn(0));
    }

    void statusAndReconnect()
    {
        CPZM_Fpd fpd;
        LogSigEmitter logger;
        QScopedValueRollback<LogSigEmitter *> restore(g_LogSigEmitter, &logger);
        QStringList messages;
        connect(&logger, &LogSigEmitter::record_log, [&](int, QString, QString text) { messages << text; });
        QSignalSpy battery(&fpd, &CPZM_Fpd::pzm_fpd_batt_level_sig);
        for (int status : {10, -1, 127})
        {
            sdk.status = CHAR(status);
            QVERIFY(fpd.connect_to_fpd(&model));
            QVERIFY(sdk.cb[EVENT_HEARTBEAT](0));
            QCOMPARE(battery.size(), 1);
            battery.clear();
            QVERIFY(!fpd.start_aed_acquiring());
            const QString expected = status == 10 ? "STATUS_CBCT2" : "UNKNOWN";
            QCOMPARE(messages.filter(expected).size(), 2);
            messages.clear();
            QVERIFY(fpd.disconnect_from_fpd(&model));
        }
    }

    void images()
    {
        CPZM_Fpd fpd;
        QVERIFY(fpd.connect_to_fpd(&model));
        auto frame = sdk.cb[EVENT_IMAGEVALID];
        sdk.failMode = true;
        QVERIFY(!frame(0));
        sdk.failMode = false;
        for (TImageMode mode : QList<TImageMode>{{0,8,16,0}, {8,0,16,0}, {65535,65535,16,0},
                                               {4,8,0,0}, {4,8,14,0}, {4,8,32,0}})
        {
            sdk.mode = mode;
            QVERIFY(!frame(0));
        }
        QCOMPARE(sdk.images, 0);
        sdk.mode = {4,8,16,0};
        sdk.failImage = true;
        QVERIFY(!frame(0));
        QCOMPARE(sdk.stops, 0);
        sdk.failImage = false;
        QVERIFY(!frame(0)); // 无接收者
        int received = 0;
        connect(&fpd, &CPZM_Fpd::pzm_fpd_img_received_sig,
                [&](char *data, int w, int h, int bits) {
            std::unique_ptr<char[]> owned(data);
            QCOMPARE(w, 8);
            QCOMPARE(h, 4);
            QCOMPARE(bits, int(sdk.mode.usPix));
            QCOMPARE(int(data[w*h*(bits/8)-1]), 42);
            ++received;
        });
        QVERIFY(frame(0));
        sdk.mode.usPix = 8;
        QVERIFY(frame(0));
        QCOMPARE(received, 2);
    }

    void drainBeforeClose()
    {
        CPZM_Fpd fpd;
        QVERIFY(fpd.connect_to_fpd(&model));
        QSemaphore entered;
        bool rejected = false;
        connect(&fpd, &CPZM_Fpd::pzm_fpd_img_received_sig, &fpd,
                [&](char *data, int, int, int) {
            delete[] data;
            entered.release();
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 2000 && sdk.cb[EVENT_CMDEND](0))
                QThread::yieldCurrentThread();
            rejected = !sdk.cb[EVENT_CMDEND](0) && sdk.close == 0 && sdk.uninit == 0;
        }, Qt::DirectConnection);
        std::thread worker([] { sdk.cb[EVENT_IMAGEVALID](0); });
        const bool started = entered.tryAcquire(1, 3000);
        const bool stopped = fpd.disconnect_from_fpd(&model);
        worker.join();
        QVERIFY(started && stopped && rejected);
        QCOMPARE(sdk.close, 1);
        QCOMPARE(sdk.uninit, 1);
    }

    void failedCleanup()
    {
        // 清理失败后本进程不可重连。各场景用独立子进程验证。
        const auto scenario = qgetenv("PZM_MOCK_FAILURE");
        if (scenario.isEmpty())
        {
            for (QString name : {"close", "uninit", "rollback"})
            {
                QProcess child;
                auto env = QProcessEnvironment::systemEnvironment();
                env.insert("PZM_MOCK_FAILURE", name);
                child.setProcessEnvironment(env);
                child.start(QCoreApplication::applicationFilePath(), {"failedCleanup"});
                QVERIFY(child.waitForFinished(10000));
                QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0,
                         child.readAllStandardOutput().constData());
            }
            return;
        }
        sdk.failOpen = scenario == "rollback";
        sdk.failClose = scenario == "close";
        sdk.failUninit = !sdk.failClose;
        {
            CPZM_Fpd fpd;
            QCOMPARE(fpd.connect_to_fpd(&model), !sdk.failOpen);
            QVERIFY(!fpd.disconnect_from_fpd(&model));
            QVERIFY(!fpd.pzm_fpd_obj_init_ok());
            QVERIFY(!fpd.start_aed_acquiring());
            QVERIFY(!sdk.cb[EVENT_LINKDOWN](1));
        }
        QVERIFY(mockLoaded());
        CPZM_Fpd replacement;
        QVERIFY(!replacement.connect_to_fpd(&model));
        QCOMPARE(sdk.close, int(!sdk.failOpen));
        QCOMPARE(sdk.uninit, 1);
    }
};

QTEST_GUILESS_MAIN(LifecycleTest)
#include "tst_pzmlifecycle.moc"
