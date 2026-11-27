#pragma once
#include "MotionPanel.h"
#include "ImageView.h"
#include "scan/ScanPlan.h"
#include "camera/CameraController.h"
#include "lens/LensController.h"

class ScanPanel : public QObject {
    Q_OBJECT
public:
    ScanPanel(QGroupBox*, QGraphicsView*, ImageView*, QTabWidget*, QLabel*, QHBoxLayout*, MotionPanel*, CameraController*, LensController*);
    void updateZoom(std::optional<double>);
    bool busy() const {return scanning||stitching;}
signals:
    void task(QString);
    void lockOptics(bool);
private:
    MotionPanel* motion;
    CameraController* camera;
    LensController* lens;
    QGraphicsView* route;
    ImageView* viewer;
    QTabWidget* images;
    QLabel* info;
    QGraphicsScene scene;
    QSpinBox *rows,*cols,*ox,*oy;
    QLabel *fieldLabel,*spacing,*originLabel,*bounds,*check,*progress;
    QPushButton *start,*stop,*stitch,*calibrate,*setOrigin,*clearOrigin,*openFolder,*saveResult;
    QGroupBox* box;
    std::optional<double> zoom;
    std::optional<QPointF> origin;
    FieldCalibration field;
    ScanPlan plan,run;
    quint64 ticket=0;
    int pendingIndex=-1;
    bool cancelRequested=false;
    int completed=0;
    bool scanning=false,stitching=false;
    QString directory;
    QImage result;
    void recalculate();
    void drawRoute();
    void setField();
    void controls();
    void startScan();
    void cancelScan();
};