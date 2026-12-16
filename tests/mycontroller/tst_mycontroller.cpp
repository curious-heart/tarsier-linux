#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QModbusRtuSerialMaster>
#include "ptyhelper.h"
#include <sys/stat.h>
#include <unistd.h>
#include "mycontroller.h"
#include "dr/dr_controller.h"
#include "settingcfg.h"

// 仅使用回环地址和本进程创建的伪终端，不读取部署目录配置。
class ControllerTest : public QObject
{
    Q_OBJECT
    QTemporaryDir sandbox;
    const QString original = QDir::currentPath();
    QTcpServer server;
    QScopedPointer<MyController> controller;
    QScopedPointer<QTcpSocket> peer;
    QScopedPointer<QSignalSpy> writes;
    QScopedPointer<QSignalSpy> states;

    void replySerialMeters(QFile &master)
    {
        QByteArray request;
        QElapsedTimer timer;
        timer.start();
        while (request.size() < 8 && timer.elapsed() < 500)
        {
            QTest::qWait(5);
            char bytes[64];
            const auto count = ::read(master.handle(), bytes, sizeof bytes);
            if (count > 0)
                request.append(bytes, int(count));
        }
        // 固定的 RTU 读请求及模拟应答，含 CRC。
        QCOMPARE(request, QByteArray::fromHex("01030008000245c9"));
        const auto response = QByteArray::fromHex("010304000100022a32");
        QCOMPARE(::write(master.handle(), response.constData(), response.size()), ssize_t(response.size()));
    }

    void verifySerialRead(QFile &master)
    {
        QSignalSpy replies(controller.data(), &MyController::readDataFinished);
        controller->readData(8, 2, 1, 23);
        replySerialMeters(master);
        QTRY_COMPARE(replies.size(), 1);
        using Values = QMap<int, quint16>;
        const Values expected{{8, 1}, {9, 2}};
        QCOMPARE(replies.first().first().value<Values>(), expected);
        QCOMPARE(replies.first().at(1).toULongLong(), quint64(23));
    }

    void connectLoopback()
    {
        if (!server.isListening())
            QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = gs_hvCtrlIntfName_NIC;
        cfg.mb_tcp_ip_addr = "127.0.0.1";
        cfg.mb_tcp_port = server.serverPort();
        QCOMPARE(controller->ConnectionController(), 0);
        QTRY_VERIFY(server.hasPendingConnections());
        peer.reset(server.nextPendingConnection());
        QTRY_VERIFY(!states->isEmpty() && states->last().first().toInt() == Connected);
    }

private slots:
    void initTestCase()
    {
        qRegisterMetaType<QMap<int, quint16>>("QMap<int,quint16>");
        QVERIFY(sandbox.isValid());
        QVERIFY(QDir::setCurrent(sandbox.path()));
    }
    void cleanupTestCase() { QVERIFY(QDir::setCurrent(original)); }
    void init()
    {
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg = SystemSettingCfg();
        cfg.timeout = 200;
        cfg.numberOfRetries = 3;
        controller.reset(new MyController);
        writes.reset(new QSignalSpy(controller.data(), &MyController::writeDataFinished));
        states.reset(new QSignalSpy(controller.data(), &MyController::modbusStateChanged));
    }
    void cleanup()
    {
        controller.reset();
        peer.reset();
    }

    void drRtuWithoutWindow()
    {
        QFile master;
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = createPty(master);
        QVERIFY(cfg.hvCtrlIntfName.startsWith("/dev/pts/"));
        DrController dr(*controller);
        connect(controller.data(), &MyController::readDataFinished, &dr,
                [&dr](const QMap<int, quint16> &values, quint64 id) {
            dr.processMonitoringReply(values, id, true);
        });
        QSignalSpy voltage(&dr, &DrController::voltageRead);
        QSignalSpy current(&dr, &DrController::currentRead);
        QCOMPARE(controller->ConnectionController(), 0);
        dr.readMeters(1);
        replySerialMeters(master);
        QTRY_COMPARE(voltage.size(), 1);
        QCOMPARE(current.size(), 1);
        QCOMPARE(voltage.first().first().toInt(), 1);
        QCOMPARE(current.first().first().toInt(), 2);
    }

    // 使用正式传输和业务模块，无需 MainWindow、PZM 或屏幕。
    void drTcpWithoutWindow()
    {
        DrController dr(*controller);
        connect(controller.data(), &MyController::writeDataFinished, &dr, &DrController::processParameterReply);
        connect(controller.data(), &MyController::readDataFinished, &dr,
                [&dr](const QMap<int, quint16> &values, quint64 id) {
            dr.processMonitoringReply(values, id, true);
        });
        QSignalSpy confirmed(&dr, &DrController::parameterSyncSucceeded);
        QSignalSpy level(&dr, &DrController::batteryLevelRead);
        QSignalSpy duration(&dr, &DrController::durationRead);
        connectLoopback();
        QVERIFY(peer);
        QVERIFY(dr.synchronizeParameters({70, 3000, 0}, 1));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(36));
        const auto batch = peer->readAll();
        QCOMPARE(batch.mid(7, 5), QByteArray::fromHex("0600050046"));
        QCOMPARE(batch.mid(19, 5), QByteArray::fromHex("0600060bb8"));
        QCOMPARE(batch.mid(31, 5), QByteArray::fromHex("06000701f4"));
        QCOMPARE(confirmed.size(), 0);
        peer->write(batch.mid(24) + batch.left(24));
        QTRY_COMPARE(confirmed.size(), 1);

        dr.startMonitoring([] { return 1; }, false);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto battery = peer->readAll();
        QCOMPARE(battery.mid(7), QByteArray::fromHex("03000e0001"));
        peer->write(battery.left(5) + QByteArray::fromHex("05010302004b"));
        QTRY_COMPARE(level.size(), 1);
        QCOMPARE(level.first().first().toInt(), 75);
        dr.stopMonitoring();

        dr.readDuration(1);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto time = peer->readAll();
        QCOMPARE(time.mid(7), QByteArray::fromHex("0300070001"));
        peer->write(time.left(5) + QByteArray::fromHex("0501030202bb"));
        QTRY_COMPARE(duration.size(), 1);
        QCOMPARE(duration.first().at(0).toInt(), 699);
        QCOMPARE(duration.first().at(1).toInt(), 4);
    }

    void tcpConnectDeadline()
    {
        QTcpServer target;
        QVERIFY(target.listen(QHostAddress::LocalHost, 0));
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = gs_hvCtrlIntfName_NIC;
        cfg.mb_tcp_ip_addr = "127.0.0.1";
        cfg.mb_tcp_port = target.serverPort();
        QSignalSpy errors(controller.data(), &MyController::modbusErrorOccurred);
        QCOMPARE(controller->ConnectionController(), 0);
        auto *timer = controller->findChild<QTimer *>("connectionDeadline");
        QVERIFY(timer && timer->isActive() && timer->isSingleShot());
        QCOMPARE(timer->interval(), 30000);
        // 回环通常立即建立连接。在事件循环处理连接通知前模拟期限到达。
        QCOMPARE(states->last().first().toInt(), int(Connecting));
        QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
        QCOMPARE(errors.size(), 1);
        QVERIFY(errors.first().first().toString().contains("超时"));
        connectLoopback();
        for (auto *deadline : controller->findChildren<QTimer *>("connectionDeadline"))
            QVERIFY(!deadline->isActive());
    }

    void tcpReadRecovery_data()
    {
        QTest::addColumn<bool>("drop");
        QTest::newRow("partial-timeout") << false;
        QTest::newRow("peer-close") << true;
    }

    void tcpReadRecovery()
    {
        QFETCH(bool, drop);
        connectLoopback();
        QSignalSpy reads(controller.data(), &MyController::readDataFinished);
        controller->readData(11, 1, 1, 81);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto request = peer->readAll();
        peer->write(request.left(5));
        if (drop)
            peer->disconnectFromHost();
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
        QCOMPARE(peer->bytesAvailable(), qint64(0));
        using Values = QMap<int, quint16>;
        for (const auto &event : reads)
            QVERIFY(event.first().value<Values>().isEmpty());
        reads.clear();
        connectLoopback();
        QCOMPARE(peer->bytesAvailable(), qint64(0));
        controller->readData(11, 1, 1, 82);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        const auto response = peer->readAll().left(5) + QByteArray::fromHex("050103020009");
        peer->write(response.left(6));
        QTest::qWait(20);
        QVERIFY(reads.isEmpty());
        peer->write(response.mid(6));
        QTRY_COMPARE(reads.size(), 1);
        QCOMPARE(reads.first().at(1).toULongLong(), quint64(82));
        QCOMPARE(reads.first().first().value<Values>().value(11), quint16(9));
    }

    void noWriteRetry()
    {
        connectLoopback();
        QVERIFY(!controller->writeData(13, 1, 0, {2}, 31));
        QVERIFY(controller->writeData(13, 1, 1, {2}, 32));
        QTRY_COMPARE(writes->size(), 1);
        QCOMPARE(writes->first().at(1).toBool(), false);
        QCOMPARE(writes->first().at(2).toULongLong(), quint64(32));
        QCOMPARE(peer->readAll().size(), 12);
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
    }

    void reversedEchoAndWrongValue()
    {
        connectLoopback();
        QVERIFY(controller->writeData(5, 1, 1, {70}, 10));
        QVERIFY(controller->writeData(6, 1, 1, {1000}, 11));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(24));
        auto first = peer->read(12);
        peer->write(peer->read(12));
        QTRY_COMPARE(writes->size(), 1);
        QCOMPARE(writes->first().at(2).toULongLong(), quint64(11));
        QVERIFY(writes->first().at(1).toBool());
        first[11] = 0;
        peer->write(first);
        QTRY_COMPARE(writes->size(), 2);
        QVERIFY(!writes->last().at(1).toBool());
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
    }

    void readsBoundedAndChecked()
    {
        connectLoopback();
        QSignalSpy reads(controller.data(), &MyController::readDataFinished);
        for (int i = 0; i < 20; ++i)
            controller->readData(8, 2, 1);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        auto header = peer->read(12).left(5);
        peer->write(header + QByteArray::fromHex("0701030400010002"));
        QTRY_COMPARE(reads.count(), 1);
        using Values = QMap<int, quint16>;
        const Values expected{{8, 1}, {9, 2}};
        QCOMPARE(reads.first().first().value<Values>(), expected);
        controller->readData(11, 1, 1, 12);
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        header = peer->read(12).left(5);
        peer->write(header + QByteArray::fromHex("0701030400000000"));
        QTRY_COMPARE(reads.count(), 2);
        QCOMPARE(reads.last().at(1).toULongLong(), quint64(12));
        QVERIFY(reads.last().first().value<Values>().isEmpty());
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
    }

    void retireBeforeReconnect()
    {
        connectLoopback();
        QVERIFY(controller->writeData(5, 1, 1, {70}, 100));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        peer->write(peer->readAll());
        controller->DisconnectionController();
        QVERIFY(!controller->writeData(5, 1, 1, {70}, 101));
        QVERIFY(controller->ConnectionController() != 0);
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
        connectLoopback();
        QVERIFY(controller->writeData(5, 1, 1, {70}, 102));
        QTRY_COMPARE(peer->bytesAvailable(), qint64(12));
        peer->write(peer->readAll());
        QTRY_COMPARE(writes->size(), 1);
        QCOMPARE(writes->first().at(2).toULongLong(), quint64(102));
    }

    void serialOpenFailure_data()
    {
        QTest::addColumn<QString>("reason");
        QTest::newRow("absent") << QString("absent");
        QTest::newRow("busy") << QString("busy");
        QTest::newRow("denied") << QString("denied");
    }

    void serialOpenFailure()
    {
        QFETCH(QString, reason);
        QFile master;
        const QString port = createPty(master);
        QVERIFY(port.startsWith("/dev/pts/"));
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = port;
        QSerialPort holder(port);
        QFile slave(port);
        if (reason == "absent")
            cfg.hvCtrlIntfName = sandbox.filePath("missing-port");
        else if (reason == "busy")
            QVERIFY(holder.open(QIODevice::ReadWrite));
        else
        {
            if (geteuid() == 0)
                QSKIP("需以普通用户验证权限不足");
            // 只修改本用例创建的伪终端，从已打开的描述符恢复权限。
            QVERIFY(slave.open(QIODevice::ReadWrite | QIODevice::Unbuffered));
            QVERIFY(::fchmod(slave.handle(), 0000) == 0);
        }

        QSignalSpy errors(controller.data(), &MyController::modbusErrorOccurred);
        QVERIFY(controller->ConnectionController() != 0);
        QTRY_VERIFY(!states->isEmpty() && states->last().first().toInt() == Disconnected);
        for (const auto &event : *states)
            QVERIFY(event.first().toInt() != Connected);
        QVERIFY(!errors.isEmpty() && !errors.first().first().toString().isEmpty());
        const QString message = errors.first().first().toString();
        QVERIFY2(message.contains(cfg.hvCtrlIntfName), qPrintable(message));
        QVERIFY2(reason == "absent" ? message.contains("不存在")
                 : message.contains("权限不足") && message.contains("占用"), qPrintable(message));
        if (slave.isOpen())
        {
            QVERIFY(::fchmod(slave.handle(), 0600) == 0);
            slave.close();
        }
        if (holder.isOpen())
            holder.close();
        cfg.hvCtrlIntfName = port;
        QCOMPARE(controller->ConnectionController(), 0);
        verifySerialRead(master);
    }

    void serialHangup_data()
    {
        QTest::addColumn<bool>("reading");
        QTest::newRow("idle") << false;
        QTest::newRow("active-read") << true;
    }

    void serialHangup()
    {
        QFETCH(bool, reading);
        QFile master, replacement;
        auto &cfg = SettingCfg::getInstance().getSystemSettingCfg();
        cfg.hvCtrlIntfName = createPty(master);
        QVERIFY(cfg.hvCtrlIntfName.startsWith("/dev/pts/"));
        const QString other = createPty(replacement);
        QVERIFY(other.startsWith("/dev/pts/") && other != cfg.hvCtrlIntfName);
        QCOMPARE(controller->ConnectionController(), 0);
        QSignalSpy errors(controller.data(), &MyController::modbusErrorOccurred);
        if (reading)
        {
            controller->readData(8, 2, 1, 22);
            QTest::qWait(40);
            char request[8];
            QCOMPARE(::read(master.handle(), request, sizeof request), ssize_t(8));
        }
        master.close();
        QTRY_VERIFY(!states->isEmpty() && states->last().first().toInt() == Disconnected);
        QVERIFY(!errors.isEmpty());
        const QString message = errors.first().first().toString();
        QVERIFY2(message.contains(cfg.hvCtrlIntfName) && message.contains("中断"), qPrintable(message));
        cfg.hvCtrlIntfName = other;
        QCOMPARE(controller->ConnectionController(), 0);
        verifySerialRead(replacement);
    }

    void serialQueueAborted_data()
    {
        QTest::addColumn<bool>("backendError");
        QTest::newRow("explicit-close") << false;
        QTest::newRow("resource-error") << true;
    }

    void serialQueueAborted()
    {
        QFETCH(bool, backendError);
        QFile master;
        const QString port = createPty(master);
        QVERIFY(port.startsWith("/dev/pts/"));
        SettingCfg::getInstance().getSystemSettingCfg().hvCtrlIntfName = port;
        QCOMPARE(controller->ConnectionController(), 0);
        controller->readData(8, 2, 1);
        QVERIFY(controller->writeData(13, 1, 1, {2}, 5));
        QTest::qWait(40);
        char bytes[64];
        QCOMPARE(::read(master.handle(), bytes, sizeof bytes), ssize_t(8));
        QCOMPARE(bytes[1], char(3));
        auto *rtu = controller->findChild<QModbusRtuSerialMaster *>();
        QVERIFY(rtu);
        if (backendError)
            emit rtu->errorOccurred(QModbusDevice::ConnectionError);
        else
            controller->DisconnectionController();
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
        QTest::qWait(260);
        QVERIFY(::read(master.handle(), bytes, sizeof bytes) <= 0);
        QCOMPARE(writes->count(), 0);
        QCOMPARE(controller->ConnectionController(), 0);
        QCOMPARE(states->last().first().toInt(), int(Connected));
        QVERIFY(controller->writeData(5, 1, 1, {70}, 9));
        QTRY_COMPARE(writes->size(), 1);
        QVERIFY(!writes->first().at(1).toBool());
        QCOMPARE(::read(master.handle(), bytes, sizeof bytes), ssize_t(8));
        QCOMPARE(bytes[1], char(6));
    }
};

QTEST_GUILESS_MAIN(ControllerTest)
#include "tst_mycontroller.moc"
