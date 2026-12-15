#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QModbusRtuSerialMaster>
#include <fcntl.h>
#include <unistd.h>
#include "mycontroller.h"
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

    void connectLoopback()
    {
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
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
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
        const int fd = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
        QVERIFY(fd >= 0);
        QVERIFY(master.open(fd, QIODevice::ReadWrite, QFileDevice::AutoCloseHandle));
        QVERIFY(grantpt(fd) == 0 && unlockpt(fd) == 0);
        const QString port = QString::fromLocal8Bit(ptsname(fd));
        QVERIFY(port.startsWith("/dev/pts/"));
        SettingCfg::getInstance().getSystemSettingCfg().hvCtrlIntfName = port;
        QCOMPARE(controller->ConnectionController(), 0);
        controller->readData(8, 2, 1);
        QVERIFY(controller->writeData(13, 1, 1, {2}, 5));
        QTest::qWait(40);
        char bytes[64];
        QCOMPARE(::read(fd, bytes, sizeof bytes), ssize_t(8));
        QCOMPARE(bytes[1], char(3));
        auto *rtu = controller->findChild<QModbusRtuSerialMaster *>();
        QVERIFY(rtu);
        if (backendError)
            emit rtu->errorOccurred(QModbusDevice::ConnectionError);
        else
            controller->DisconnectionController();
        QTRY_COMPARE(states->last().first().toInt(), int(Disconnected));
        QTest::qWait(260);
        QVERIFY(::read(fd, bytes, sizeof bytes) <= 0);
        QCOMPARE(writes->count(), 0);
        QCOMPARE(controller->ConnectionController(), 0);
        QCOMPARE(states->last().first().toInt(), int(Connected));
        QVERIFY(controller->writeData(5, 1, 1, {70}, 9));
        QTRY_COMPARE(writes->size(), 1);
        QVERIFY(!writes->first().at(1).toBool());
        QCOMPARE(::read(fd, bytes, sizeof bytes), ssize_t(8));
        QCOMPARE(bytes[1], char(6));
    }
};

QTEST_GUILESS_MAIN(ControllerTest)
#include "tst_mycontroller.moc"
