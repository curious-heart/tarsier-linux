#include "exposure_coordinator.h"

void ExposureCoordinator::invalidateRequests()
{
    // 只作废本地编号，不能撤回在途操作。跨会话编号仍由 DrController 递增分配。
    statusReadId = 0;
    writeId = 0;
    captureId = 0;
}

void ExposureCoordinator::initialCheckFailed()
{
    invalidateRequests();
    current = State::CheckFailed;
}

void ExposureCoordinator::markUncertain()
{
    invalidateRequests();
    current = State::Uncertain;
}

void ExposureCoordinator::reset()
{
    invalidateRequests();
    current = State::Idle;
}

bool ExposureCoordinator::canReadStatus() const
{
    return !statusReadId && (current == State::CheckingIdle || current == State::AwaitingReply
            || current == State::BusyBeforeReply || current == State::AwaitingBusy
            || current == State::Busy);
}

bool ExposureCoordinator::beginStatusRead(quint64 requestId)
{
    if (!requestId || !canReadStatus())
        return false;
    statusReadId = requestId;
    return true;
}

bool ExposureCoordinator::takeStatusReply(quint64 requestId)
{
    if (!requestId || requestId != statusReadId)
        return false;
    statusReadId = 0;
    return true;
}

bool ExposureCoordinator::begin(quint64 requestId)
{
    if (!requestId || current != State::Idle)
        return false;
    writeId = requestId;
    current = State::AwaitingReply;
    return true;
}

ExposureCoordinator::Reply ExposureCoordinator::writeReply(quint64 requestId, WriteResult result)
{
    if (!requestId || requestId != writeId)
        return Reply::Ignored;
    writeId = 0;
    if (result == WriteResult::Failed || current == State::FinishedBeforeReply)
    {
        // 忙闲周期已结束时，即使回显成功也不能补发采集。
        markUncertain();
        return result == WriteResult::Failed ? Reply::Failed : Reply::TooLate;
    }
    current = current == State::BusyBeforeReply ? State::Busy : State::AwaitingBusy;
    // 采集调用可能同步回调，先确定等待的编号。
    captureId = result == WriteResult::WithDetector ? requestId : 0;
    return Reply::Accepted;
}

ExposureCoordinator::Status ExposureCoordinator::observeStatus(quint16 status)
{
    if (status != 0)
    {
        if (current == State::AwaitingReply)
            current = State::BusyBeforeReply;
        else if (current == State::AwaitingBusy)
            current = State::Busy;
        else if (current != State::BusyBeforeReply && current != State::Busy)
            return Status::Unchanged;
        return Status::Busy;
    }

    // 未观察到忙态时，空闲读数不能证明本次操作已经完成。
    if (current == State::BusyBeforeReply)
    {
        current = State::FinishedBeforeReply;
        return Status::StopPolling;
    }
    if (current != State::Busy)
        return Status::Unchanged;
    if (!captureId)
        return Status::Complete;
    current = State::AwaitingImage;
    return Status::WaitForImage;
}

bool ExposureCoordinator::recordAndMatchFrame(quint64 capture, bool validConnection,
                                               const QByteArray &digest)
{
    // 跨操作保留最近 8 个不同摘要。重复不刷新顺序，迟到帧也参与后续去重。
    if (recentFrameHashes.contains(digest))
        return false;
    recentFrameHashes.append(digest);
    if (recentFrameHashes.size() > 8)
        recentFrameHashes.removeFirst();

    return captureId && capture == captureId && validConnection;
}

bool ExposureCoordinator::finishFrame(quint64 capture)
{
    if (!captureId || capture != captureId)
        return false;
    captureId = 0;
    return current == State::AwaitingImage;
}
