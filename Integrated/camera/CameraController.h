#pragma once
#include <QThread>
#include <QImage>
#include <QMutex>
#include <atomic>
#include "MvCameraControl.h"
class CameraController:public QThread {
 Q_OBJECT
public:
 explicit CameraController(QObject*p=nullptr); ~CameraController();
 QStringList enumerate(); bool open(int index); void close(); bool connected()const{return handle!=nullptr;}
 void begin(); void stop(); void parameters(double exposure,bool automatic,double gain); void readParameters();
 QImage latest();
 void cancelShot(){if(single){shotCancelled=true;running=false;}}
 bool shoot(quint64 ticket, const QString& path = {});
signals:
 void shotFinished(quint64,QString,QImage,QString);
 void log(QString); void frameReady(); void parametersRead(double exposure,double gain,bool automatic); void stateChanged();
protected: void run()override;
private:
 MV_CC_DEVICE_INFO_LIST devices{}; void*handle=nullptr; std::atomic_bool running{false}; bool initialized=false;
 std::atomic_bool shotCancelled{false};
 bool single=false; quint64 shotTicket=0; QString shotPath,shotError; QImage shotImage;
 QMutex imageMutex; QImage image;
 bool check(int result,const QString& action);
};
