#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QComboBox>
#include "mainwindow.h"
#include "mycontroller.h"
#include "settingcfg.h"

// 真实主窗口和 MyController。仅与临时配置中指定的本机回环服务通信。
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

private slots:
    void initTestCase()
    {
        const auto xml = QFINDTESTDATA("../../tarsier/data/base.xml");
        QVERIFY(sandbox.isValid() && QDir::setCurrent(sandbox.path()));
        QVERIFY(QDir().mkdir("data"));
        QVERIFY(QFile::copy(xml, "data/base.xml"));
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    }
    void cleanupTestCase() { QVERIFY(QDir::setCurrent(original)); }
    void init()
    {
        if (QFile::exists("data/.exposure-pending"))
            QVERIFY(QFile::remove("data/.exposure-pending"));
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.clear();
        ini.setValue("System/hvCtrlIntfName", "NIC");
        ini.setValue("Fpd/fpdName", "None");
        ini.setValue("Mb_TCP/IP_Addr", "127.0.0.1");
        ini.setValue("Mb_TCP/TCP_Port", server.serverPort());
        ini.setValue("RtuSerial/timeout", 5000);
        ini.sync();
        QCOMPARE(ini.status(), QSettings::NoError);
        auto &cfg = SettingCfg::getInstance();
        cfg.readSettingConfig();
        QCOMPARE(cfg.getSystemSettingCfg().mb_tcp_ip_addr, QString("127.0.0.1"));
        QCOMPARE(cfg.getSystemSettingCfg().mb_tcp_port, int(server.serverPort()));
        window.reset(new MainWindow);
    }
    void cleanup()
    {
        window.reset();
        peer.reset();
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
        QVERIFY(QMetaObject::invokeMethod(window.data(), "onReadVoltmeterAndAmmeterTimerOutTime"));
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
