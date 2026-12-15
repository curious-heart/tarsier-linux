#ifndef IMAGEOPERATION_H
#define IMAGEOPERATION_H

#include <QObject>
class QImage;

class ImageOperation : public QObject
{
    Q_OBJECT
public:
    explicit ImageOperation(QObject *parent = nullptr);
    typedef enum _img_op_type_t
    {
        IMG_OP_NONE = 0,
        IMG_OP_ROTATE_R_90,
        IMG_OP_ROTATE_L_90,
    }img_op_type_t;
    Q_ENUM(img_op_type_t);

signals:
    /**
     * @brief imageCreateFinshed 创建图片完成
     * @param img 图片
     * @param imageNum 图片编号
     * @param rotate 是否需要旋转
     */
    void imageCreateFinshed(QImage *img,QString imageNum, ImageOperation::img_op_type_t op_t);

};

#endif // IMAGEOPERATION_H
