#pragma once

#include <QtGlobal>

/** 主线程中的操作状态。只处理事件顺序，不调用设备、定时器或界面。 */
class ExposureCoordinator
{
public:
    enum class State {
        Idle, CheckingIdle, CheckFailed, AwaitingReply, BusyBeforeReply, FinishedBeforeReply,
        AwaitingBusy, Busy, AwaitingImage, Uncertain, Verifying
    };
    enum class Reply { Ignored, Failed, TooLate, Accepted };
    enum class Status { Unchanged, Busy, StopPolling, WaitForImage, Complete };

    State state() const { return current; }
    void checkIdle() { current = State::CheckingIdle; }
    void initialCheckFailed() { current = State::CheckFailed; }
    void verify() { current = State::Verifying; }
    void markUncertain();
    /** 上层完成记录处理或确认首次检查结束后才可恢复空闲。 */
    void reset();

    /** 记录落盘后、提交写入前调用，防止同步回复早于编号登记。 */
    bool begin(quint64 requestId);
    /** 仅接收操作写回复。成功还要求设备仍就绪，只有 Accepted 允许进入采集流程。 */
    Reply writeReply(quint64 requestId, bool success);
    /** 输入已匹配请求编号的操作状态。Complete 仍需上层处理记录后才能解除限制。 */
    Status observeStatus(quint16 status, bool waitingForImage);

private:
    State current = State::Idle;
    quint64 writeId = 0;
};
