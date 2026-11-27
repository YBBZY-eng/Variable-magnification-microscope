#pragma once
#include <QObject>
#include "Calibration.h"
#include <functional>
#include <QSerialPort>
#include <QTimer>
class LensController:public QObject {
 Q_OBJECT
public:
 explicit LensController(QObject* parent=nullptr);
 bool open(const QString& name); void close(); bool connected()const{return port.isOpen();}
 void query(); const Calibration calibration = Calibration::load();
 void setZoom(double target, const std::function<bool(unsigned short)>& confirm);
 QString motorStatus = QStringLiteral("未知"); void reset();
 void confirmStopped();
 bool awaitingStopConfirmation() const { return resetLock && !timeout.isActive(); }
 bool locked()const{return resetLock;}
 bool responseConfirmed() const { return connected() && confirmed; }
 bool awaitingResponse() const { return waiting; } 
 static QByteArray frame(unsigned char command,unsigned short value);
 // Shared receive path, also used by hardware-free protocol tests.
 void acceptBytes(const QByteArray& bytes);
signals:
 void log(QString); void actual(double); void stateChanged();
 void actualUnavailable();
private:
 friend class LensResetTest;
 double motionRaw=0;
 bool zoomMotion=false, pulseNormal=false;
 bool resetZoomValid=false, resetMotorNormal=false, resetFault=false;
 void beginResetFeedback();
 QSerialPort port; QTimer timeout; QByteArray buffer; bool resetLock=false; bool verifyingReset=false; bool waiting=false; bool confirmed=false;
 bool send(unsigned char command,unsigned short value); void receive();
};


