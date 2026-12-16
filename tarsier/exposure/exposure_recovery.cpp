#include "exposure_recovery.h"
#include "../settingcfg.h"
#include "../mycontroller.h"
#include "../dr/dr_controller.h"
#include "../dr/dr_parameters.h"
#include "../dr/dr_registers.h"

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

ReadOnlyCheck::ReadOnlyCheck(MyController &transport, DrController &dr)
    : transport(transport), dr(dr)
{
}

void ReadOnlyCheck::start(int station)
{
    if (statusId || parametersId)
        return;
    statusId = dr.nextRequestId();
    transport.readData(ExposureStatus, 1, station, statusId);
}

ReadOnlyCheck::Result ReadOnlyCheck::processReply(const QMap<int, quint16> &values, quint64 id,
                                                  const SystemSettingCfg &cfg)
{
    if (!id)
        return Result::Unrelated;
    if (id == statusId)
    {
        statusId = 0;
        if (values.size() != 1 || !values.contains(ExposureStatus))
            return Result::StatusError;
        if (values.value(ExposureStatus) != 0)
            return Result::Busy;

        // 先登记编号，避免同步回复丢失。两次读取共用上层原有期限。
        parametersId = dr.nextRequestId();
        transport.readData(VoltSet, 3, cfg.serverAddress, parametersId);
        return Result::ReadingParameters;
    }
    if (id != parametersId)
        return Result::Unrelated;

    parametersId = 0;
    // 缺项时仍须重新核对，只有完整但不一致的回复才允许人工同步。
    if (values.size() != 3 || !values.contains(VoltSet) || !values.contains(FilamentSet)
            || !values.contains(ExposureTime))
        return Result::ParameterError;
    const DrParameters expected{cfg.tubeVol, cfg.tubeAmt, cfg.exposureTimeIndex};
    return expected.matchesRecovery(values) ? Result::Confirmed : Result::Mismatch;
}

void ReadOnlyCheck::cancel()
{
    statusId = parametersId = 0;
}
}
