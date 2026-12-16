#include "dr_controller.h"
#include "dr_registers.h"
#include "dr_parameters.h"
#include "../mycontroller.h"
#include <utility>

namespace {
DrController::DeviceState decodeState(quint16 value)
{
    using Status = DrController::DeviceState;
    switch (value)
    {
    case 0: return Status::Normal;
    case 1: return Status::HighTemperature;
    case 2: return Status::LowTemperature;
    case 3: return Status::InternalError;
    case 4: return Status::LowVoltage;
    default: return Status::Unknown;
    }
}

// 仅用于收到电池电压的兼容路径。沿用六节电池的分段线性插值和整数截断。
int batteryPercent(int voltage)
{
    struct Point { int cellVoltage; int percent; };
    static const Point curve[] = {
        {2500, 0}, {3500, 5}, {3680, 10}, {3700, 15}, {3730, 20}, {3770, 30},
        {3790, 40}, {3820, 50}, {3870, 60}, {3930, 70}, {4000, 80}, {4080, 90}, {4200, 100}
    };
    Point previous = curve[0];
    if (voltage <= previous.cellVoltage * 6)
        return previous.percent;
    for (const auto &point : curve)
    {
        if (voltage < point.cellVoltage * 6)
            return previous.percent + (voltage - previous.cellVoltage * 6)
                    * (point.percent - previous.percent) / ((point.cellVoltage - previous.cellVoltage) * 6);
        previous = point;
    }
    return previous.percent;
}
}

DrController::DrController(MyController &client) : QObject(&client), transport(client)
{
    // 先清理 DR 会话，再由上层处理界面、重连和未完成记录。断开过程中不再请求断开。
    connect(&transport, &MyController::modbusStateChanged, this, [this](int state) {
        if (state == Disconnecting || state == Disconnected || state == ConnectError)
            endSession();
    });

    parameterDeadline.setObjectName("parameterDeadline");
    parameterDeadline.setSingleShot(true);
    parameterDeadline.setInterval(30000);
    connect(&parameterDeadline, &QTimer::timeout, this, &DrController::failParameterSync);

    rangeTimer.setObjectName("drRangeTimer");
    metersTimer.setObjectName("drMetersTimer");
    batteryTimer.setObjectName("drBatteryTimer");
    stateTimer.setObjectName("drStateTimer");

    connect(&rangeTimer, &QTimer::timeout, this, [this] {
        if (rangeTimer.isActive())
            readRangeStatus(currentStation());
    });
    connect(&metersTimer, &QTimer::timeout, this, [this] {
        if (!metersTimer.isActive())
            return;
        const int station = currentStation();
        readMeters(station);
        // 传输层可能同步报告断开，此时不能追加时间读取。
        if (metersTimer.isActive())
            emit durationReadDue(station);
    });
    connect(&batteryTimer, &QTimer::timeout, this, [this] {
        if (batteryTimer.isActive())
            readBatteryLevel(currentStation());
    });
    connect(&stateTimer, &QTimer::timeout, this, [this] {
        if (stateTimer.isActive())
            readState(currentStation());
    });
}

quint64 DrController::nextRequestId()
{
    if (++lastRequestId == 0)
        ++lastRequestId;
    return lastRequestId;
}

bool DrController::synchronizeParameters(const DrParameters &parameters, int station)
{
    if (parameterSyncActive() || station < 1 || station > 247 || !parameters.valid())
        return false;

    // 首次写入可能同步完成。先登记全部编号，避免误把第一项当成整批完成。
    const auto values = parameters.registerValues();
    QMap<int, quint64> batch;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        batch.insert(it.key(), nextRequestId());
    parameterFailure = false;
    pendingWrites = batch;
    parameterDeadline.start();
    emit parameterSyncStarted();

    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        // 槽函数可能同步取消或替换批次。旧调用栈不能借用新编号继续写入。
        const auto id = batch.value(it.key());
        if (pendingWrites.value(it.key()) != id)
            break;
        if (!transport.writeData(it.key(), 1, station, {it.value()}, id))
        {
            if (pendingWrites.value(it.key()) == id)
                failParameterSync();
            break;
        }
    }
    return true;
}

void DrController::processParameterReply(int address, bool success, quint64 requestId)
{
    if (!requestId || pendingWrites.value(address) != requestId)
        return;
    if (!success)
    {
        failParameterSync();
        return;
    }
    pendingWrites.remove(address);
    if (pendingWrites.isEmpty())
    {
        parameterDeadline.stop();
        emit parameterSyncSucceeded();
    }
}

void DrController::cancelParameterSync()
{
    parameterDeadline.stop();
    pendingWrites.clear();
}

void DrController::failParameterSync()
{
    if (!parameterSyncActive())
        return;
    rejectParameters();
}

void DrController::rejectParameters()
{
    parameterFailure = true;
    cancelParameterSync();
    stopMonitoring();
    emit parameterSyncFailed();
}

void DrController::endSession()
{
    // Disconnecting 和 Disconnected 可能连续到达，第二次清理不能抹去首次中断原因。
    if (parameterSyncActive())
        parameterFailure = true;
    cancelParameterSync();
    stopMonitoring();
    // 旧会话不会再交付有效回复，新连接可以立即读取。全局请求编号不回退。
    durationReadId = 0;
    discardDuration = false;
}

void DrController::startMonitoring(std::function<int()> station, bool rangeActive)
{
    if (!station)
    {
        stopMonitoring();
        return;
    }
    currentStation = std::move(station);
    metersTimer.start(1000);
    batteryTimer.start(60000);
    stateTimer.start(1000);
    if (rangeActive)
        rangeTimer.start(1000);
    // 首次读取放在最后，避免同步断开后又启动定时器。
    readBatteryLevel(currentStation());
}

void DrController::setRangeIndicator(int station, bool active)
{
    transport.writeData(RangeIndicationStart, 1, station, {quint16(active)});
    startRangeMonitoring();
}

void DrController::startRangeMonitoring()
{
    if (metersTimer.isActive() && !rangeTimer.isActive())
        rangeTimer.start(1000);
}

void DrController::stopMonitoring()
{
    invalidateDurationRead();
    rangeTimer.stop();
    metersTimer.stop();
    batteryTimer.stop();
    stateTimer.stop();
    currentStation = {};
}

void DrController::readState(int station)
{
    transport.readData(State, 1, station);
}

void DrController::readMeters(int station)
{
    transport.readData(Voltmeter, 2, station);
}

void DrController::readRangeStatus(int station)
{
    transport.readData(RangeIndicationStatus, 1, station);
}

void DrController::readBatteryLevel(int station)
{
    // 常规轮询直接读取下位机计算的百分比，不额外查询电压。
    transport.readData(BatteryLevel, 1, station);
}

void DrController::readDuration(int station)
{
    if (durationReadId)
        return;
    durationReadId = nextRequestId();
    transport.readData(ExposureTime, 1, station, durationReadId);
}

void DrController::invalidateDurationRead()
{
    if (durationReadId)
        discardDuration = true;
}

bool DrController::takeDurationReply(quint64 requestId)
{
    if (!requestId || requestId != durationReadId)
        return false;
    durationReadId = 0;
    const bool valid = !discardDuration;
    discardDuration = false;
    return valid;
}

void DrController::processMonitoringReply(const QMap<int, quint16> &values, quint64 requestId,
                                          bool acceptReadings)
{
    if (requestId)
    {
        if (!takeDurationReply(requestId))
            return;
        // 先检查匹配回复的完整性，再按上层状态决定是否同步时间档位。
        if (values.size() != 1 || !values.contains(ExposureTime))
        {
            rejectParameters();
            return;
        }
        if (!acceptReadings)
            return;
        const auto milliseconds = values.value(ExposureTime);
        const int index = DrParameters::monitoringIndex(milliseconds);
        if (index < 0)
        {
            emit durationUnmatched(milliseconds);
            rejectParameters();
            return;
        }
        emit durationRead(milliseconds, index);
        return;
    }
    if (!acceptReadings)
        return;

    // 保持按地址升序处理。无编号的时间、操作状态和参数回读不参与业务确认。
    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        const auto value = it.value();
        switch (it.key())
        {
        case State: emit stateRead(decodeState(value)); break;
        case Voltmeter: emit voltageRead(value); break;
        case Ammeter: emit currentRead(value); break;
        case RangeIndicationStatus: emit rangeStatusRead(value == 1); break;
        case BatteryLevel: emit batteryLevelRead(value); break;
        case BatteryVoltmeter:
            emit batteryLevelRead(batteryPercent(value));
            emit batteryVoltageRead(value);
            break;
        default: break;
        }
    }
    if (values.value(BaudRate) || values.value(ServerAddress))
        emit communicationSettingsRead(values.value(BaudRate), values.value(ServerAddress));
}
