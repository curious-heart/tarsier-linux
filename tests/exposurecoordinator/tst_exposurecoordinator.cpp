#include <QtTest>
#include "exposure/exposure_coordinator.h"

class ExposureCoordinatorTest : public QObject
{
    Q_OBJECT

private slots:
    // 只提交模拟事件。主程序中的文件、计时器和设备调用均由上层负责。
    void completeCycle()
    {
        using Coordinator = ExposureCoordinator;
        Coordinator operation;
        Coordinator::Conditions c;
        c.controller = c.detector = Connected;
        c.model = Coordinator::Detector::Pzm;
        c.configValid = c.modelMatches = c.pzmReady = true;

        operation.checkIdle();
        QVERIFY(operation.beginStatusRead(1));
        QVERIFY(operation.takeStatusReply(1));
        // 模拟首次空闲核对通过，随后收到全部参数确认。
        operation.reset();
        c.confirmed = true;
        QVERIFY(operation.permissions(c).expose);

        c.pendingRecord = true;
        QVERIFY(operation.begin(2));
        QVERIFY(operation.beginStatusRead(3));
        QVERIFY(operation.takeStatusReply(3));
        QCOMPARE(operation.observeStatus(1), Coordinator::Status::Busy);
        QVERIFY(operation.permissions(c).devicesReady);
        QCOMPARE(operation.writeReply(2, Coordinator::WriteResult::WithDetector),
                 Coordinator::Reply::Accepted);
        const auto capture = operation.pendingCapture();
        QCOMPARE(capture, quint64(2));
        QVERIFY(operation.beginStatusRead(4));
        QVERIFY(operation.takeStatusReply(4));
        QCOMPARE(operation.observeStatus(0), Coordinator::Status::WaitForImage);
        QVERIFY(!operation.canReadStatus());
        QVERIFY(!operation.permissions(c).expose);

        QVERIFY(operation.recordAndMatchFrame(capture, true, "frame"));
        // 模拟当前帧已预览但原图保存失败，空闲后仍须处理原图。
        c.unsavedFrame = true;
        QVERIFY(operation.finishFrame(capture));
        operation.reset();
        QVERIFY(!operation.permissions(c).expose);
        c.unsavedFrame = false;
        c.pendingRecord = false;
        QVERIFY(operation.permissions(c).expose);
    }

    void coordinatorDevicePermissions()
    {
        using Detector = ExposureCoordinator::Detector;
        ExposureCoordinator operation;
        ExposureCoordinator::Conditions c;
        c.configValid = true;
        c.controller = Connected;
        c.confirmed = true;
        QVERIFY(!operation.permissions(c).expose);
        c.model = Detector::None;
        c.modelMatches = true;
        QVERIFY(operation.permissions(c).expose);
        c.detector = Connected;
        QVERIFY(!operation.permissions(c).expose);
        c.model = Detector::Pzm;
        QVERIFY(!operation.permissions(c).expose);
        c.pzmReady = true;
        QVERIFY(operation.permissions(c).expose);
        c.settingsBusy = true;
        QVERIFY(!operation.permissions(c).expose);
        c.settingsBusy = false;
        c.modelMatches = false;
        QVERIFY(!operation.permissions(c).writeParameters);
        QVERIFY(!operation.permissions(c).expose);
        c.modelMatches = true;
        QVERIFY(operation.begin(1));
        const auto busy = operation.permissions(c);
        QVERIFY(busy.devicesReady);
        QVERIFY(!busy.expose && !busy.editParameters && !busy.toggleDetector);
        c.detector = Disconnecting;
        QVERIFY(!operation.permissions(c).devicesReady);
    }

    void coordinatorRecoveryPermissions()
    {
        ExposureCoordinator operation;
        ExposureCoordinator::Conditions c;
        c.controller = Connected;
        c.detector = Connected;
        c.model = ExposureCoordinator::Detector::Pzm;
        c.configValid = c.modelMatches = c.pzmReady = c.confirmed = true;
        c.pendingRecord = c.unsavedFrame = true;
        const auto blocked = operation.permissions(c);
        QVERIFY(!blocked.expose && !blocked.editParameters && !blocked.writeParameters);
        QVERIFY(blocked.toggleDetector);
        operation.markUncertain();
        c.controller = Disconnected;
        QVERIFY(!operation.permissions(c).showVerification);
        c.unsavedFrame = false;
        c.resetRequired = true;
        QVERIFY(operation.permissions(c).toggleDetector);
        QVERIFY(!operation.permissions(c).verify);
        c.resetRequired = false;
        c.detector = Disconnected;
        QVERIFY(operation.permissions(c).verify);
        operation.reset();
        c.controller = Connected;
        c.confirmed = false;
        const auto mismatch = operation.permissions(c);
        QVERIFY(mismatch.writeParameters && !mismatch.changeSettings && !mismatch.toggleDetector);
        c.syncing = true;
        QVERIFY(!operation.permissions(c).writeParameters);
        c.syncing = false;
        c.pendingRecord = false;
        QVERIFY(operation.permissions(c).changeSettings);
        QVERIFY(operation.permissions(c).toggleDetector);
    }

    void coordinatorStatusRequests()
    {
        ExposureCoordinator operation;
        QVERIFY(!operation.beginStatusRead(1));
        operation.checkIdle();
        QVERIFY(!operation.beginStatusRead(0));
        QVERIFY(operation.beginStatusRead(1));
        QVERIFY(!operation.beginStatusRead(2));
        QVERIFY(!operation.takeStatusReply(0));
        QVERIFY(!operation.takeStatusReply(2));
        QVERIFY(!operation.canReadStatus());
        operation.initialCheckFailed();
        QVERIFY(!operation.takeStatusReply(1));
        QVERIFY(!operation.canReadStatus());

        operation.reset();
        QVERIFY(operation.begin(2));
        QVERIFY(operation.beginStatusRead(3));
        QVERIFY(!operation.takeStatusReply(1));
        QVERIFY(operation.takeStatusReply(3));
        QVERIFY(!operation.takeStatusReply(3));
        QCOMPARE(operation.observeStatus(1), ExposureCoordinator::Status::Busy);
        QVERIFY(operation.beginStatusRead(4));
        operation.markUncertain();
        QVERIFY(!operation.takeStatusReply(4));
        QVERIFY(!operation.canReadStatus());
        operation.verify();
        QVERIFY(!operation.beginStatusRead(5));
        operation.reset();
        operation.checkIdle();
        QVERIFY(operation.beginStatusRead(6));
        QVERIFY(!operation.takeStatusReply(4));
        QVERIFY(operation.takeStatusReply(6));
    }

    void coordinatorReplyOrder()
    {
        using State = ExposureCoordinator::State;
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(!operation.begin(0));
        QVERIFY(operation.begin(1));
        QVERIFY(!operation.begin(2));
        QCOMPARE(operation.writeReply(2, WriteResult::Failed), Reply::Ignored);
        QCOMPARE(operation.observeStatus(0), Status::Unchanged);
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.writeReply(1, WriteResult::Failed), Reply::Ignored);
        QCOMPARE(operation.observeStatus(0), Status::Unchanged);
        QCOMPARE(operation.state(), State::AwaitingBusy);
        QCOMPARE(operation.observeStatus(2), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::WaitForImage);
        QCOMPARE(operation.state(), State::AwaitingImage);
        QVERIFY(!operation.begin(2));

        operation.reset();
        QVERIFY(operation.begin(2));
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.writeReply(2, WriteResult::ControllerOnly), Reply::Accepted);
        QCOMPARE(operation.state(), State::Busy);
        QCOMPARE(operation.observeStatus(0), Status::Complete);
        QVERIFY(!operation.begin(3));
    }

    void coordinatorLateReply()
    {
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(operation.begin(1));
        operation.markUncertain();
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Ignored);
        QVERIFY(!operation.begin(2));
        operation.reset();
        QVERIFY(operation.begin(2));
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Ignored);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::StopPolling);
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::TooLate);
        QCOMPARE(operation.state(), ExposureCoordinator::State::Uncertain);
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::Ignored);
    }

    void coordinatorFrameOrder()
    {
        using WriteResult = ExposureCoordinator::WriteResult;
        using Reply = ExposureCoordinator::Reply;
        using Status = ExposureCoordinator::Status;
        ExposureCoordinator operation;
        QVERIFY(operation.begin(1));
        QCOMPARE(operation.writeReply(1, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.pendingCapture(), quint64(1));
        QVERIFY(operation.recordAndMatchFrame(1, true, "first"));
        QVERIFY(!operation.finishFrame(1)); // 先到图，仍须等忙闲周期。
        QCOMPARE(operation.pendingCapture(), quint64(0));
        QVERIFY(!operation.recordAndMatchFrame(1, true, "extra"));
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::Complete);
        operation.reset();

        QVERIFY(operation.begin(2));
        QCOMPARE(operation.writeReply(2, WriteResult::WithDetector), Reply::Accepted);
        QCOMPARE(operation.observeStatus(1), Status::Busy);
        QCOMPARE(operation.observeStatus(0), Status::WaitForImage);
        QVERIFY(!operation.recordAndMatchFrame(2, true, "first"));
        QVERIFY(!operation.recordAndMatchFrame(2, true, "extra"));
        QVERIFY(!operation.recordAndMatchFrame(2, false, "old connection"));
        QVERIFY(!operation.recordAndMatchFrame(2, true, "old connection"));
        QVERIFY(!operation.recordAndMatchFrame(1, true, "old capture"));
        QVERIFY(!operation.finishFrame(1));
        QCOMPARE(operation.pendingCapture(), quint64(2));
        QVERIFY(operation.recordAndMatchFrame(2, true, "second"));
        QVERIFY(operation.finishFrame(2));
        QVERIFY(!operation.finishFrame(2));
    }

    void coordinatorCancelledCapture()
    {
        ExposureCoordinator operation;
        QVERIFY(operation.begin(3));
        QCOMPARE(operation.writeReply(3, ExposureCoordinator::WriteResult::WithDetector),
                 ExposureCoordinator::Reply::Accepted);
        operation.markUncertain();
        QCOMPARE(operation.pendingCapture(), quint64(0));
        QVERIFY(!operation.recordAndMatchFrame(3, true, "late"));
        QVERIFY(!operation.finishFrame(3));
        QCOMPARE(operation.state(), ExposureCoordinator::State::Uncertain);
        operation.reset();
        QVERIFY(operation.begin(4));
        QCOMPARE(operation.writeReply(4, ExposureCoordinator::WriteResult::WithDetector),
                 ExposureCoordinator::Reply::Accepted);
        QVERIFY(!operation.recordAndMatchFrame(4, true, "late"));
        QCOMPARE(operation.pendingCapture(), quint64(4));
    }
};

QTEST_APPLESS_MAIN(ExposureCoordinatorTest)
#include "tst_exposurecoordinator.moc"
