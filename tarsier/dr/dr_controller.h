#pragma once

#include <QObject>
#include <QMap>
#include <QTimer>
#include <functional>

class MyController;
struct DrParameters;

/**
 * @brief DR 参数同步和常规监测。与 MyController 在同一线程使用，不依赖窗口或配置单例。
 * 复用入口见 MainWindow::bindDrController。构造时自动监听传输层断开通知。
 * 上层先连接业务信号，再启动通信。写回复核对设备状态后转交 processParameterReply。
 * 读回复先分流恢复和操作请求，剩余回复交给 processMonitoringReply。
 * 传输层 MyController 仍从 SettingCfg 获取连接配置，业务层只接收参数和站号。
 */
class DrController : public QObject
{
    Q_OBJECT
public:
    /** transport 同时作为 QObject 父对象。与传输层在同一有事件循环的线程创建和使用。 */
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
    /** 写入或回读失败时撤销批次、停止监测，再通知上层处理断开与恢复。 */
    void rejectParameters();
    /** 失败或中断标记跨越断开通知，下一批参数受理时清除。 */
    bool hasParameterFailure() const { return parameterFailure; }

    /**
     * @brief 启动常规监测并立即读取一次电量。每次轮询调用 station 获取当前站号。
     * 供给站号的函数须在监测期间有效。调用前由上层确认设备空闲且参数已同步。
     */
    void startMonitoring(std::function<int()> station, bool rangeActive);
    /** 提交范围指示请求并启动状态回读，实际显示以 rangeStatusRead 为准。 */
    void setRangeIndicator(int station, bool active);
    /** 范围指示操作后按需启动，重复调用不重置正在运行的周期。 */
    void startRangeMonitoring();
    /** 暂停轮询并作废在途时间回读。断开前仍需等待其回复才能再读同一地址。 */
    void stopMonitoring();

    void readState(int station);
    void readMeters(int station);
    void readRangeStatus(int station);
    void readBatteryLevel(int station);

    /** 先登记编号再提交，同一会话最多保留一个在途的时间请求。 */
    void readDuration(int station);
    void invalidateDurationRead();
    /**
     * @brief 解析后台读数及带编号的时间回读。过期编号、无编号的时间值均忽略。
     * @param acceptReadings 上层允许更新监测结果时为 true。暂停时仍须消费在途回复。
     */
    void processMonitoringReply(const QMap<int, quint16> &values, quint64 requestId, bool acceptReadings);

    enum class DeviceState { Normal, HighTemperature, LowTemperature, InternalError, LowVoltage, Unknown };
    Q_ENUM(DeviceState)

signals:
    void parameterSyncStarted();
    /** 已收到全部匹配的写回显。设备实际输出和操作许可仍由上层判断。 */
    void parameterSyncSucceeded();
    void parameterSyncFailed();
    /** 电压和电流请求提交后，通知上层按当前状态决定是否追加同一站号的时间读取。 */
    void durationReadDue(int station);
    /** 原始毫秒数用于显示，匹配后的档位用于同步本地配置。 */
    void durationRead(quint16 milliseconds, int index);
    /** 保留未匹配的原值供上层记录，失败处理仍走 parameterSyncFailed。 */
    void durationUnmatched(quint16 milliseconds);
    void stateRead(DeviceState state);
    void voltageRead(quint16 value);
    void currentRead(quint16 value); // 原始整数，物理单位及倍率待协议确认。
    void rangeStatusRead(bool active);
    void batteryLevelRead(int percent);
    void batteryVoltageRead(quint16 voltage);
    /** 兼容旧通信参数回读。0 表示不更新该项。 */
    void communicationSettingsRead(quint16 baudRate, quint16 station);

private:
    bool takeDurationReply(quint64 requestId);
    void failParameterSync();
    void endSession();
    bool parameterFailure = false;
    quint64 durationReadId = 0;
    bool discardDuration = false;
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
