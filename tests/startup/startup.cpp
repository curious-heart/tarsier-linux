// 只在隔离测试进程内加载。通过正式 UI 操作，不替换 main、配置或设备接口。
#include <QtWidgets>

namespace {
void check(bool ok, const char *detail)
{
    if (!ok)
        qFatal("启动检查失败：%s", detail);
}

template<class T>
T *child(QWidget *parent, const char *name)
{
    auto *widget = parent ? parent->findChild<T *>(name) : nullptr;
    check(widget != nullptr, name);
    return widget;
}

void run()
{
    const auto scenario = qgetenv("STARTUP_CASE");
    check(QDir::currentPath() == QCoreApplication::applicationDirPath(), "运行目录");
    check(qgetenv("QT_IM_MODULE") == (scenario == "restart" ? "compose" : "qtvirtualkeyboard"),
          "输入法");
    QMainWindow *window = nullptr;
    for (auto *widget : QApplication::topLevelWidgets())
        if (widget->isVisible() && widget->inherits("MainWindow"))
            window = qobject_cast<QMainWindow *>(widget);
    check(window && !QApplication::activeModalWidget(), "主窗口");
    check(!child<QPushButton>(window, "exposure")->isEnabled(), "无设备时曝光应禁用");
    // 重启时等待隔离回环端口拒绝连接，主窗口随后恢复设置入口。
    if (scenario == "restart" && !child<QPushButton>(window, "systemSetting")->isEnabled())
    {
        QTimer::singleShot(20, run);
        return;
    }
    const auto status = window->statusBar()->currentMessage();
    if (scenario == "broken")
        check(status.contains("base.xml"), "基础配置错误提示");
    else if (scenario == "missing")
        check(status.contains("COM3"), "失效接口提示");
    else
    {
        const bool restart = scenario == "restart";
        if (restart)
            check(status.contains("127.0.0.1"), "回环连接错误提示");
        if (!restart)
            check(status.contains("未选择下位机接口"), "首次启动提示");
        QTimer::singleShot(0, [restart] {
            auto *dialog = QApplication::activeModalWidget();
            auto *port = child<QComboBox>(dialog, "hvCtrlIntf");
            auto *fpd = child<QComboBox>(dialog, "fpdName");
            auto *ok = child<QPushButton>(dialog, "sysOk");
            if (restart)
            {
                check(port->currentText() == "NIC" && fpd->currentText() == "无", "重启回显");
                child<QPushButton>(dialog, "sysCancel")->click();
                return;
            }
            check(port->currentIndex() < 0 && fpd->currentIndex() < 0 && !ok->isEnabled(), "待选状态");
            port->setCurrentText("NIC");
            fpd->setCurrentText("无");
            check(ok->isEnabled(), "确认设置");
            ok->click();
        });
        child<QPushButton>(window, "systemSetting")->click();
        QSettings settings("data/settingCfg.ini", QSettings::IniFormat);
        settings.sync();
        check(settings.status() == QSettings::NoError
              && settings.value("System/hvCtrlIntfName") == "NIC"
              && settings.value("Fpd/fpdName") == "None", "配置持久化");
    }
    auto *quit = child<QPushButton>(window, "exitSystem");
    QTimer::singleShot(0, [] {
        child<QPushButton>(QApplication::activeModalWidget(), "exitCancel")->click();
    });
    quit->click();
    check(window->isVisible(), "取消退出");
    QTimer::singleShot(0, [] {
        child<QPushButton>(QApplication::activeModalWidget(), "exitOk")->click();
    });
    quit->click();
    check(!window->isVisible(), "确认退出");
    QFile passed("passed-" + scenario);
    check(passed.open(QIODevice::WriteOnly), "结果标记");
}

void schedule()
{
    QTimer::singleShot(0, run);
}
}
Q_COREAPP_STARTUP_FUNCTION(schedule)
