#include "LensController.h"
#include <cmath>
#include "Protocol.h"
LensController::LensController(QObject*p):QObject(p){
 timeout.setSingleShot(true);
 connect(&timeout,&QTimer::timeout,this,[this]{if(!resetFault)motorStatus="反馈超时";waiting=false;verifyingReset=false;confirmed=false;emit actualUnavailable();emit log(resetLock?"运动状态未确认：等待超时，运动控制保持锁定。确认镜头停止后，点击确认按钮读取倍率。":"倍率反馈超时");emit stateChanged();});
 connect(&port,&QSerialPort::readyRead,this,&LensController::receive);
 connect(&port,&QSerialPort::errorOccurred,this,[this](QSerialPort::SerialPortError e){if(e!=QSerialPort::NoError){confirmed=false;emit stateChanged();emit log("串口错误："+port.errorString());if(e==QSerialPort::ResourceError)close();}});
}
QByteArray LensController::frame(unsigned char c,unsigned short v){QByteArray b;b.append(char(0xAB));b.append(char(c));b.append(char(v>>8));b.append(char(v&255));b.append(char(0xCD));return b;}
bool LensController::open(const QString& n){close();port.setPortName(n);port.setBaudRate(9600);port.setDataBits(QSerialPort::Data8);port.setParity(QSerialPort::NoParity);port.setStopBits(QSerialPort::OneStop);port.setFlowControl(QSerialPort::NoFlowControl);bool ok=port.open(QIODevice::ReadWrite);emit log(ok?"串口已打开（尚未确认镜头响应）："+n:port.errorString());emit stateChanged();if(ok)query();return ok;}
void LensController::close(){resetFault=false;motorStatus="未知";timeout.stop();waiting=false;confirmed=false;buffer.clear();if(port.isOpen())port.close();resetLock=false;verifyingReset=false;emit actualUnavailable();emit stateChanged();}
bool LensController::send(unsigned char c,unsigned short v){if(!connected()){emit log("串口未连接");return false;}auto b=frame(c,v);if(port.write(b)!=b.size()){emit log("串口发送失败或不完整");return false;}emit log("TX "+b.toHex(' ').toUpper());return true;}
void LensController::query(){if(!connected()||waiting||resetLock)return;buffer.clear();emit actualUnavailable();waiting=send(0x21,10);if(waiting)timeout.start(2000);else confirmed=false;emit stateChanged();}
void LensController::setZoom(double target,const std::function<bool(unsigned short)>& confirm){
 auto ticks=calibration.command(target);
 if(!ticks){emit log("倍率超出控制范围或校准配置无效");return;}
 if(!connected() || locked() || waiting || !confirm(*ticks))return;
 if(!connected() || locked() || waiting)return;
 beginResetFeedback();
 zoomMotion=true;
 if(!send(0x11,*ticks)){motorStatus="异常";timeout.stop();emit stateChanged();}
}
void LensController::beginResetFeedback(){
 buffer.clear();
 zoomMotion=false; pulseNormal=false; motorStatus="运行中";
 resetZoomValid=false;
 resetMotorNormal=false;
 resetFault=false;
 resetLock=true;
 timeout.start(30000);
 emit actualUnavailable();
 emit stateChanged();
}
void LensController::reset(){
 if(!connected() || resetLock || waiting) return;
 beginResetFeedback();
 if(send(0xE5,10)) emit log("正在复位，等待镜头返回电机状态和剩余脉冲");
 else {timeout.stop();emit stateChanged();}
}void LensController::confirmStopped(){
 if(!connected() || !awaitingStopConfirmation()) return;
 buffer.clear();
 verifyingReset=send(0x21,10);
 waiting=verifyingReset;
 if(waiting) timeout.start(2000);
 emit stateChanged();
}
void LensController::receive(){acceptBytes(port.readAll());}
void LensController::acceptBytes(const QByteArray& bytes){
 emit log("RX "+bytes.toHex(' ').toUpper());
 for(const auto& f:extractFrames(buffer,bytes)){
  const auto command=static_cast<unsigned char>(f[1]);
  const int value=(static_cast<unsigned char>(f[2])<<8)|static_cast<unsigned char>(f[3]);
  if(command==0x53){
   const double zoom=value/100.0;
   const bool valid=zoom>=0.6 && zoom<=7.2;
   confirmed=connected() && valid;
   if(resetLock) resetZoomValid=valid;
   if(valid){
    if(resetLock && !verifyingReset) motionRaw=zoom;
    else emit actual(zoom);
    if(verifyingReset){
     verifyingReset=false;
     resetLock=false;
     resetFault=false; motorStatus="待状态反馈";
     emit log("已人工确认镜头停止，倍率读回有效，解除运动锁定");
    }
   }else{
    emit actualUnavailable();
    emit log(QString("倍率反馈超出范围：%1 X").arg(zoom));
   }
   if(!resetLock){waiting=false;timeout.stop();}
  }else if(command==0x57){
   resetMotorNormal=value==0;
   motorStatus=resetMotorNormal && !resetFault ? "正常":"异常";
   if(!resetMotorNormal){resetFault=true;resetLock=true;emit actualUnavailable();emit log(QString("镜头返回电机异常，状态值 %1").arg(value));}
  }else if(command==0x54){
   pulseNormal=value==0;
   if(value!=0){motorStatus="异常";resetFault=true;resetLock=true;emit actualUnavailable();emit log(QString("镜头返回误差脉冲 %1，运动状态异常").arg(value));}
  }else if(resetLock && command==(zoomMotion?0x52:0x51)){
   if(value==0 && resetZoomValid && resetMotorNormal && (!zoomMotion || pulseNormal) && !resetFault){
    resetLock=false;
    verifyingReset=false;
    waiting=false;
    timeout.stop();
    emit actual(motionRaw);
    emit log("镜头运动完成，电机状态正常，剩余脉冲为零");
   }
  }else{
   emit log("未处理状态帧："+f.toHex(' ').toUpper());
  }
  emit stateChanged();
 }
}
