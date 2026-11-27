#pragma once
#include "MotionWorker.h"
class MotionController : public QObject {
    Q_OBJECT
    QThread thread;
    MotionWorker* worker=new MotionWorker;
public:
    MotionController(){
        worker->moveToThread(&thread);
        connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
        connect(this,&MotionController::probe,worker,&MotionWorker::probe);
        connect(this,&MotionController::open,worker,&MotionWorker::open);
        connect(this,&MotionController::close,worker,&MotionWorker::close);
        connect(worker,&MotionWorker::event,this,&MotionController::log);
        connect(worker,&MotionWorker::display,this,&MotionController::state);
        connect(worker,&MotionWorker::sample,this,&MotionController::sample);
        connect(this,&MotionController::move,worker,&MotionWorker::move);
        connect(this,&MotionController::halt,worker,&MotionWorker::halt);
        connect(this,&MotionController::enableOutputs,worker,&MotionWorker::enableOutputs);
        connect(this,&MotionController::requestOrigin,worker,&MotionWorker::readScanOrigin);
        connect(worker,&MotionWorker::originRead,this,&MotionController::originRead);
        connect(this,&MotionController::beginScan,worker,&MotionWorker::beginScan);
        connect(this,&MotionController::frameSaved,worker,&MotionWorker::frameSaved);
        connect(worker,&MotionWorker::expose,this,&MotionController::expose);
        connect(worker,&MotionWorker::recorded,this,&MotionController::recorded);
        connect(worker,&MotionWorker::scanFinished,this,&MotionController::scanFinished);
        connect(this,&MotionController::requestWorkPosition,worker,&MotionWorker::readWorkPosition);
        connect(worker,&MotionWorker::workPosition,this,&MotionController::workPosition);
        thread.start();
    }
    ~MotionController(){
        QMetaObject::invokeMethod(worker,&MotionWorker::close,Qt::BlockingQueuedConnection);
        thread.quit(); thread.wait();
    }
signals:
    void requestWorkPosition(quint64);
    void workPosition(quint64,QVector<double>,QString);
    void requestOrigin();
    void originRead(QPointF,QString);
    void beginScan(quint64,ScanPlan,double,QString);
    void frameSaved(quint64,int,QString,QString);
    void expose(quint64,int,QString);
    void recorded(quint64,int,QPointF,QString);
    void scanFinished(quint64,QString);
    void sample(MotionState);
    void move(QString kind,int axis,QVector<double> values,double speed);
    void halt(int axis);
    void enableOutputs();
    void probe();
    void open(bool simulated,int interval);
    void close();
    void log(QString);
    void state(QString);
};

