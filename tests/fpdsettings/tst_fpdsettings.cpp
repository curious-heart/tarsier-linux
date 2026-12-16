#include <QtTest>
#include <QComboBox>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>

#include "fpdsetting.h"
#include "settingcfg.h"
#include "systemsetting.h"

class DetectorSettingsTest : public QObject
{
    Q_OBJECT
    QTemporaryDir sandbox;
    const QString originalDir = QDir::currentPath();

private slots:
    void initTestCase()
    {
        QVERIFY(sandbox.isValid());
        const QString xml = QFINDTESTDATA("../../tarsier/data/base.xml");
        const QString ini = QFINDTESTDATA("../../tarsier/data/settingCfg.ini");
        QVERIFY(QDir::setCurrent(sandbox.path()));
        QVERIFY(QDir().mkdir("data"));
        QVERIFY(QFile::copy(ini, "data/settingCfg.ini"));
        QCOMPARE(QSettings("data/settingCfg.ini", QSettings::IniFormat)
                         .value("Fpd/connectMedia").toString(), QString("Ethernet"));

        // Simulate a machine that still has an older detector list.
        QFile source(xml);
        QVERIFY(source.open(QIODevice::ReadOnly));
        QByteArray data = source.readAll();
        data.replace("<fpds>", "<fpds><fpd><fpdname>Mars1417V3</fpdname>"
                     "<fpdworkdir>work_dir/old</fpdworkdir><fpdtriggermode>AED</fpdtriggermode></fpd>");
        QFile copy("data/base.xml");
        QVERIFY(copy.open(QIODevice::WriteOnly));
        QCOMPARE(copy.write(data), qint64(data.size()));
    }

    void cleanupTestCase()
    {
        QVERIFY(QDir::setCurrent(originalDir));
    }

    void unconfiguredAndLegacy()
    {
        auto &cfg = SettingCfg::getInstance();
        QVERIFY(!cfg.currentFpdModel());
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "Mars1417V3");
        ini.setValue("Fpd/fpdWorkDir", "work_dir/old");
        ini.setValue("Fpd/trigger", 1);
        ini.sync();
        cfg.readSettingConfig();
        QVERIFY(!cfg.currentFpdModel());
        QVERIFY(cfg.getSystemSettingCfg().fpdWorkDir.isEmpty());
        QCOMPARE(cfg.getFpdSettingCfg().trigger, INVALID_TRIGGER_MODE);
        SystemSetting dialog;
        auto *names = dialog.findChild<QComboBox *>("fpdName");
        QVERIFY(names);
        QCOMPARE(names->currentIndex(), -1);
        QCOMPARE(names->count(), 3);
        QCOMPARE(names->findText("Mars1417V3"), -1);
        auto *accept = dialog.findChild<QPushButton *>("sysOk");
        QVERIFY(accept && !accept->isEnabled());
        cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), nullptr);
        ini.sync();
        QCOMPARE(ini.value("Fpd/fpdName").toString(), QString("Mars1417V3"));
    }

    void validateModelAndHistory()
    {
        auto &cfg = SettingCfg::getInstance();
        QVERIFY(!cfg.selectFpd("Other4343Z"));
        QVERIFY(!cfg.selectFpd("PZM3543Z-invalid"));
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("FpdHistorySettings/PZM4343Z/trigger", int(PZM_TRIGGER_MODE_HST));
        ini.sync();
        QVERIFY(cfg.selectFpd("4343Z"));
        QCOMPARE(cfg.getSystemSettingCfg().fpdName, QString("PZM4343Z"));
        QCOMPARE(cfg.getFpdSettingCfg().trigger, int(PZM_TRIGGER_MODE_AED));
        cfg.readSettingConfig();
    }

    void failedSwitchAndCancel()
    {
        auto &cfg = SettingCfg::getInstance();
        QVERIFY(cfg.selectFpd("PZM3543Z"));
        const auto *model = cfg.currentFpdModel();
        QVERIFY(!cfg.selectFpd("unknown"));
        QCOMPARE(cfg.currentFpdModel(), model);
        QCOMPARE(cfg.getSystemSettingCfg().fpdWorkDir, QString("work_dir/PZM3543Z"));
        QCOMPARE(cfg.getFpdSettingCfg().trigger, int(PZM_TRIGGER_MODE_AED));

        SystemSetting dialog;
        auto *names = dialog.findChild<QComboBox *>("fpdName");
        auto *sleep = dialog.findChild<QComboBox *>("sleepTime");
        auto *cancel = dialog.findChild<QPushButton *>("sysCancel");
        QVERIFY(names && sleep && cancel);
        dialog.show();
        names->setCurrentText("无");
        QVERIFY(!sleep->isEnabled());
        cancel->click();
        QVERIFY(!dialog.applySelection());
        dialog.show();
        QCOMPARE(names->currentText(), QString("PZM3543Z"));
        QCOMPARE(sleep->currentText(), QString("暂不支持"));
        dialog.reject();
    }

    void unsupportedPowerOptions()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("System/sleepTime", "10");
        ini.setValue("System/shutdownTime", "30");
        ini.setValue("System/hvCtrlIntfName", "NIC");
        ini.setValue("Fpd/fpdName", "None");
        ini.sync();
        auto &cfg = SettingCfg::getInstance();
        cfg.readSettingConfig();
        SystemSetting dialog;
        dialog.show();
        for (auto name : {"sleepTime", "shutdownTime"})
        {
            auto *box = dialog.findChild<QComboBox *>(name);
            QVERIFY(box && !box->isEnabled());
            QCOMPARE(box->count(), 1);
            QCOMPARE(box->currentText(), QString("暂不支持"));
        }
        dialog.findChild<QPushButton *>("sysOk")->click();
        QVERIFY(dialog.applySelection());
        cfg.confirmSelection();
        cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), &cfg.getFpdSettingCfg());
        ini.sync();
        QCOMPARE(ini.value("System/sleepTime").toString(), QString("10"));
        QCOMPARE(ini.value("System/shutdownTime").toString(), QString("30"));
    }

    void networkInterfaceName()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/interfaceName", "  enp3s0  ");
        ini.sync();
        SettingCfg cfg;
        QCOMPARE(cfg.getFpdSettingCfg().interfaceName, QString("enp3s0"));
        QVERIFY(cfg.selectFpd("PZM4343Z"));
        cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), &cfg.getFpdSettingCfg());
        ini.sync();
        QCOMPARE(ini.value("Fpd/interfaceName").toString(), QString("enp3s0"));
        ini.remove("Fpd/interfaceName");
        ini.sync();
        cfg.readSettingConfig();
        QVERIFY(cfg.getFpdSettingCfg().interfaceName.isEmpty());
    }

    void connectionMedia()
    {
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("Fpd/fpdName", "PZM4343Z");
        ini.setValue("Fpd/connectMedia", "unknown");
        ini.sync();
        SettingCfg cfg;
        QVERIFY(!cfg.currentFpdModel());
        QVERIFY(!cfg.selectFpd("3543Z"));
        QVERIFY(cfg.selectFpd("None"));
        cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), &cfg.getFpdSettingCfg());
        ini.sync();
        QCOMPARE(ini.value("Fpd/connectMedia").toString(), QString("unknown"));
        ini.setValue("Fpd/connectMedia", "Ethernet");
        ini.sync();
        cfg.readSettingConfig();
        QCOMPARE(cfg.getFpdSettingCfg().fpd_conn_media, IP_INTF_ETHERNET);
        QVERIFY(cfg.selectFpd("3543Z"));
        ini.setValue("Fpd/connectMedia", "Wi-Fi");
        ini.sync();
        cfg.readSettingConfig();
        QCOMPARE(cfg.getFpdSettingCfg().fpd_conn_media, IP_INTF_WIFI);
        ini.remove("Fpd/connectMedia");
        ini.sync();
        cfg.readSettingConfig();
        QCOMPARE(cfg.getFpdSettingCfg().fpd_conn_media, IP_INTF_ETHERNET);
        QVERIFY(cfg.selectFpd("3543Z"));
    }

    void malformedBaseAndSparseOptions()
    {
        QTemporaryDir isolated;
        QVERIFY(isolated.isValid());
        QVERIFY(QDir().mkdir(isolated.path() + "/data"));
        QVERIFY(QDir::setCurrent(isolated.path()));
        SettingCfg cfg;
        QVERIFY(!cfg.getExposureOptsCfg().isEmpty());
        QFile xml("data/base.xml");
        for (const auto &data : QList<QByteArray>{"<base>", "<base/>", "<base><exposure_opts><opt/></exposure_opts></base>"})
        {
            QVERIFY(xml.open(QIODevice::WriteOnly));
            QCOMPARE(xml.write(data), qint64(data.size()));
            xml.close();
            cfg.readBaseConfig();
            QVERIFY(!cfg.baseConfigValid());
            QVERIFY(!cfg.getExposureOptsCfg().isEmpty());
            QVERIFY(!cfg.selectFpd("4343Z"));
        }
        const QByteArray opt = "<opt><type>1</type><idx>7</idx><title>manual</title></opt>";
        const QByteArray data = "<base><fpds><fpd><fpdname>PZM4343Z</fpdname>"
                "<fpdworkdir>dir</fpdworkdir><fpdtriggermode>AED</fpdtriggermode>"
                "<host_ip>999.1.2.3</host_ip></fpd></fpds><exposure_opts>" + opt + opt + "</exposure_opts></base>";
        QVERIFY(xml.open(QIODevice::WriteOnly));
        QCOMPARE(xml.write(data), qint64(data.size()));
        xml.close();
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        ini.setValue("UserSettings/currExposureOpt", -1);
        ini.setValue("RtuSerial/exposureTimeIndex", MAX_EXPOSURE_DURA_STEP);
        ini.sync();
        cfg.readBaseConfig();
        cfg.readSettingConfig();
        QVERIFY(!cfg.selectFpd("4343Z"));
        QCOMPARE(cfg.getExposureOptsCfg().size(), 1);
        QVERIFY(cfg.baseConfigValid());
        QCOMPARE(cfg.getSystemSettingCfg().currExposureOpt, -1);
        QCOMPARE(cfg.getSystemSettingCfg().exposureTimeIndex, DEF_EXPOSURE_DURA_IDX);
        QVERIFY(QDir::setCurrent(sandbox.path()));
    }

    void unavailableInterface()
    {
        auto &cfg = SettingCfg::getInstance();
        QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
        const QString missing = "missing-test-port";
        ini.setValue("System/hvCtrlIntfName", missing);
        ini.setValue("Fpd/fpdName", "None");
        ini.sync();
        cfg.readSettingConfig();
        SystemSetting dialog;
        auto *port = dialog.findChild<QComboBox *>("hvCtrlIntf");
        auto *ok = dialog.findChild<QPushButton *>("sysOk");
        QVERIFY(port && ok);
        dialog.show();
        QCOMPARE(port->currentIndex(), -1);
        QVERIFY(!ok->isEnabled());
        QVERIFY(port->placeholderText().contains(missing));
        port->setCurrentText("NIC");
        QVERIFY(ok->isEnabled());
        dialog.reject();
        dialog.show();
        QCOMPARE(port->currentIndex(), -1);
        QCOMPARE(cfg.getSystemSettingCfg().hvCtrlIntfName, missing);
        ini.sync();
        QCOMPARE(ini.value("System/hvCtrlIntfName").toString(), missing);
        dialog.reject();
    }

    void switchAndReload()
    {
        auto &cfg = SettingCfg::getInstance();
        SystemSetting system;
        auto *port = system.findChild<QComboBox *>("hvCtrlIntf");
        QVERIFY(port);
        port->setCurrentText("NIC");
        FpdSetting detector;
        auto *names = system.findChild<QComboBox *>("fpdName");
        auto *accept = system.findChild<QPushButton *>("sysOk");
        auto *trigger = detector.findChild<QComboBox *>("trigger");
        QVERIFY(names && accept && trigger);
        for (const QString &name : QStringList{"PZM4343Z", "PZM3543Z", "无", "PZM4343Z"})
        {
            names->setCurrentText(name);
            QVERIFY(accept->isEnabled());
            accept->click();
            QVERIFY(system.applySelection());
            cfg.writeSettingConfig(&cfg.getSystemSettingCfg(), &cfg.getFpdSettingCfg());
            cfg.readSettingConfig();
            detector.updateTriggerMode();
            const auto *model = cfg.currentFpdModel();
            QVERIFY(model);
            if (name == "无")
            {
                QCOMPARE(model->sid, FPD_SID_NONE);
                QVERIFY(cfg.getSystemSettingCfg().fpdWorkDir.isEmpty());
                QCOMPARE(cfg.getFpdSettingCfg().trigger, INVALID_TRIGGER_MODE);
                QCOMPARE(trigger->count(), 0);
                QVERIFY(!trigger->isEnabled());
            }
            else
            {
                QCOMPARE(model->configName(), name);
                QCOMPARE(cfg.getSystemSettingCfg().fpdWorkDir, "work_dir/" + name);
                QVERIFY(!model->host_ip.isEmpty());
                QCOMPARE(trigger->currentText(), QString("AED"));
                QCOMPARE(trigger->currentData().toInt(), int(PZM_TRIGGER_MODE_AED));
                QCOMPARE(trigger->count(), 1);
                auto *save = detector.findChild<QPushButton *>("ok");
                QVERIFY(save && save->isEnabled());
                save->click();
                QSettings ini("data/settingCfg.ini", QSettings::IniFormat);
                QCOMPARE(ini.value("FpdHistorySettings/" + name + "/trigger").toInt(), int(PZM_TRIGGER_MODE_AED));
            }
        }
    }
};

QTEST_MAIN(DetectorSettingsTest)
#include "tst_fpdsettings.moc"
