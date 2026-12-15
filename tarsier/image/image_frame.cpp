#include "image_frame.h"

#include <QCryptographicHash>
#include <limits>

ImageFrame::ImageFrame(const std::shared_ptr<char> &data, int width, int height, int bits)
{
    if (!data || width <= 0 || height <= 0 || (bits != 8 && bits != 16)
            || qint64(width) * height > std::numeric_limits<int>::max() / (bits / 8))
        return;

    pixels = data;
    const int stride = width * (bits / 8);
    const auto format = bits == 8 ? QImage::Format_Grayscale8 : QImage::Format_Grayscale16;
    view = QImage(reinterpret_cast<const uchar *>(pixels.get()), width, height, stride, format);
}

QByteArray ImageFrame::digest() const
{
    if (isNull())
        return {};
    // 构造时已限制总长度可用 int 表示，摘要只包含原始像素。
    return QCryptographicHash::hash(QByteArray::fromRawData(pixels.get(), int(view.sizeInBytes())),
                                    QCryptographicHash::Sha256);
}

QImage ImageFrame::preview() const
{
    return view.depth() == 16 ? view.copy() : view.convertToFormat(QImage::Format_Grayscale16);
}
