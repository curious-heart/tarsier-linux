#include "frame_receiver.h"
#include "image_frame.h"

#include <QObject>
#include <utility>

FrameReceiver::FrameReceiver(QObject &context, Handler deliver, const QString &manufacturer,
                             const QString &extension)
    : target(&context), handler(std::move(deliver))
{
    tag.manufacturer = manufacturer;
    tag.extension = extension;
}

void FrameReceiver::beginConnection(quint64 attempt)
{
    QMutexLocker lock(&mutex);
    tag.attempt = attempt;
    tag.capture = 0;
    tag.parameters.clear();
}

void FrameReceiver::beginCapture(quint64 capture, const QString &parameters)
{
    QMutexLocker lock(&mutex);
    tag.capture = capture;
    tag.parameters = parameters;
}

void FrameReceiver::post(const std::shared_ptr<char> &pixels, int width, int height, int bits)
{
    // 检查目标和入队必须与 detach 互斥，避免在两者之间销毁目标。
    QMutexLocker lock(&mutex);
    if (!target)
        return;

    // 队列独立持有快照和处理函数，不引用可能已经被替换的接收器。
    const FrameTag snapshot = tag;
    const Handler deliver = handler;
    QMetaObject::invokeMethod(target, [deliver, snapshot, pixels, width, height, bits] {
        deliver(snapshot, ImageFrame(pixels, width, height, bits));
    }, Qt::QueuedConnection);
}

void FrameReceiver::detach()
{
    QMutexLocker lock(&mutex);
    target = nullptr;
}
