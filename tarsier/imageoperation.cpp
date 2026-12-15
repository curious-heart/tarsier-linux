#include "imageoperation.h"
#include <QMetaType>

ImageOperation::ImageOperation(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<img_op_type_t>();
}
