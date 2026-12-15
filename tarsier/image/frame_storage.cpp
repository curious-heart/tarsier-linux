#include "frame_storage.h"
#include "../common_tool_func.h"
#include "../logger.h"

#include <QSaveFile>
#include <QUuid>

FrameStorage::FrameStorage(const ImageFrame &image, bool current, const QString &parameters,
                           const QString &manufacturer, const QString &suffix)
    : frame(image), extension(suffix)
{
    id = common_tool_get_curr_dt_str() + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString label = current ? parameters : QStringLiteral("unconfirmed");
    stem = id + "_" + label + "_" + manufacturer;
    originalDirectory = QStringLiteral("./captures/") + common_tool_get_curr_date_str();
    if (!current)
        originalDirectory += "/unconfirmed";
}

bool FrameStorage::save(QString destination) const
{
    if (frame.isNull() || destination.isEmpty())
        return false;

    bool rawSaved = false;
    bool tiffSaved = false;
    QString rawDir = destination + "/" + extension.mid(1);
    if (mkpth_if_not_exists(rawDir))
    {
        QSaveFile raw(rawDir + "/" + stem + extension);
        const auto bytes = frame.view.sizeInBytes();
        rawSaved = raw.open(QIODevice::WriteOnly)
                && raw.write(frame.pixels.get(), bytes) == bytes && raw.commit();
    }
    if (mkpth_if_not_exists(destination))
    {
        QSaveFile tiff(destination + "/" + stem + ".tif");
        tiffSaved = tiff.open(QIODevice::WriteOnly) && frame.view.save(&tiff, "TIFF") && tiff.commit();
    }
    if (!rawSaved || !tiffSaved)
        DIY_LOG(LOG_ERROR, QString("PZM 保存结果：AOF=%1 TIFF=%2").arg(rawSaved).arg(tiffSaved));
    return rawSaved && tiffSaved;
}
