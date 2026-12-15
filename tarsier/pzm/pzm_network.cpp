#include "pzm_fpd.h"
#include "settingcfg.h"

bool CPZM_Fpd::pzm_ip_set_ok()
{
    // 保留原接口，返回最近一次连接前的校验结果。
    return m_fpd_used_if_idx > 0;
}

// 每次连接重新枚举本机接口。指定名称时不回退到其他网卡，未指定时要求唯一匹配。
// 这里只核对介质、链路和本机 IPv4。COM_Open(nullptr) 未绑定接口，实际出口取决于 SDK 和路由。
bool CPZM_Fpd::checkNetwork(ip_intf_type_t media)
{
    m_fpd_used_if_idx = -1;
    m_networkCheckSummary.clear();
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

    // 指定名称仅限制候选接口。其他介质、虚拟接口上的同址仍可能影响路由。
    QStringList duplicates;
    for (const auto &iface : interfaces)
        if (iface.index != match->index && iface.flags.testFlag(QNetworkInterface::IsUp)
                && iface.ipv4.contains(ip))
            duplicates.append(iface.name);

    m_fpd_used_if_idx = match->index;
    m_networkCheckSummary = tr("连接前校验通过：%1（%2，索引 %3），本机 IPv4 %4。")
            .arg(match->name, medium).arg(match->index).arg(ip);
    if (!duplicates.isEmpty())
        m_networkCheckSummary += tr("\n其他已启用接口也配置了该地址：%1。请核对路由。")
                .arg(duplicates.join("、"));
    m_networkCheckSummary += tr("\nSDK 实际通信接口需单独核实。");
    return true;
}
