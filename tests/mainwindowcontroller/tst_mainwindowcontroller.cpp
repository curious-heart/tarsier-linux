#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QComboBox>
#include "mainwindow.h"
#include "mycontroller.h"
#include "settingcfg.h"

#include "systemsetting.h"
#include "offline_devices.h"
#include "pzm/pzm_fpd.h"
#include "../mycontroller/ptyhelper.h"
#include <QStatusBar>
#include <QMessageBox>
#include <QModbusRtuSerialMaster>

// 正式主窗口和控制器仅使用回环服务或自建伪终端。
class WindowControllerTest : public QObject
{
    Q_OBJECT
    QTemporaryDir sandbox;
    const QString original = QDir::currentPath();
    QTcpServer server;
    QScopedPointer<MainWindow> window;
    QScopedPointer<QTcpSocket> peer;

    QPushButton *button(const char *name) { return window->findChild<QPushButton *>(name); }

    void acceptConnection()
    {
        QTRY_VERIFY(server.hasPendingConnections());
        peer.reset(server.nextPendingConnection());
        QVERIFY(peer);
        QVERIFY(peer->peerAddress().isLoopback());
    }

    void replyRead(const QByteArray &request, const QByteArray &values)
    {
        QCOMPARE(request.size(), 12);
        QCOMPARE(request.at(7), char(3));
        QCOMPARE(request.at(11) * 2, values.size());
        peer->write(request.left(5) + char(3 + values.size()) + request.mid(6, 2)
                    + char(values.size()) + values);
    }

    void startIdle()
    {
        acceptConnection();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto check = peer->read(12);
        QCOMPARE(check.mid(7), QByteArray::fromHex("03000b0001"));
        QVERIFY(!button("exposure")->isEnabled());
        replyRead(check, QByteArray::fromHex("0000"));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(36));
        const auto first = peer->read(12);
        const auto second = peer->read(12);
        const auto third = peer->read(12);
        QCOMPARE(first.mid(7), QByteArray::fromHex("0600050046"));
        QCOMPARE(second.mid(7), QByteArray::fromHex("0600060bb8"));
        QCOMPARE(third.mid(7), QByteArray::fromHex("06000701f4"));
        QSignalSpy writes(window->findChild<MyController *>(), &MyController::writeDataFinished);
        peer->write(third + second);
        QTRY_COMPARE(writes.count(), 2);
        QVERIFY(!button("exposure")->isEnabled());
        peer->write(first);
        QTRY_VERIFY(button("exposure")->isEnabled());
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        replyRead(peer->read(12), QByteArray::fromHex("005a"));
    }

    static QByteArray rtu(const char *hex)
    {
        auto bytes = QByteArray::fromHex(hex);
        quint16 crc = 0xffff;
        for (uchar byte : bytes)
        {
            crc ^= byte;
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
        }
        return bytes + char(crc) + char(crc >> 8);
    }

    static QByteArray frame(QFile &master)
    {
        QByteArray data;
        for (int i = 0; i < 200 && data.size() < 8; ++i)
        {
            QTest::qWait(5);
            char bytes[32];
            auto n = ::read(master.handle(), bytes, sizeof bytes);
            if (n > 0)
                data.append(bytes, int(n));
        }
        return data;
    }

    static void answer(QFile &master, const QByteArray &data)
    {
        QCOMPARE(::write(master.handle(), data.constData(), data.size()), ssize_t(data.size()));
    }

    void selectPort(const QString &name)
    {
        QTimer::singleShot(0, this, [name] {
            auto *dialog = qobject_cast<SystemSetting *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *box = dialog->findChild<QComboBox *>("hvCtrlIntf");
            box->setCurrentIndex(box->findText(name));
            dialog->accept();
        });
        button("systemSetting")->click();
    }

private slots:
    void initTestCase()
    {
        const auto xml = QFINDTESTDATA("../../tarsier/data/base.xml");
        QVERIFY(sandbox.isValid() && QDir::setCurrent(sandbox.path()));
        QVERIFY(QDir().mkdir("data"));
        QVERIFY(QFile::copy(xml, "data/base.xml"));

    }
    void cleanupTestCase() { QVERIFY(QDir::setCurrent(original)); }
    void init()
    {
        if (QFile::exists("data/.exposure-pending"))
            QVERIFY(QFile::remove("data/.exposure-pending"));
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.clear();
        const bool serial = QByteArray(QTest::currentTestFunction()).startsWith("serial");
        if (!serial && !server.isListening())
            QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        ini.setValue("System/hvCtrlIntfName", serial ? "" : "NIC");
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("Mb_TCP/IP_Addr", "127.0.0.1");
        ini.setValue("Mb_TCP/TCP_Port", serial ? 502 : server.serverPort());
        ini.setValue("RtuSerial/timeout", 5000);
        ini.sync();
        QCOMPARE(ini.status(), QSettings::NoError);
        auto &cfg = SettingCfg::getInstance();
        cfg.readSettingConfig();
        if (serial)
            return;
        QCOMPARE(cfg.getSystemSettingCfg().mb_tcp_ip_addr, QString("127.0.0.1"));
        QCOMPARE(cfg.getSystemSettingCfg().mb_tcp_port, int(server.serverPort()));
        if (QByteArray(QTest::currentTestFunction()) == "tcpRefusedThenReconnect")
            server.close();
        window.reset(new MainWindow);
    }
    void cleanup()
    {
        window.reset();
        peer.reset();
    }

    void serialSelection()
    {
        SystemSetting::testPorts = {{"ttyUSB0", "/dev/ttyUSB0"}, {"ttyACM0", "/dev/ttyACM0"}};
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        for (QString name : QStringList{"", "COM3", "/dev/ttyUSB9", "ttyUSB0", "/dev/ttyACM0", "NIC"})
        {
            cfg.hvCtrlIntfName = name;
            SystemSetting dialog;
            auto *box = dialog.findChild<QComboBox *>("hvCtrlIntf");
            const bool valid = name == "ttyUSB0" || name == "/dev/ttyACM0" || name == "NIC";
            QCOMPARE(SystemSetting::interfaceAvailable(name), valid);
            QCOMPARE(box->currentIndex() >= 0, valid);
            dialog.accept();
            QCOMPARE(dialog.applySelection(), valid);
            QCOMPARE(cfg.hvCtrlIntfName, name);
        }
        cfg.hvCtrlIntfName = "ttyUSB0";
        SystemSetting dialog;
        SystemSetting::testPorts.clear();
        dialog.accept();
        QVERIFY(!dialog.applySelection());
    }

    void serialReconnect()
    {
        QFile first, second;
        const auto port = createPty(first);
        const auto next = createPty(second);
        QVERIFY(port.startsWith("/dev/pts/") && next.startsWith("/dev/pts/") && next != port);
        SystemSetting::testPorts = {{port, port}};
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = port;
        QSerialPort holder(port);
        QVERIFY(holder.open(QIODevice::ReadWrite));
        window.reset(new MainWindow);
        QTRY_VERIFY(button("systemSetting")->isEnabled());
        QVERIFY(window->statusBar()->currentMessage().contains(port));
        QVERIFY(window->statusBar()->currentMessage().contains("占用"));
        holder.close();
        selectPort(port);
        QCOMPARE(frame(first), rtu("0103000b0001"));
        SystemSetting::testPorts = {{next, next}};
        first.close();
        QTRY_VERIFY(button("systemSetting")->isEnabled());
        QVERIFY(window->statusBar()->currentMessage().contains(port));
        QVERIFY(window->statusBar()->currentMessage().contains("首次读取"));
        QCOMPARE(cfg.hvCtrlIntfName, port);
        QVERIFY(!button("exposure")->isEnabled());
        selectPort(next);
        QCOMPARE(cfg.hvCtrlIntfName, next);
        QCOMPARE(frame(second), rtu("0103000b0001"));
        answer(second, rtu("0103020000"));
        for (auto hex : {"010600050046", "010600060bb8", "0106000701f4"})
        {
            QVERIFY(!button("exposure")->isEnabled());
            QCOMPARE(frame(second), rtu(hex));
            answer(second, rtu(hex));
        }
        QTRY_VERIFY(button("exposure")->isEnabled());
    }

    void serialEthernet_data()
    {
        QTest::addColumn<QString>("model");
        QTest::addColumn<bool>("detectorFirst");
        QTest::newRow("4343Z-rtu-first") << QString("PZM4343Z") << false;
        QTest::newRow("3543Z-detector-first") << QString("PZM3543Z") << true;
    }

    void serialEthernet()
    {
        QFETCH(QString, model);
        QFETCH(bool, detectorFirst);
        QFile master;
        const auto port = createPty(master);
        QVERIFY(port.startsWith("/dev/pts/"));
        SystemSetting::testPorts = {{port, port}};
        QScopedValueRollback<QList<FpdNetworkInterface>> restore(testInterfaces);
        testInterfaces = {{9, "demo0", QNetworkInterface::Ethernet,
                           QNetworkInterface::IsUp | QNetworkInterface::IsRunning, {"192.168.11.252"}}};
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("System/hvCtrlIntfName", port);
        ini.setValue("Fpd/fpdName", model);
        ini.setValue("Fpd/connectMedia", "Ethernet");
        ini.setValue("Fpd/interfaceName", "demo0");
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        QSerialPort holder(port);
        if (detectorFirst)
            QVERIFY(holder.open(QIODevice::ReadWrite));
        const int before = acquisitions;
        window.reset(new MainWindow);
        auto *fpd = window->findChild<CPZM_Fpd *>();
        QVERIFY(fpd);
        if (detectorFirst)
        {
            QTRY_VERIFY(button("systemSetting")->isEnabled());
            button("connect")->click();
            QVERIFY(fpd->library_loaded());
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
            QTRY_VERIFY(button("connect")->isEnabled());
            QVERIFY(!button("systemSetting")->isEnabled());
            QVERIFY(!button("exposure")->isEnabled());
            holder.close();
            button("connect")->click();
            QTRY_VERIFY_WITH_TIMEOUT(button("systemSetting")->isEnabled(), 7000);
            selectPort(port);
            fpd = window->findChild<CPZM_Fpd *>();
            QVERIFY(fpd);
        }
        QCOMPARE(frame(master), rtu("0103000b0001"));
        QVERIFY(!button("connect")->isEnabled());
        answer(master, rtu("0103020000"));
        for (auto hex : {"010600050046", "010600060bb8", "0106000701f4"})
        {
            QCOMPARE(frame(master), rtu(hex));
            QVERIFY(!button("exposure")->isEnabled());
            answer(master, rtu(hex));
        }
        QCOMPARE(frame(master), rtu("0103000e0001"));
        answer(master, rtu("010302005a"));
        QVERIFY(!button("exposure")->isEnabled());
        button("connect")->click();
        QCOMPARE(fpd->get_fpd_used_if_idx(), 9);
        QVERIFY(!button("exposure")->isEnabled());
        emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
        QTRY_VERIFY(button("exposure")->isEnabled());

        if (!detectorFirst)
        {
            // 探测器掉线后 DR 仍应保持轮询。旧连接的排队上线事件无效。
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKDOWN);
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
            QTRY_VERIFY(!fpd->library_loaded());
            QElapsedTimer elapsed;
            elapsed.start();
            int polls = 0;
            while (!button("connect")->isEnabled() && elapsed.elapsed() < 7000)
            {
                QVERIFY(!button("exposure")->isEnabled());
                const auto request = frame(master);
                if (request.isEmpty())
                    continue;
                if (request == rtu("010300080002"))
                    answer(master, rtu("01030400000000"));
                else if (request == rtu("010300070001"))
                    answer(master, rtu("01030201f4"));
                else
                {
                    QCOMPARE(request, rtu("010300040001"));
                    answer(master, rtu("0103020000"));
                }
                ++polls;
            }
            QVERIFY(polls > 0);
            QVERIFY(button("connect")->isEnabled());
            button("connect")->click();
            QVERIFY(!button("exposure")->isEnabled());
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
            QTRY_VERIFY(button("exposure")->isEnabled());
        }
        master.close();
        QTRY_VERIFY(!button("exposure")->isEnabled());
        QVERIFY(fpd->library_loaded());
        QTRY_VERIFY(button("connect")->isEnabled());
        QVERIFY(!button("systemSetting")->isEnabled());
        QCOMPARE(acquisitions, before);
        QVERIFY(!QFile::exists("data/.exposure-pending"));
    }

    void serialRecovery_data()
    {
        QTest::addColumn<QString>("model");
        QTest::newRow("none") << QString("None");
        QTest::newRow("ethernet") << QString("PZM4343Z");
    }

    void serialRecovery()
    {
        QFETCH(QString, model);
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", model);
        ini.setValue("Fpd/connectMedia", "Ethernet");
        ini.sync();
        SettingCfg::getInstance().readSettingConfig();
        const int checks = networkChecks;
        QFile master;
        const auto port = createPty(master);
        QVERIFY(port.startsWith("/dev/pts/"));
        SystemSetting::testPorts = {{"ttyUSB0", port}};
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = port;
        QFile pending("data/.exposure-pending");
        for (const auto &endpoint : QStringList{"ttyUSB0", port})
        {
            QVERIFY(pending.open(QIODevice::WriteOnly));
            QCOMPARE(pending.write(QCryptographicHash::hash(endpoint.toUtf8() + "/1",
                        QCryptographicHash::Sha256).toHex()), qint64(64));
            pending.close();
            window.reset(new MainWindow);
            QVERIFY(!button("connect")->isEnabled());
            if (endpoint == port)
                QTimer::singleShot(0, this, [] {
                    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    QVERIFY(box);
                    box->button(QMessageBox::No)->click();
                });
            button("verifyIdle")->click();
            if (endpoint != port)
                QVERIFY(window->statusBar()->currentMessage().contains("不符"));
            QVERIFY(pending.exists());
            QVERIFY(!button("exposure")->isEnabled());
            QVERIFY(!window->findChild<QModbusRtuSerialMaster *>());
            window.reset();
        }
        window.reset(new MainWindow);
        QTimer::singleShot(0, this, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            box->button(QMessageBox::Yes)->click();
        });
        button("verifyIdle")->click();
        QCOMPARE(frame(master), rtu("0103000b0001"));
        answer(master, rtu("0103020000"));
        QCOMPARE(frame(master), rtu("010300050003"));
        QVERIFY(pending.exists());
        answer(master, rtu("01030600460bb801f4"));
        QTRY_VERIFY(!pending.exists());
        QCOMPARE(networkChecks, checks);
        QCOMPARE(button("exposure")->isEnabled(), model == "None");
        QCOMPARE(button("connect")->isEnabled(), model != "None");
        if (model != "None")
        {
            QScopedValueRollback<QList<FpdNetworkInterface>> restore(testInterfaces);
            testInterfaces.clear();
            button("connect")->click();
            QTRY_VERIFY(window->statusBar()->currentMessage().contains("Ethernet"));
            QVERIFY(!button("exposure")->isEnabled());
            QVERIFY(button("connect")->isEnabled());
            testInterfaces = {{7, "demo1", QNetworkInterface::Ethernet,
                               QNetworkInterface::IsUp | QNetworkInterface::IsRunning, {"192.168.11.252"}}};
            button("connect")->click();
            auto *fpd = window->findChild<CPZM_Fpd *>();
            QVERIFY(fpd && fpd->library_loaded());
            QCOMPARE(fpd->get_fpd_used_if_idx(), 7);
            QCOMPARE(networkChecks, checks + 2);
            QVERIFY(!button("exposure")->isEnabled());
            emit fpd->pzm_fpd_comm_sig(EVENT_LINKUP);
            QTRY_VERIFY(button("exposure")->isEnabled());
        }
    }

    void tcpRefusedThenReconnect()
    {
        const auto port = SettingCfg::getInstance().getSystemSettingCfg().mb_tcp_port;
        QTRY_VERIFY(button("systemSetting")->isEnabled());
        const auto message = window->statusBar()->currentMessage();
        QVERIFY2(message.contains(QString("127.0.0.1:%1").arg(port)), qPrintable(message));
        QVERIFY(!button("exposure")->isEnabled());
        QVERIFY(server.listen(QHostAddress::LocalHost, port));
        QVERIFY(!server.hasPendingConnections());
        selectPort("NIC");
        startIdle();
    }

    void firstReadDisconnected()
    {
        acceptConnection();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        QCOMPARE(peer->read(12).mid(7), QByteArray::fromHex("03000b0001"));
        peer->disconnectFromHost();
        QTRY_VERIFY(button("systemSetting")->isEnabled());
        QVERIFY(button("verifyIdle")->isHidden());
        QVERIFY(!button("exposure")->isEnabled());
        QVERIFY(!QFile::exists("data/.exposure-pending"));
    }

    void busyThenReadOnlyRecovery()
    {
        acceptConnection();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto check = peer->read(12);
        QCOMPARE(check.mid(7), QByteArray::fromHex("03000b0001"));
        replyRead(check, QByteArray::fromHex("0001"));
        QTRY_VERIFY(!button("verifyIdle")->isHidden() && button("verifyIdle")->isEnabled());
        QCOMPARE(peer->bytesAvailable(), qint64(0));
        button("verifyIdle")->click();
        acceptConnection();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto verify = peer->read(12);
        QCOMPARE(verify.mid(7), QByteArray::fromHex("03000b0001"));
        replyRead(verify, QByteArray::fromHex("0000"));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto params = peer->read(12);
        QCOMPARE(params.mid(7), QByteArray::fromHex("0300050003"));
        replyRead(params, QByteArray::fromHex("00460bb801f4"));
        QTRY_VERIFY(button("exposure")->isEnabled());
    }

    void manualCancelWithDelayedReply()
    {
        startIdle();
        QVERIFY(QMetaObject::invokeMethod(window->findChild<QTimer *>("drMetersTimer"), "timeout"));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(24));
        replyRead(peer->read(12), QByteArray::fromHex("00000000"));
        const auto oldTime = peer->read(12);
        QCOMPARE(oldTime.mid(7), QByteArray::fromHex("0300070001"));
        auto *options = window->findChild<QComboBox *>("exposureSelCombox");
        options->setCurrentIndex(options->findData(4));
        window->findChild<ExpoParamSettingDialog *>()->reject();
        // 让真实定时器跨过一轮，旧时间请求尚未结束。其余监测应正常继续。
        QTRY_VERIFY(peer->bytesAvailable() >= 24);
        QCOMPARE(peer->bytesAvailable(), qint64(24));
        for (int i = 0; i < 2; ++i)
        {
            const auto read = peer->read(12);
            QVERIFY(read[9] == 8 || read[9] == 4);
            replyRead(read, QByteArray(read.at(11) * 2, 0));
        }
        QVERIFY(button("exposure")->isEnabled());
        replyRead(oldTime, QByteArray::fromHex("02bc"));
        QTRY_VERIFY(peer->bytesAvailable() >= 36);
        QCOMPARE(options->currentData().toInt(), 1);
        for (int i = 0; i < 3; ++i)
        {
            const auto read = peer->read(12);
            if (read.at(9) == 7)
                replyRead(read, QByteArray::fromHex("02bc"));
            else
                replyRead(read, QByteArray(read.at(11) * 2, 0));
        }
        QTRY_COMPARE(options->currentData().toInt(), 4);
        QVERIFY(button("exposure")->isEnabled());
    }

    void interruptedRestart()
    {
        startIdle();
        button("exposure")->click();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        QVERIFY(QFile::exists("data/.exposure-pending"));
        window.reset();
        peer.reset();
        SettingCfg::getInstance().readSettingConfig();
        window.reset(new MainWindow);
        QVERIFY(!button("verifyIdle")->isHidden());
        QVERIFY(!button("exposure")->isEnabled());
        QTest::qWait(100);
        QVERIFY(!server.hasPendingConnections());
        button("verifyIdle")->click();
        acceptConnection();
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        QCOMPARE(peer->read(12).mid(7), QByteArray::fromHex("03000b0001"));
        peer->disconnectFromHost();
        QTRY_VERIFY(!button("verifyIdle")->isHidden() && button("verifyIdle")->isEnabled());
        QVERIFY(!button("systemSetting")->isEnabled());
        QVERIFY(QFile::exists("data/.exposure-pending"));
    }
};

QTEST_MAIN(WindowControllerTest)
#include "tst_mainwindowcontroller.moc"
