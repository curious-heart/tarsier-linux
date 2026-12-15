#pragma once

#include <QMap>

// 沿用配置及手动输入窗口的边界。电流使用设备整数原值，单位待协议确认。
constexpr int MIN_TUBE_VOL = 55;
constexpr int MAX_TUBE_VOL = 90;
constexpr int DEF_TUBE_VOL = 70;
constexpr int MIN_TUBE_AMT = 500;
constexpr int MAX_TUBE_AMT = 8000;
constexpr int DEF_TUBE_AMT = 3000;
constexpr int MAX_EXPOSURE_DURA_STEP = 17;
constexpr int DEF_EXPOSURE_DURA_IDX = 3;

/** @brief DR 参数快照。配置存档位索引，界面显示秒，寄存器使用毫秒。 */
struct DrParameters
{
    int voltage;
    int current;
    int durationIndex;

    bool valid() const
    {
        return voltage >= MIN_TUBE_VOL && voltage <= MAX_TUBE_VOL
                && current >= MIN_TUBE_AMT && current <= MAX_TUBE_AMT
                && durationIndex >= 0 && durationIndex < MAX_EXPOSURE_DURA_STEP;
    }

    static const float seconds[MAX_EXPOSURE_DURA_STEP];

    /** 常规监测允许回读值四舍五入至 10 ms，无法匹配时返回 -1。 */
    static int monitoringIndex(quint16 milliseconds);

    /** 返回按地址升序排列的三个设定值，参数无效时返回空表。 */
    QMap<int, quint16> registerValues() const;

    /** 恢复时逐项精确核对完整回读，禁止使用常规监测的舍入规则。 */
    bool matchesRecovery(const QMap<int, quint16> &values) const;
};
