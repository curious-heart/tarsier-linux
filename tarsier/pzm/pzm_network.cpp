#include "pzm_fpd.h"
#include "settingcfg.h"

bool CPZM_Fpd::pzm_ip_set_ok()
{
    // 保留原接口，返回最近一次连接前的校验结果。
    return m_fpd_used_if_idx > 0;
}

bool CPZM_Fpd::checkNetwork(ip_intf_type_t media)
{
    m_fpd_used_if_idx = -1;
    const auto fail = [this](const QString &message) {
        emit fpdErrorOccurred(message);
        return false;
    };
    if (media != IP_INTF_WIFI && media != IP_INTF_ETHERNET)
        return fail(tr("请检查探测器连接介质 connectMedia。"));

    const QString name = SettingCfg::getInstance().getFpdSettingCfg().interfaceName;
    const QString ip = m_model_info->host_ip;
    const auto type = media == IP_INTF_WIFI ? QNetworkInterface::Wifi : QNetworkInterface::Ethernet;
    const QString medium = media == IP_INTF_WIFI ? "Wi-Fi" : "Ethernet";
    const auto interfaces = fpdNetworkInterfaces();
    const FpdNetworkInterface *match = nullptr;
    bool foundType = false;
    bool foundLink = false;
    for (const auto &iface : interfaces)
    {
        if (!name.isEmpty() && iface.name != name)
            continue;
        if (iface.index <= 0 || iface.flags.testFlag(QNetworkInterface::IsLoopBack)
                || iface.type != type)
        {
            if (!name.isEmpty())
                return fail(tr("网卡 %1 不是有效的 %2 接口，请检查 interfaceName。").arg(name, medium));
            continue;
        }
        foundType = true;
        if (!iface.flags.testFlag(QNetworkInterface::IsUp)
                || !iface.flags.testFlag(QNetworkInterface::IsRunning))
            continue;
        foundLink = true;
        if (!iface.ipv4.contains(ip))
            continue;
        if (match)
            return fail(tr("多张 %1 网卡具有 %2，请在 [Fpd] 中指定 interfaceName。").arg(medium, ip));
        match = &iface;
    }

    if (!name.isEmpty() && !foundType)
        return fail(tr("找不到指定网卡 %1，请检查 interfaceName。").arg(name));
    const QString target = name.isEmpty() ? medium : name;
    if (!foundType)
        return fail(tr("未找到 %1 网卡，请检查 connectMedia。").arg(medium));
    if (!foundLink)
        return fail(tr("网卡 %1 未启用或链路未连接，请检查网络后重试。").arg(target));
    if (!match)
        return fail(tr("请先在系统中为 %1 网卡配置静态 IPv4 地址 %2，再重试。").arg(target, ip));

    m_fpd_used_if_idx = match->index;
    return true;
}
