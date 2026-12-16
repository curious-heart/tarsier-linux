#include "offline_devices.h"
#include "pzm/pzm_fpd.h"
#include <QDir>

bool initOk = true, disconnectOk = true, rejectAed = false, captureDirectoryOk = true;
int acquisitions = 0;
int networkChecks = 0, detectorConstructions = 0;
bool allowRaw = true, allowTiff = true;

// 只提供主窗口用到的接口。禁止执行外部命令和实际设备操作。
extern "C" int __wrap_system(const char *) { qFatal("离线测试禁止执行系统命令"); }
QString common_tool_get_curr_dt_str() { return {}; }
QString common_tool_get_curr_date_str() { return "offline"; }

bool mkpth_if_not_exists(QString &path)
{
    const auto relative = QDir::current().relativeFilePath(QDir(path).absolutePath());
    return captureDirectoryOk && relative.startsWith("captures/offline")
            && (relative.endsWith("/aof") ? allowRaw : allowTiff) && QDir().mkpath(path);
}
QList<FpdNetworkInterface> testInterfaces = {
    {1, "eth0", QNetworkInterface::Ethernet, QNetworkInterface::IsUp | QNetworkInterface::IsRunning,
     {"192.168.11.252"}}
};

QList<FpdNetworkInterface> fpdNetworkInterfaces()
{
    ++networkChecks;
    return testInterfaces;
}

CPZM_Fpd::CPZM_Fpd(QObject *parent, fpd_model_info_t *model, ip_intf_type_t) : QObject(parent)
{
    ++detectorConstructions;
    m_model_info = model;
}
CPZM_Fpd::~CPZM_Fpd() = default;
bool CPZM_Fpd::pzm_fpd_obj_init_ok() { return initOk; }
bool CPZM_Fpd::connect_to_fpd(fpd_model_info_t *model, ip_intf_type_t media)
{
    m_lib_loaded = model == m_model_info && checkNetwork(media);
    return m_lib_loaded;
}
bool CPZM_Fpd::disconnect_from_fpd(fpd_model_info_t *)
{
    m_lib_loaded = false;
    return disconnectOk;
}
bool CPZM_Fpd::start_aed_acquiring() { ++acquisitions; return !rejectAed; }
