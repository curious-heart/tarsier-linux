#include "imagelabel.h"
#include <QPainter>
#include <QDebug>
#include <QWheelEvent>
#include <QMenu>
#include <QFileDialog>
#include <QGestureEvent>
#include <QList>
#include <QtMath>
#include "logger.h"

ImageLabel::ImageLabel(QWidget *parent):QLabel(parent)
{
    grabGesture(Qt::PanGesture);
    grabGesture(Qt::PinchGesture);
    grabGesture(Qt::SwipeGesture);

    /*
    m_px_info_lbl.setParent(this);
    m_px_info_lbl.setFrameShape(QFrame::NoFrame);
    */
}

ImageLabel::~ImageLabel()
{
    //m_px_info_lbl.hide();
}

/**
 * @brief ImageLabel::event
 * @param event
 * @return
 */
bool ImageLabel::event(QEvent *event){
    //    if(event->type()==QEvent::TouchBegin){
    //        QTouchEvent* touch = static_cast<QTouchEvent*>(event);
    //        QList<QTouchEvent::TouchPoint> touch_list = touch->touchPoints();
    //        qDebug()<<"---------"<<touch_list.size();
    //        QListIterator<QTouchEvent::TouchPoint> i (touch_list);
    //        while (i.hasNext())
    //            qDebug () <<"----**-----"<< i.next ();
    //    }
    if(event->type()==QEvent::Gesture){
        return gestureEvent(static_cast<QGestureEvent*>(event));
    }
    return QWidget::event(event);
}


/**
 * @brief ImageLabel::gestureEvent 处理手势
 * @param event
 * @return
 */
bool ImageLabel::gestureEvent(QGestureEvent *event){
    //双指捏操作
    if(QGesture * pinch=event->gesture(Qt::PinchGesture)){
        QPinchGesture *gesture=static_cast<QPinchGesture*>(pinch);
        QPinchGesture::ChangeFlags changeFlags = gesture->changeFlags();
        qreal scale=1.0;
        if (changeFlags & QPinchGesture::ScaleFactorChanged)
        {
            scale = gesture->scaleFactor();
        }
        if(scale >= 1.0)
        {
            OnZoomInImage();
        }else if(scale < 1.0)
        {
            OnZoomOutImage();
        }
    }
    return true;
}

//QPainter画图
void ImageLabel::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    if(m_img_loaded)
    {
        QPainter painter(this);

        /* This part of coordinates-transform MUST be coordinated with that in
         * update_px_info_lbl function.
         */
        int area_w = this->width(), area_h = this->height();
        m_img_wnd_rect = QRectF(-Image.width() / 2.0, -Image.height() / 2.0,
                                Image.width(), Image.height());

        QTransform img_world_trans;
        img_world_trans.rotate(AngleValue);
        QRectF img_fit_rotate_rect = img_world_trans.mapRect(m_img_wnd_rect);
        QSizeF img_fit_rotate_scale_size(img_fit_rotate_rect.width(),
                                         img_fit_rotate_rect.height());
        img_fit_rotate_scale_size.scale(QSizeF(area_w, area_h), Qt::KeepAspectRatio);
        float f_r_s_width = img_fit_rotate_scale_size.width(),
              f_r_s_height = img_fit_rotate_scale_size.height();

        float fit_area_scale_x = 1.0 * f_r_s_width / img_fit_rotate_rect.width();
        float fit_area_scale_y = 1.0 * f_r_s_height / img_fit_rotate_rect.height();

        img_world_trans.reset();
        img_world_trans.translate(area_w / 2.0 + XPtInterval, area_h / 2.0 + YPtInterval);
        img_world_trans.scale(ZoomValue * fit_area_scale_x, ZoomValue * fit_area_scale_y);
        img_world_trans.rotate(AngleValue);

        painter.setTransform(img_world_trans);

        // 绘制图像
        painter.drawImage(m_img_wnd_rect, Image);

        m_combined_trans = painter.worldTransform();
    }
}
//鼠标滚轮滚动
void ImageLabel::wheelEvent(QWheelEvent *event)
{
    int value = event->delta();
    if (value > 0)  //放大
        OnZoomInImage();
    else            //缩小
        OnZoomOutImage();

    update();
}
//鼠标摁下
void ImageLabel::mousePressEvent(QMouseEvent *event)
{
    OldPos = event->pos();
    Pressed = true;
}
//鼠标移动
void ImageLabel::mouseMoveEvent(QMouseEvent *event)
{
    QPoint pos = event->pos();
    int pos_x = pos.x(), pos_y = pos.y();
    update_px_info_lbl(pos_x, pos_y);

    if (!Pressed || !m_img_loaded)
        return QWidget::mouseMoveEvent(event);

    this->setCursor(Qt::SizeAllCursor);
    int xPtInterval = pos.x() - OldPos.x();
    int yPtInterval = pos.y() - OldPos.y();

    if(operateType==Enm_OperateType::Enm_WWWL_Operat)
    {
        //WW += xPtInterval*qAbs(xPtInterval)*5;
        //WL += yPtInterval*qAbs(yPtInterval)*5;
        WW += xPtInterval*10;
        WL += yPtInterval*10;
        if(WL>65535){
            WL=65535;
        }
        else if(WL<1){
            WL=1;
        }

        if(WW>65535){
            WW=65535;
        }
        else if(WW<1){
            WW=1;
        }
        Image=PrimImage.copy();
        if(invertState)
        {
            Image.invertPixels();
        }
        //Image=getWWWLImage(Image,WW,WL).convertToFormat(QImage::Format_Grayscale8);
        Image=getWWWLImage(Image,WW,WL);
        emit wwwlChanged(WW,WL);
    }else if(operateType==Enm_OperateType::Enm_Zoom_Operat){
        if(yPtInterval>0){
            OnZoomInImage();
        }else if(yPtInterval<0){
            OnZoomOutImage();
        }
    }else if(operateType==Enm_OperateType::Enm_Translation_Operate){
        XPtInterval += xPtInterval;
        YPtInterval += yPtInterval;
    }
    OldPos = pos;
    update();
}
//鼠标松开事件
void ImageLabel::mouseReleaseEvent(QMouseEvent */*event*/)
{
    Pressed = false;
    setCursor(Qt::ArrowCursor);
}


/**
 * @brief ImageLabel::mouseDoubleClickEvent 鼠标双击事件
 * @param event
 */
void ImageLabel::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    OnPresetImage();
}

void ImageLabel::update_px_info_lbl(int mouse_x, int mouse_y)
{
    if(m_img_loaded)
    {
        QString info_s;
        bool inverted;
        QTransform inverted_trans = m_combined_trans.inverted(&inverted);
        if(!inverted)
        {
            DIY_LOG(LOG_ERROR, "Image combined transform is singular...");
            return;
        }
        const QPointF pos = inverted_trans.map(QPointF(mouse_x, mouse_y)) - m_img_wnd_rect.topLeft();
        const int x = qFloor(pos.x()), y = qFloor(pos.y());
        if (PrimImage.valid(x, y))
        {
            const auto *row = reinterpret_cast<const quint16 *>(PrimImage.constScanLine(y));
            info_s = QString("x=%1,y=%2\nvalue:%3").arg(x).arg(y).arg(row[x]);
        }
        emit pxInfoUpdate(info_s);
    }
    /*
    const int offset_x = 10, offset_y = 0;
    m_px_info_lbl.setText(txt);
    m_px_info_lbl.adjustSize();
    m_px_info_lbl.move(x + offset_x, y + offset_y);
    m_px_info_lbl.show();
    */
}

void ImageLabel::display_img_info()
{
    QString info_s;
    if(m_img_loaded)
    {
        if(m_img_sn.isEmpty())
        {
            info_s = "";
        }
        else
        {
            quint32 min_val, max_val;
            getImagePixelsMaxMin(PrimImage, max_val, min_val);
            info_s = QString("w:%1,h:%2\nmin:%3,max:%4")
                    .arg(PrimImage.width()).arg(PrimImage.height())
                    .arg(min_val).arg(max_val);
        }
        emit imgInfoDisplay(info_s, m_img_sn);
    }
}

//选择打开图片
void ImageLabel::OnSelectImage()
{
    QString LocalFileName = QFileDialog::getOpenFileName(this, "Open Image", "./", tr("Images (*.tif)"));
    QFile file(LocalFileName);
    if (!file.exists())
        return;
    const QImage selected(LocalFileName);
    if (!selected.isNull())
        loadImage(selected, QFileInfo(LocalFileName).baseName(), false, true);
}

void ImageLabel::loadImage(QImage img, QString img_sn, bool clear_img, bool invert)
{
    // 窗宽窗位、反色及取值统一使用 16 位灰度预览，保存的采集原图不参与变换。
    if (!clear_img && !img.isNull() && img.format() != QImage::Format_Grayscale16)
        img = img.convertToFormat(QImage::Format_Grayscale16);
    m_img_loaded = !clear_img && !img.isNull();
    setMouseTracking(m_img_loaded);
    if (!m_img_loaded)
    {
        PrimImage = QImage();
        Image = QImage();
        m_img_sn.clear();
        Pressed = false;
        update();
        return;
    }
    PrimImage = img;
    m_img_sn = img_sn;
    display_img_info();
    resetImage(invert);
    emit imageLoaded();
}
//图片放大
void ImageLabel::OnZoomInImage()
{
    ZoomValue += 0.025;
    if (ZoomValue >= 5.0)
    {
        ZoomValue = 5.0;
        return;
    }
    update();
}
//图片缩小
void ImageLabel::OnZoomOutImage()
{
    ZoomValue -= 0.025;
    if (ZoomValue <= 0.5)
    {
        ZoomValue = 0.5;
        return;
    }
    update();
}
//图片还原
void ImageLabel::OnPresetImage()
{
    ZoomValue = 1.0;
    XPtInterval = 0;
    YPtInterval = 0;
    update();
}

void ImageLabel::contrastAddImage()
{
    contrastRatio=contrastRatio+0.05;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

void ImageLabel::contrastSubImage()
{
    contrastRatio=contrastRatio-0.05;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

void ImageLabel::brightAddImage()
{
    brightRatio=brightRatio+0.1;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

void ImageLabel::brightSubImage()
{
    brightRatio=brightRatio-0.1;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

void ImageLabel::setContrastImage(float contrast)
{
    contrastRatio=contrast;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

void ImageLabel::setBrightImage(float bright)
{
    brightRatio=bright;
    Image=AdjustContrastAndBrightness(PrimImage,contrastRatio,brightRatio);
    update();
}

/**
 * @brief ImageLabel::saveImage 保存图片
 * @param path 图片路径
 */
bool ImageLabel::saveImage(QString path)
{
    return m_img_loaded && !Image.isNull() && Image.save(path);
}

/**
 * @brief ImageLabel::rotateImage 旋转图片
 */
void ImageLabel::rotateImage()
{
    //方法1  必须配合painter.rotate(AngleValue);
    numberOfTimes++;
    if(numberOfTimes==4){
        numberOfTimes=0;
    }
    AngleValue=90*numberOfTimes;
    update();
    //方法2
    //    QMatrix matrix;
    //    matrix.rotate(90);
    //    Image = Image.transformed(matrix);
    //    update();
}

/**
 * @brief ImageLabel::antiColorImage 反色图片
 * @param state 反色状态 true 反色  false正常
 */
void ImageLabel::antiColorImage(bool state)
{
    if (!m_img_loaded || invertState == state)
        return;
    invertState = state;
    Image = PrimImage.copy();
    if (state)
        Image.invertPixels();
    set_def_WWWL();
    update();
}

/**
 * @brief ImageLabel::operateImage 操作图片
 * @param operate 操作的类型
 */
void ImageLabel::operateImage(Enm_OperateType operate)
{
    operateType=operate;
    if(operate==Enm_OperateType::Enm_WWWL_Operat){

    }else if(operate==Enm_OperateType::Enm_Zoom_Operat){

    }else if(operate==Enm_OperateType::Enm_Translation_Operate){

    }
}

/**
 * @brief ImageLabel::resetImage 重置图片
 */
void ImageLabel::resetImage(bool invert)
{
    if (!m_img_loaded)
        return;
    Image=PrimImage.copy();
    invertState = invert;
    if(invertState)
    {
        Image.invertPixels();
    }
    set_def_WWWL();
    ZoomValue = 1.0;
    XPtInterval = 0;
    YPtInterval = 0;
    AngleValue=0;
    numberOfTimes=0;
    operateType=Enm_OperateType::Enm_No_Operat;
    update();
}

/**
 * @brief ImageLabel::getImagePixelsMaxMin 获得图片最大值和最小值
 * @param image 16 位灰度预览
 * @param maximum 最大值
 * @param minimum 最小值
 */
void ImageLabel::getImagePixelsMaxMin(const QImage &image, quint32 &maximum, quint32 &minimum)
{
    maximum = 0;
    minimum = 65535;
    // Qt 自有图像的每行可能包含对齐填充，不能按 width * height 平铺访问。
    for (int y = 0; y < image.height(); ++y)
    {
        const auto *row = reinterpret_cast<const quint16 *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            maximum = qMax(maximum, quint32(row[x]));
            minimum = qMin(minimum, quint32(row[x]));
        }
    }
}

QImage ImageLabel::getWWWLImage(QImage image, int ww, int wl)
{
    // 使用整数窗下限，保证奇数窗宽的两个端点准确映射到黑和白。
    if (ww <= 0)
        return image;
    const int lower = wl - ww / 2;
    for (int y = 0; y < image.height(); ++y)
    {
        auto *row = reinterpret_cast<quint16 *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            const quint32 offset = qBound(0, int(row[x]) - lower, ww);
            row[x] = quint16(offset * 65535u / quint32(ww));
        }
    }
    return image;
}

QImage ImageLabel::AdjustContrastAndBrightness(QImage image, float contrast, float bright)
{
    contrast = qBound(0.0f, contrast, 1.0f);
    const int delta = int(65535 * qBound(-1.0f, bright, 1.0f));
    for (int y = 0; y < image.height(); ++y)
    {
        auto *row = reinterpret_cast<quint16 *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            const int gray = int(row[x] + (row[x] - 32767.5) * contrast * 10 + delta);
            row[x] = quint16(qBound(0, gray, 65535));
        }
    }
    return image;
}

//右键菜单
void ImageLabel::contextMenuEvent(QContextMenuEvent *event)
{
    QPoint pos = event->pos();
    pos = this->mapToGlobal(pos);
    QMenu *menu = new QMenu(this);

    QAction *loadImage = new QAction(this);
    loadImage->setText("加载测试图片");
    connect(loadImage, &QAction::triggered, this, &ImageLabel::OnSelectImage);
    menu->addAction(loadImage);
    menu->exec(pos);
}

void ImageLabel::set_def_WWWL()
{
    DIY_LOG(LOG_INFO, QString("ori WW, WL: %1, %2").arg(WW).arg(WL));
    //calculate ww and wl.
    quint32 min_val, max_val;
    getImagePixelsMaxMin(Image, max_val, min_val);
    // 纯色图采用全灰阶窗口，保留原灰度并避免窗宽为零。
    if (min_val == max_val)
    {
        min_val = 0;
        max_val = 65535;
    }
    WW = max_val - min_val;
    WL = (max_val + min_val) / 2;

    DIY_LOG(LOG_INFO, QString("updated WW, WL: %1, %2").arg(WW).arg(WL));

    Image=getWWWLImage(Image,WW,WL);
    emit wwwlChanged(WW,WL);
}
