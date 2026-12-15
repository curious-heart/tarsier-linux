#include "mainwindow.h"
#include "runtimepaths.h"
#include <QMessageBox>

#include <QApplication>

#include "thirdpart/qtsingleapplication.h"
#include "logger.h"

int main(int argc, char *argv[])
{
    int ret;
    if (!qEnvironmentVariableIsSet("QT_IM_MODULE"))
        qputenv("QT_IM_MODULE", QByteArray("qtvirtualkeyboard"));
    //qputenv("QT_DEBUG_PLUGINS", "1");

    if(QT_VERSION>=QT_VERSION_CHECK(5,6,0))
            QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

    QtSingleApplication a(argc, argv);

    if(a.isRunning())
    {
        return !a.sendMessage("已经有一个实例在运行中");
    }

    if (!setRuntimeDirectory())
    {
        QMessageBox::critical(nullptr, "Tarsier",
                              QObject::tr("无法进入程序运行目录：%1").arg(a.applicationDirPath()));
        return 1;
    }
    QThread th;
    start_log_thread(th);

    {
        MainWindow w;
        w.show();
        ret = a.exec();
    }
    end_log_thread(th);
    return ret;
}
