#pragma once

#include <QObject>
#include <QMap>
#include <QTimer>
#include <functional>

class MyController;
struct DrParameters;

/**
 * @brief DR 参数同步和常规监测。与 MyController 在同一线程使用，不依赖窗口或配置单例。
 * 读取结果经 MyController::readDataFinished 返回。上层过滤会话和业务状态后，
 * 仅把无编号的后台回复交给 processMonitoringReply，按实际返回的字段更新。
 */
class DrController : public QObject
{
    Q_OBJECT
public:
    explicit DrController(MyController &transport);

    /** 所有关键请求共用同一编号序列，重连不重置，0 留给普通后台读。 */
    quint64 nextRequestId();

    /**
     * @brief 按地址升序提交整批参数。上层先核对设备状态并暂停常规监测。
     * @return false 表示参数无效或已有批次在途。true 表示已受理，
     *         同步结果由信号报告，可能在本函数返回前发出。
     */
    bool synchronizeParameters(const DrParameters &parameters, int station);
    bool parameterSyncActive() const { return !pendingWrites.isEmpty(); }
    /** 由上层在设备状态仍有效时转交写回复，忽略无关、过期及重复回复。 */
    void processParameterReply(int address, bool success, quint64 requestId);
    /** 断开或退出时作废当前批次，不重放写入，也不发出完成信号。 */
    void cancelParameterSync();

    /**
     * @brief 启动常规监测并立即读取一次电量。每次轮询调用 station 获取当前站号。
     * 供给站号的函数须在监测期间有效。调用前由上层确认设备空闲且参数已同步。
     */
    void startMonitoring(std::function<int()> station, bool rangeActive);
    /** 范围指示操作后按需启动，重复调用不重置正在运行的周期。 */
    void startRangeMonitoring();
    /** 仅停止后续轮询。在途的时间回读由上层按请求编号作废。 */
    void stopMonitoring();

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
    void parameterSyncStarted();
    /** 已收到全部匹配的写回显。设备实际输出和操作许可仍由上层判断。 */
    void parameterSyncSucceeded();
    void parameterSyncFailed();
    /** 电压和电流请求提交后，通知上层按当前状态决定是否追加同一站号的时间读取。 */
    void durationReadDue(int station);
    void stateRead(DeviceState state);
    void voltageRead(quint16 value);
    void currentRead(quint16 value); // 原始整数，物理单位及倍率待协议确认。
    void rangeStatusRead(bool active);
    void batteryLevelRead(int percent);
    void batteryVoltageRead(quint16 voltage);
    /** 兼容旧通信参数回读。0 表示不更新该项。 */
    void communicationSettingsRead(quint16 baudRate, quint16 station);

private:
    void failParameterSync();
    MyController &transport;
    quint64 lastRequestId = 0;
    QMap<int, quint64> pendingWrites;
    QTimer parameterDeadline{this};
    std::function<int()> currentStation;
    QTimer rangeTimer{this};
    QTimer metersTimer{this};
    QTimer batteryTimer{this};
    QTimer stateTimer{this};
};
