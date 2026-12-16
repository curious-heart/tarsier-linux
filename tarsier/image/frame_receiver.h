#pragma once

#include <QMutex>
#include <QString>
#include <functional>
#include <memory>

class ImageFrame;
class QObject;

/** 回调入口的应用状态快照。SDK 未提供可核实的采集编号，标签不能证明物理帧来源。 */
struct FrameTag
{
    quint64 attempt = 0;
    quint64 capture = 0;
    QString parameters;
    QString manufacturer;
    QString extension;
};

/**
 * @brief 在回调线程冻结标签，将原始缓冲交给目标对象所属线程。
 * 每个探测器对象对应一个接收器。目标线程在切换型号或开始销毁目标时
 * 必须先调用 detach()，并保持 SDK 的直接接收者有效，直到回调排空。
 */
class FrameReceiver
{
public:
    /** 在目标线程调用。参数引用仅在本次调用中有效，延后处理须按值复制标签和共享帧。 */
    using Handler = std::function<void(const FrameTag &, const ImageFrame &)>;

    FrameReceiver(QObject &target, Handler handler, const QString &manufacturer,
                  const QString &extension);
    /** 在发起连接前更新代次，清除上一次采集标签。已排队的帧不受影响。 */
    void beginConnection(quint64 attempt);
    /** 在调用 SDK 采集接口前写入应用编号和参数快照，以覆盖同步回调。 */
    void beginCapture(quint64 capture, const QString &parameters);

    /** 可从 SDK 线程调用。调用方先接管数组，入队后由 Qt 事件共享持有缓冲。 */
    void post(const std::shared_ptr<char> &pixels, int width, int height, int bits);

    /** 拒绝后续投递。已排队的帧保留原标签，由目标判断归属或在目标销毁时释放。 */
    void detach();

private:
    QMutex mutex;
    QObject *target;
    const Handler handler;
    FrameTag tag;
};
