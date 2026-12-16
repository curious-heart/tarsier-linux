#pragma once

#include "../connection_state.h"
#include <QByteArray>
#include <QList>

/**
 * @brief 单个操作会话的状态与许可。所有入口在同一线程按事件顺序调用。
 * 主窗口在界面线程持有实例，复用示例见 tests/exposurecoordinator 的 completeCycle。
 * 调用方负责设备读写、轮询与总超时、未完成记录及原图保存。请求编号必须非零，
 * 跨重连不复用。SDK 回调先冻结采集标签，再投递到协调器所属线程。
 * 协调器同步返回处理结果，只保存编号、状态与摘要，不持有图像或设备对象。
 */
class ExposureCoordinator
{
public:
    enum class State {
        Idle, CheckingIdle, CheckFailed, AwaitingReply, BusyBeforeReply, FinishedBeforeReply,
        AwaitingBusy, Busy, AwaitingImage, Uncertain, Verifying
    };
    enum class WriteResult { Failed, ControllerOnly, WithDetector };
    enum class Reply { Ignored, Failed, TooLate, Accepted };
    enum class Status { Unchanged, Busy, StopPolling, WaitForImage, Complete };

    enum class Detector { Unselected, None, Pzm };
    /** 每次求值使用同一时刻的设备和配置快照。None 表示明确选择无探测器。 */
    struct Conditions {
        Enm_Connect_State controller = Disconnected;
        Enm_Connect_State detector = Disconnected;
        Detector model = Detector::Unselected;
        bool modelMatches = false;
        bool pzmReady = false;
        bool resetRequired = false;
        bool configValid = false;
        bool settingsBusy = false;
        bool syncing = false;
        bool confirmed = false;
        bool unsavedFrame = false;
        bool pendingRecord = false;
    };

    struct Permissions {
        bool devicesReady;  ///< 写回复时复核设备条件，操作进行中也可能为真。
        bool expose;        ///< 新操作入口许可，仍须成功创建未完成记录。
        bool editParameters;
        bool writeParameters;
        bool changeSettings;
        bool toggleDetector;
        bool showVerification;
        bool verify;
    };

    /** 根据当前设备与存储条件计算许可。刷新界面和执行操作时分别求值，不缓存。 */
    Permissions permissions(const Conditions &conditions) const;

    State state() const { return current; }
    /** 新连接首次只读检查。上层核对状态回复，明确空闲后才可同步参数。 */
    void checkIdle() { current = State::CheckingIdle; }
    /** 首次只读核对失败后，断开完成前仍禁止操作。 */
    void initialCheckFailed();
    /** 从 Uncertain 开始恢复，原接口及人工确认由调用方处理，回复交给 ReadOnlyCheck。 */
    void verify() { current = State::Verifying; }
    /** 超时或断线时作废所有在途编号。上层须先检查 pendingCapture() 决定是否要求断开探测器。 */
    void markUncertain();
    /** 上层处理完成后恢复空闲，保留去重历史。未保存原图仍须通过 Conditions 报告。 */
    void reset();

    /** 首次检查和操作轮询共用一个在途编号。恢复核对由 ReadOnlyCheck 单独处理。 */
    bool canReadStatus() const;
    /** 提交读取前登记非零编号，允许传输层同步回复。 */
    bool beginStatusRead(quint64 requestId);
    /** 只有当前请求可消费一次。回复内容无效也须先消费编号，再按状态处理失败。 */
    bool takeStatusReply(quint64 requestId);

    /** 记录落盘后、提交写入前调用，防止同步回复早于编号登记。 */
    bool begin(quint64 requestId);
    /** 仅接收操作写回复。成功还要求设备仍就绪，只有 Accepted 允许进入采集流程。 */
    Reply writeReply(quint64 requestId, WriteResult result);
    /** 仅输入操作轮询中已匹配编号的状态原值，0 为空闲。Complete 仍需上层处理记录后才能解除限制。 */
    Status observeStatus(quint16 status);

    /** 非零表示正在等图。编号来自应用写请求，不能证明 SDK 帧的物理来源。 */
    quint64 pendingCapture() const { return captureId; }
    /** 每个有效帧均登记摘要，包括旧连接或未确认的帧。由上层核对连接代次和可用性。 */
    bool recordAndMatchFrame(quint64 capture, bool validConnection, const QByteArray &digest);
    /** 当前帧预览成功后调用。返回 true 表示下位机已空闲，可进入记录处理。 */
    bool finishFrame(quint64 capture);

private:
    void invalidateRequests();
    State current = State::Idle;
    quint64 statusReadId = 0;
    quint64 writeId = 0;
    quint64 captureId = 0;
    QList<QByteArray> recentFrameHashes;
};
