#pragma once

#include <QImage>
#include <memory>

/**
 * @brief 共享持有一帧紧密排列的灰度原图。复制本对象不会复制像素。
 * 调用方须提供至少 width × height × (bits / 8) 字节，在共享期间不得改写。
 * SDK 接口未返回实际长度，构造时只能检查尺寸、位深及计算溢出。
 */
class ImageFrame
{
public:
    ImageFrame(const std::shared_ptr<char> &pixels, int width, int height, int bits);

    bool isNull() const { return view.isNull(); }
    /** 仅计算原始像素的 SHA-256，空帧返回空数组。摘要用于重复检测，不能确认采集归属。 */
    QByteArray digest() const;
    /** 返回独立的 16 位灰度预览，调窗或反色不影响原图保存。 */
    QImage preview() const;

private:
    friend class FrameStorage;
    // view 借用 pixels。保持视图私有，防止使用者仅复制视图而丢失缓冲所有权。
    std::shared_ptr<const char> pixels;
    QImage view;
};
