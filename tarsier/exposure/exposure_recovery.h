#pragma once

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
}
