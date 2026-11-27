#pragma once
#include "ScanPlan.h"
#include <QImage>
struct StitchResult { QImage image; QList<QRectF> footprints; QString error; };
StitchResult stitchTiles(const ScanPlan& plan);
QString saveMosaic(const QImage& image,const QString& path);