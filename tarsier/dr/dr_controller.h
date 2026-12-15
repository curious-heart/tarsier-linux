#pragma once

#include <QObject>
#include <QMap>

class MyController;

/**
 * @brief DR 常规监测。与 MyController 在同一线程使用，不依赖窗口或配置单例。
 * 读取结果经 MyController::readDataFinished 返回。上层过滤会话和业务状态后，
 * 仅把无编号的后台回复交给 processMonitoringReply，按实际返回的字段更新。
 */
class DrController : public QObject
{
    Q_OBJECT
public:
    explicit DrController(MyController &transport);

    void readState(int station);
    void readMeters(int station);
    void readRangeStatus(int station);
    void readBatteryLevel(int station);

    /** 时间回读必须单独编号，供上层在编辑参数或开始操作后丢弃过期回复。 */
    void readDuration(int station, quint64 requestId);
    void processMonitoringReply(const QMap<int, quint16> &values);

    enum class DeviceState { Normal, HighTemperature, LowTemperature, InternalError, LowVoltage, Unknown };
    Q_ENUM(DeviceState)

signals:
    void stateRead(DeviceState state);
    void voltageRead(quint16 value);
    void currentRead(quint16 value); // 原始整数，物理单位及倍率待协议确认。
    void rangeStatusRead(bool active);
    void batteryLevelRead(int percent);
    void batteryVoltageRead(quint16 voltage);
    /** 兼容旧通信参数回读。0 表示不更新该项。 */
    void communicationSettingsRead(quint16 baudRate, quint16 station);

private:
    MyController &transport;
};
