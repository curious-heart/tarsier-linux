#include "exposure_coordinator.h"

void ExposureCoordinator::markUncertain()
{
    writeId = 0;
    current = State::Uncertain;
}

void ExposureCoordinator::reset()
{
    writeId = 0;
    current = State::Idle;
}

bool ExposureCoordinator::begin(quint64 requestId)
{
    if (!requestId || current != State::Idle)
        return false;
    writeId = requestId;
    current = State::AwaitingReply;
    return true;
}

ExposureCoordinator::Reply ExposureCoordinator::writeReply(quint64 requestId, bool success)
{
    if (!requestId || requestId != writeId)
        return Reply::Ignored;
    writeId = 0;
    if (!success || current == State::FinishedBeforeReply)
    {
        // 忙闲周期已结束时，即使回显成功也不能补发采集。
        markUncertain();
        return success ? Reply::TooLate : Reply::Failed;
    }
    current = current == State::BusyBeforeReply ? State::Busy : State::AwaitingBusy;
    return Reply::Accepted;
}

ExposureCoordinator::Status ExposureCoordinator::observeStatus(quint16 status, bool waitingForImage)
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
    if (!waitingForImage)
        return Status::Complete;
    current = State::AwaitingImage;
    return Status::WaitForImage;
}
