#include "exposure_recovery.h"
#include "../settingcfg.h"

#include <QCryptographicHash>
#include <QFile>
#include <QSaveFile>

namespace {
const QString pendingPath = QStringLiteral("data/.exposure-pending");

QByteArray controllerIdentity(const SystemSettingCfg &cfg)
{
    // 历史格式按接口原文拼接，串口短名与系统路径不能互换。
    QString endpoint = cfg.hvCtrlIntfName;
    if (endpoint == gs_hvCtrlIntfName_NIC)
        endpoint += "/" + cfg.mb_tcp_ip_addr + "/" + QString::number(cfg.mb_tcp_port);
    endpoint += "/" + QString::number(cfg.serverAddress);
    return QCryptographicHash::hash(endpoint.toUtf8(), QCryptographicHash::Sha256).toHex();
}
}

namespace ExposureRecovery {
bool hasPending()
{
    return QFile::exists(pendingPath);
}

bool matches(const SystemSettingCfg &cfg)
{
    QFile file(pendingPath);
    const auto identity = controllerIdentity(cfg);
    return !file.exists() || (file.open(QIODevice::ReadOnly) && file.size() == identity.size()
                              && file.readAll() == identity);
}

bool clearPending(const SystemSettingCfg &cfg)
{
    return !hasPending() || (matches(cfg) && QFile::remove(pendingPath));
}

bool markPending(const SystemSettingCfg &cfg)
{
    if (hasPending())
        return false;
    QSaveFile file(pendingPath);
    const auto identity = controllerIdentity(cfg);
    return file.open(QIODevice::WriteOnly) && file.write(identity) == identity.size() && file.commit();
}
}
