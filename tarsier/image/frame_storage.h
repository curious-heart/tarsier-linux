#pragma once

#include "image_frame.h"

/**
 * @brief 持有原图和首次生成的文件名。重试及另存时沿用同一编号和参数快照。
 * current 由业务层判断，未确认帧单独存放，不使用当前操作的参数命名。
 */
class FrameStorage
{
public:
    FrameStorage(const ImageFrame &frame, bool current, const QString &parameters,
                 const QString &manufacturer, const QString &extension);

    QString imageId() const { return id; }
    QString directory() const { return originalDirectory; }

    /**
     * @brief 在调用线程同步保存。AOF 与 TIFF 各自独立提交，TIFF 需部署对应的 Qt 图像插件。
     * 任一失败返回 false，保留已成功的文件。重试时须继续持有本对象及其共享原图。
     */
    bool save(QString destination) const;

private:
    ImageFrame frame;
    QString id;
    QString stem;
    QString extension;
    QString originalDirectory;
};
