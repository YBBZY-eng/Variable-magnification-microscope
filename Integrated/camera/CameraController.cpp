#include "CameraController.h"
#include <QMutexLocker>
#include <QElapsedTimer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>
CameraController::CameraController(QObject*p):QThread(p){initialized=MV_CC_Initialize()==MV_OK;
 connect(this,&QThread::finished,this,[this]{if(single){single=false;emit shotFinished(shotTicket,shotPath,shotImage,shotError);shotImage={};}emit stateChanged();});
}
CameraController::~CameraController(){close();if(initialized)MV_CC_Finalize();}
bool CameraController::check(int r,const QString&a){if(r!=MV_OK)emit log(a+QString(" 失败：0x%1").arg((unsigned)r,8,16,QChar('0')));return r==MV_OK;}
QStringList CameraController::enumerate(){QStringList names;if(connected())return names;if(!initialized){emit log("SDK 初始化失败");return names;}devices={};if(!check(MV_CC_EnumDevices(MV_USB_DEVICE|MV_GIGE_DEVICE,&devices),"枚举"))return names;for(unsigned i=0;i<devices.nDeviceNum;i++){auto*d=devices.pDeviceInfo[i];if (d->nTLayerType == MV_USB_DEVICE) {
    const auto& usb = d->SpecialInfo.stUsb3VInfo;
    const QString serial = QString::fromLocal8Bit(reinterpret_cast<const char*>(usb.chSerialNumber));
    const QString reportedModel = QString::fromLocal8Bit(reinterpret_cast<const char*>(usb.chModelName));
    // User-confirmed display name for this specific camera.
    const QString displayModel = serial == QStringLiteral("DA0110418")
        ? QStringLiteral("MV-CH050-10UC") : reportedModel;
    names << QString("%1 | %2").arg(displayModel, serial);
}else names<<QString("GigE %1").arg((char*)d->SpecialInfo.stGigEInfo.chModelName);}emit log(QString("相机枚举：%1 台").arg(names.size()));return names;}
bool CameraController::open(int i){if(connected()||i<0||(unsigned)i>=devices.nDeviceNum)return false;if(!check(MV_CC_CreateHandle(&handle,devices.pDeviceInfo[i]),"创建句柄")){handle=nullptr;return false;}if(!check(MV_CC_OpenDevice(handle),"打开相机")){MV_CC_DestroyHandle(handle);handle=nullptr;return false;}check(MV_CC_SetEnumValue(handle,"TriggerMode",0),"关闭触发模式");emit log("相机已连接");readParameters();emit stateChanged();return true;}
void CameraController::close(){stop();{QMutexLocker lock(&imageMutex);image={};}if(handle){check(MV_CC_CloseDevice(handle),"关闭相机");MV_CC_DestroyHandle(handle);handle=nullptr;}emit stateChanged();}
void CameraController::begin(){if(!handle||single||isRunning())return;if(!check(MV_CC_SetEnumValue(handle,"TriggerMode",0),"连续采集模式"))return;if(!check(MV_CC_StartGrabbing(handle),"开始采集"))return;running=true;start();emit stateChanged();}
void CameraController::stop(){running=false;wait();if(handle)MV_CC_StopGrabbing(handle);emit stateChanged();}
void CameraController::readParameters(){if(!handle||isRunning())return;MVCC_FLOATVALUE e{},g{};MVCC_ENUMVALUE a{};if(check(MV_CC_GetFloatValue(handle,"ExposureTime",&e),"读取曝光")&&check(MV_CC_GetFloatValue(handle,"Gain",&g),"读取增益")){MV_CC_GetEnumValue(handle,"ExposureAuto",&a);emit parametersRead(e.fCurValue,g.fCurValue,a.nCurValue!=0);emit log(QString("曝光 %1 us；增益 %2；自动曝光 %3").arg(e.fCurValue).arg(g.fCurValue).arg(a.nCurValue));}}
void CameraController::parameters(double e,bool a,double g){if(!handle||isRunning()){emit log("请停止采集后设置参数");return;}check(MV_CC_SetEnumValue(handle,"ExposureAuto",a?2:0),"设置自动曝光");if(!a)check(MV_CC_SetFloatValue(handle,"ExposureTime",float(e)),"设置曝光");check(MV_CC_SetFloatValue(handle,"Gain",float(g)),"设置增益");readParameters();}
QImage CameraController::latest(){QMutexLocker lock(&imageMutex);return image;}
bool CameraController::shoot(quint64 ticket,const QString& path){
 if(!handle||single||isRunning())return false;
 single=true;shotCancelled=false;shotTicket=ticket;shotPath=path;shotImage={};shotError.clear();running=true;start();emit stateChanged();return true;
}
void CameraController::run(){
 bool grabbing=false;
 if(single){
     auto command=[&](int rc,const char* name){if(!check(rc,name)){shotError=name;return false;}return true;};
     if(command(MV_CC_SetEnumValue(handle,"TriggerMode",1),"设置触发模式") &&
        command(MV_CC_SetEnumValueByString(handle,"TriggerSource","Software"),"设置软件触发") &&
        command(MV_CC_StartGrabbing(handle),"启动单帧取流")){
         grabbing=true;
         if(command(MV_CC_ClearImageBuffer(handle),"清除历史帧") && running)
             command(MV_CC_SetCommandValue(handle,"TriggerSoftware"),"发送软触发");
     }
     if(!shotError.isEmpty())running=false;
 }
 QElapsedTimer report,notify;report.start();notify.start();int frames=0,errors=0;bool savedBlack=false;
 while(running){MV_FRAME_OUT f{};int r=MV_CC_GetImageBuffer(handle,&f,single?2000:500);if(r!=MV_OK){if(single){shotError="软触发取帧超时或失败";break;}if(++errors==1||errors%10==0)check(r,"取帧");continue;}errors=0;auto&info=f.stFrameInfo;QByteArray rgb(int(info.nWidth)*int(info.nHeight)*3,Qt::Uninitialized);MV_CC_PIXEL_CONVERT_PARAM_EX p{};p.nWidth=info.nWidth;p.nHeight=info.nHeight;p.enSrcPixelType=info.enPixelType;p.pSrcData=f.pBufAddr;p.nSrcDataLen=info.nFrameLen;p.enDstPixelType=PixelType_Gvsp_RGB8_Packed;p.pDstBuffer=(unsigned char*)rgb.data();p.nDstBufferSize=rgb.size();r=MV_CC_ConvertPixelTypeEx(handle,&p);
 if(r==MV_OK){QImage copy=QImage((uchar*)rgb.data(),info.nWidth,info.nHeight,info.nWidth*3,QImage::Format_RGB888).copy();unsigned char maxValue=0;for(auto c:rgb)maxValue=qMax(maxValue,(unsigned char)c);if(maxValue<5&&!savedBlack){QDir().mkpath("logs");QString base="logs/black_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz");QFile raw(base+".raw");bool ok=raw.open(QIODevice::WriteOnly)&&raw.write((char*)f.pBufAddr,info.nFrameLen)==info.nFrameLen;copy.save(base+".png");MVCC_FLOATVALUE e{},g{};int er=MV_CC_GetFloatValue(handle,"ExposureTime",&e),gr=MV_CC_GetFloatValue(handle,"Gain",&g);QFile meta(base+".txt");if(meta.open(QIODevice::WriteOnly)){QTextStream s(&meta);s<<"width="<<info.nWidth<<" height="<<info.nHeight<<" pixelFormat="<<unsigned(info.enPixelType)<<" exposure="<<e.fCurValue<<" exposureStatus="<<er<<" gain="<<g.fCurValue<<" gainStatus="<<gr;}emit log(ok?"检测到近黑图像，已保存原始帧与参数："+base:"近黑图像原始帧保存失败");savedBlack=true;}{QMutexLocker lock(&imageMutex);image=copy;}if(single){shotImage=copy;running=false;}if(single||notify.elapsed()>=40){emit frameReady();notify.restart();}frames++;if(report.elapsed()>=1000){emit log(QString("采集 %1×%2 | %3 fps | 像素格式 0x%4").arg(info.nWidth).arg(info.nHeight).arg(frames*1000.0/report.elapsed(),0,'f',1).arg(unsigned(info.enPixelType),0,16));frames=0;report.restart();}}
 else {check(r,"像素转换");if(single){shotError="像素转换失败";running=false;}}MV_CC_FreeImageBuffer(handle,&f);
 }
 if(single){
    if(grabbing)check(MV_CC_StopGrabbing(handle),"结束单帧取流");
    check(MV_CC_SetEnumValue(handle,"TriggerMode",0),"恢复连续模式");
    if(shotCancelled)shotError="单次拍摄已取消";
    if(shotImage.isNull()&&shotError.isEmpty())shotError="未获得有效帧";
    if(shotError.isEmpty()&&!shotPath.isEmpty()&&!shotImage.save(shotPath,"PNG"))shotError="原始图像写入失败";
    running=false;
 }
}

