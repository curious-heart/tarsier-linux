#include <QtTest>
#include "fpdmodels.h"
#include "runtimepaths.h"
#include "pzm/pzm_api.h"

class TestPzmApi : public QObject
{
    Q_OBJECT

private slots:
    void loadSdk_data()
    {
        QTest::addColumn<QString>("model");
        QTest::newRow("4343Z") << QStringLiteral("PZM4343Z");
        QTest::newRow("3543Z") << QStringLiteral("PZM3543Z");
    }

    void loadSdk()
    {
        QFETCH(QString, model);
        CFpdModels models;
        const auto *info = models.get_fpd_minfo_from_name(model);
        QVERIFY(info);
        QDir app;
        if (qEnvironmentVariableIsSet("TARSIER_TEST_DEPLOYED"))
        {
            // 从其他工作目录启动时也必须加载可执行文件旁的部署副本。
            QVERIFY(setRuntimeDirectory());
            app = QDir::current();
            QCOMPARE(app.absolutePath(), QCoreApplication::applicationDirPath());
            QVERIFY(app.exists("data/base.xml"));
            QVERIFY(app.exists("data/settingCfg.ini"));
        }
        else
        {
            const QString root = QFINDTESTDATA("../../tarsier");
            QVERIFY(!root.isEmpty());
            app = QDir(root);
        }
        QCOMPARE(info->cfg_file_pth, QStringLiteral("pzm/sdk_4.4.1"));
        QCOMPARE(info->api_lib_pfn, info->cfg_file_pth + "/ComApi/x64/libComApi.so.1");
        QVERIFY(QFileInfo(app.filePath(info->cfg_file_pth + "/PCConfig.ini")).isReadable());

        // 只检查地址，不调用任何 SDK 函数。
        QLibrary library(app.absoluteFilePath(info->api_lib_pfn));
        QVERIFY2(library.load(), qPrintable(library.errorString()));
        PzmApi api;
        QString error;
        QVERIFY2(api.resolve(library, error), qPrintable(error));
        QVERIFY(api.fn_COM_Init && api.fn_COM_Uninit);
        QVERIFY(api.fn_COM_DownLoadFPZMTpl && api.fn_COM_SetAllTpl);
        QVERIFY2(library.unload(), qPrintable(library.errorString()));
        QVERIFY(!library.isLoaded());
    }

    void missingSymbol()
    {
        QLibrary library("libm.so.6");
        QVERIFY2(library.load(), qPrintable(library.errorString()));
        PzmApi api;
        QString error;
        QVERIFY(!api.resolve(library, error));
        QVERIFY2(error.contains("COM_AedAcq"), qPrintable(error));
        QVERIFY(error.contains(library.fileName()));
        QVERIFY(library.unload());
    }
};

QTEST_GUILESS_MAIN(TestPzmApi)
#include "tst_pzmapi.moc"
