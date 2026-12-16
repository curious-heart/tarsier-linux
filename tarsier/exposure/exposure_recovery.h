#pragma once

#include <QMap>

class MyController;
class DrController;
struct SystemSettingCfg;

/** 在主线程同步管理工作目录下的未完成记录。调用方负责设备核对和图像处理。 */
namespace ExposureRecovery {
/** 即使记录损坏也视为未完成。 */
bool hasPending();
/** 无记录或当前接口配置与历史记录完全一致时返回 true，不能据此确认物理设备身份。 */
bool matches(const SystemSettingCfg &cfg);
/** 操作前原子提交记录，已有记录或写入失败时禁止继续操作。 */
bool markPending(const SystemSettingCfg &cfg);
/** 仅在上层确认可解除保护后调用。无记录视为成功，身份不符时保留记录。 */
bool clearPending(const SystemSettingCfg &cfg);

/** 与两个控制器同线程使用，借用其引用。上层负责人工确认、重连和总超时。 */
class ReadOnlyCheck
{
public:
    enum class Result {
        Unrelated, ReadingParameters, StatusError, Busy, ParameterError, Mismatch, Confirmed
    };

    ReadOnlyCheck(MyController &transport, DrController &dr);

    /** 原接口重连成功后调用。只允许一个在途读取，回复可能同步到达。 */
    void start(int station);
    /** 按编号接收当前会话回复。仅空闲时继续连读，完整回复按当前配置精确比较。 */
    Result processReply(const QMap<int, quint16> &values, quint64 id, const SystemSettingCfg &cfg);
    /** 超时或断线时作废编号，不重试、不写入。 */
    void cancel();

private:
    MyController &transport;
    DrController &dr;
    quint64 statusId = 0;
    quint64 parametersId = 0;
};
}
