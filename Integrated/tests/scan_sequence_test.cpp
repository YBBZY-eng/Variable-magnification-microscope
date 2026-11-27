#include "Motion/MotionWorker.h"
#include <iostream>

// This test drives the production scan sequence with delayed in-memory encoder feedback.
class BenchStage final : public Act420Controller {
public:
    MotionState state;
    int moving=-1, ticks=0, commands=0, stops=0;
    double destination=0;
    BenchStage(){for(auto& a:state.axes){a.flags=1|MASK_RI_FOUND|MASK_MOTION_DONE;a.scale=true;a.lower=-10;a.upper=30;a.maximumSpeed=2;}}
    void open() override {}
    void close() override {}
    QString zReferenceSource() override{return "fixture";}
    void stop(int) override {++stops;moving=-1;}
    MotionState snapshot() override {
        if(moving>=0&&++ticks==4){auto& a=state.axes[moving];a.flags|=MASK_MOTION_DONE;a.position=destination+.0001;moving=-1;}
        return state;
    }
    void execute(QString kind,int axis,QVector<double> values,double) override{
        if(kind!="scanAxis"||axis>1||moving!=-1)throw std::runtime_error("unexpected test move");
        ++commands;moving=axis;ticks=0;destination=values[axis];state.axes[axis].flags&=~MASK_MOTION_DONE;
    }
};
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);BenchStage stage;MotionWorker worker(&stage);worker.open(false,10);
    FieldCalibration f{3,2,1.5,{200,150},1,1};auto p=ScanPlan::make(f,QPointF(1,2),2,2,15,15,1,1,stage.state);
    bool originSeen=false;
    QObject::connect(&worker,&MotionWorker::originRead,&app,[&](QPointF xy,QString error){originSeen=error.isEmpty()&&xy==QPointF(1.234,2.345);});
    stage.state.axes[0].position=1.234;stage.state.axes[1].position=2.345;worker.readScanOrigin();
    if(!originSeen)return 5;
    bool gotZero=false, rejected=false;
    QObject::connect(&worker,&MotionWorker::workPosition,&app,[&](quint64 token,QVector<double> xyz,QString error){
        if(token==41)gotZero=error.isEmpty()&&xyz==QVector<double>{1.234,2.345,-0.5};
        if(token==42)rejected=xyz.isEmpty()&&!error.isEmpty();
    });
    stage.state.axes[2].position=-0.5;worker.readWorkPosition(41);
    stage.state.axes[2].flags &= ~MASK_MOTION_DONE;worker.readWorkPosition(42);
    stage.state.axes[2].flags |= MASK_MOTION_DONE;
    if(!gotZero||!rejected||stage.commands!=0)return 6;
    int shots=0,records=0;bool ok=true;QString reason;QEventLoop loop;QTemporaryDir output;
    QObject::connect(&worker,&MotionWorker::expose,&loop,[&](quint64 id,int n,QString path){
        ++shots;ok &= stage.moving==-1&&std::abs(stage.state.axes[0].position-p.tiles[n].target.x())<=.0005;
        if(id==2){worker.halt(-1);worker.frameSaved(id,n,path,{});return;}
        if(id==3){worker.frameSaved(id,n,path,"camera failure");return;}
        worker.frameSaved(id,n,path,{});
    });
    QObject::connect(&worker,&MotionWorker::recorded,&loop,[&](quint64,int n,QPointF feedback,QString){
        ++records;ok &= feedback!=p.tiles[n].target&&feedback==QPointF(stage.state.axes[0].position,stage.state.axes[1].position);
    });
    QObject::connect(&worker,&MotionWorker::scanFinished,&loop,[&](quint64,QString err){reason=err;loop.quit();});
    QTimer timeout;timeout.setSingleShot(true);QObject::connect(&timeout,&QTimer::timeout,&loop,[&]{ok=false;loop.quit();});
    for(int id=1;id<=3;++id){
        worker.beginScan(id,p,1,output.path());timeout.start(10000);loop.exec();timeout.stop();
        if((id==1)!=reason.isEmpty())return 1;
        if(id==1&&(shots!=4||records!=4))return 2;
        for(int i=0;i<10;++i)worker.refresh();
    }
    QFile csv(output.filePath("positions.csv"));if(!csv.open(QIODevice::ReadOnly)||csv.readAll().count('\n')!=5)return 3;
    if(!ok||shots!=6||records!=4||stage.stops<6)return 4;
    std::cout<<"PASS offline scan sequence: delayed encoder feedback, actual coordinates, cancellation, late acknowledgment, capture failure\n";
}