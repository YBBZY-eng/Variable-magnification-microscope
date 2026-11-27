#pragma once
#include "Act420Controller.h"
#include <array>
#include "scan/ScanPlan.h"
class MotionWorker : public QObject {
    Q_OBJECT
    Act420Controller localDevice;
    Act420Controller& device;
    QTimer* timer=nullptr;
    bool ready=false;
    int normalPollMs=200;
    static constexpr int stopPollMs=40;
    static constexpr int stopRetryMs=160;
    struct StopWatch {
        bool pending=false, retried=false;
        QElapsedTimer elapsed;
    };
    std::array<StopWatch,3> stops{};
    int jogging=-1;
    int homeAxis=-1;
    QVector<double> homeDirections;
    double homeSpeed=0;
    bool homeInProgress=false;
    QElapsedTimer homeClock;
    int jogDirection=0;
    int observedAxis=-1;
    void logAxis(const MotionState& s,int axis,QString phase){
        const auto& a=s.axes[axis];
        emit event(QString("%1 %2轴：指令 %3 counts，反馈 %4 mm，状态字 0x%5")
            .arg(phase).arg(QString("XYZ").at(axis)).arg(a.counts)
            .arg(a.position,0,'f',3).arg(a.flags,4,16,QChar('0')));
    }
    ScanPlan scan;
    quint64 job=0;
    int index=0;
    enum class Phase { SendX, WaitX, SendY, WaitY, Settle, Exposure };
    Phase phase=Phase::SendX;
    double scanSpeed=0;
    QString folder;
    QElapsedTimer deadline,stable;
    static constexpr double toleranceMm=0.0005;
    bool matches(const AxisState& a,double v)const{return (a.flags&MASK_MOTION_DONE)&&std::abs(a.position-v)<=toleranceMm;}
    void scanChecks(const MotionState& s){
        if(s.global&(MASK_ESTOP|MASK_ERROR_MSG|MASK_JOYSTICK_ENABLE))throw std::runtime_error("控制器联锁触发");
        for(int i=0;i<3;++i){
            const auto& a=s.axes[i];
            if(a.flags&MASK_FOLLOW_ERR)throw std::runtime_error("轴跟随误差");
            if(i==2){if(!(a.flags&MASK_MOTION_DONE))throw std::runtime_error("Z 轴正在运动");continue;}
            if(!(a.flags&1)||!a.scale||!(a.flags&MASK_RI_FOUND)||!std::isfinite(a.position)||
               !std::isfinite(a.maximumSpeed)||!(scanSpeed>0&&scanSpeed<=a.maximumSpeed))
                throw std::runtime_error("XY 轴反馈、原点、使能或速度无效");
            if(a.flags&(MASK_POS_LIMIT|MASK_NEG_LIMIT|MASK_SoftPoslimit|MASK_SoftNeglimit))throw std::runtime_error("XY 限位触发");
        }
        auto msg=scan.travelError(s);if(!msg.isEmpty())throw std::runtime_error(msg.toUtf8().constData());
    }
    void finishScan(QString reason){
        if(!job)return;
        auto id=job;job=0;emit scanFinished(id,reason);
    }
    void abortScan(QString reason){
        if(!job)return;
        finishScan(reason);halt(-1);
    }
    void tickScan(const MotionState& s){
        if(!job)return;
        try{
            scanChecks(s);
            if(deadline.elapsed()>60000)throw std::runtime_error("扫描位置或采集超时");
            const auto& tile=scan.tiles[index];const auto p=tile.target;
            int axis=(phase==Phase::SendX||phase==Phase::WaitX)?0:1;
            if(phase==Phase::SendX||phase==Phase::SendY){
                if(!(s.axes[0].flags&MASK_MOTION_DONE)||!(s.axes[1].flags&MASK_MOTION_DONE))throw std::runtime_error("扫描外部运动");
                if(!matches(s.axes[axis],axis?p.y():p.x()))device.execute("scanAxis",axis,{p.x(),p.y(),0},scanSpeed);
                phase=axis?Phase::WaitY:Phase::WaitX;deadline.restart();return;
            }
            if(phase==Phase::WaitX||phase==Phase::WaitY){
                if(!matches(s.axes[axis],axis?p.y():p.x()))return;
                phase=axis?Phase::Settle:Phase::SendY;stable.restart();return;
            }
            if(!matches(s.axes[0],p.x())||!matches(s.axes[1],p.y()))throw std::runtime_error("到位后坐标发生变化");
            if(phase==Phase::Settle&&stable.elapsed()>=300){
                phase=Phase::Exposure;deadline.restart();emit expose(job,index,QDir(folder).filePath(QString("tile_%1_r%2_c%3.png").arg(index+1,4,10,QChar('0')).arg(tile.row+1).arg(tile.col+1)));
            }
        }catch(const std::exception& e){abortScan(QString::fromUtf8(e.what()));}
    }
public:
    explicit MotionWorker(Act420Controller* backend=nullptr):device(backend?*backend:localDevice){}
public slots:
    void readWorkPosition(quint64 token){
        try{
            if(!ready||job||homeAxis>=0||jogging>=0)throw std::runtime_error("设备未就绪");
            const auto s=device.snapshot();
            if(s.global&(MASK_ESTOP|MASK_ERROR_MSG|MASK_JOYSTICK_ENABLE))throw std::runtime_error("控制器联锁");
            QVector<double> position;
            for(int i=0;i<3;++i){
                const auto& a=s.axes[i];
                if(!a.scale||!std::isfinite(a.position)||!(a.flags&MASK_MOTION_DONE)||(a.flags&MASK_FOLLOW_ERR)||stops[i].pending)
                    throw std::runtime_error("请等待 XYZ 静止并确认实际反馈有效");
                position.append(a.position);
            }
            emit workPosition(token,position,{});
        }catch(const std::exception& e){emit workPosition(token,{},QString::fromUtf8(e.what()));}
    }
    void readScanOrigin(){
        try{
            if(!ready||job||homeAxis>=0||jogging>=0)throw std::runtime_error("控制器未就绪");
            auto s=device.snapshot();
            if(s.global&(MASK_ESTOP|MASK_JOYSTICK_ENABLE|MASK_ERROR_MSG))throw std::runtime_error("控制器联锁");
            for(int i=0;i<2;++i){
                const auto& a=s.axes[i];
                if(stops[i].pending||!a.scale||!(a.flags&MASK_RI_FOUND)||!(a.flags&MASK_MOTION_DONE)||
                   (a.flags&MASK_FOLLOW_ERR)||!std::isfinite(a.position))throw std::runtime_error("XY 光栅、归零或静止状态未确认");
            }
            emit originRead(QPointF(s.axes[0].position,s.axes[1].position),{});
        }catch(const std::exception& e){emit originRead({},QString::fromUtf8(e.what()));}
    }
    void beginScan(quint64 id,ScanPlan p,double speed,QString path){
        if(job||!ready||homeAxis>=0||jogging>=0||p.tiles.isEmpty()||!p.error.isEmpty()||
           std::any_of(stops.begin(),stops.end(),[](const StopWatch& s){return s.pending;})){
            emit scanFinished(id,"控制器未就绪");return;
        }
        scan=std::move(p);job=id;index=0;phase=Phase::SendX;scanSpeed=speed;folder=path;deadline.start();
        try{tickScan(device.snapshot());}catch(const std::exception& e){abortScan(QString::fromUtf8(e.what()));}
    }
    void frameSaved(quint64 id,int n,QString file,QString error){
        if(!job||id!=job||n!=index||phase!=Phase::Exposure)return;
        if(!error.isEmpty()){abortScan(error);return;}
        try{
            auto s=device.snapshot();scanChecks(s);auto& tile=scan.tiles[index];
            if(!matches(s.axes[0],tile.target.x())||!matches(s.axes[1],tile.target.y()))throw std::runtime_error("拍摄后坐标未确认");
            tile.feedback={s.axes[0].position,s.axes[1].position};tile.file=file;
            QFile csv(QDir(folder).filePath("positions.csv"));
            if(!csv.open(QIODevice::Append))throw std::runtime_error("坐标日志无法打开");
            QByteArray row;if(index==0)row="number,row,col,target_x_mm,target_y_mm,actual_x_mm,actual_y_mm,file\n";
            row+=QString("%1,%2,%3,%4,%5,%6,%7,%8\n").arg(index+1).arg(tile.row+1).arg(tile.col+1).arg(tile.target.x(),0,'f',8).arg(tile.target.y(),0,'f',8).arg(tile.feedback.x(),0,'f',8).arg(tile.feedback.y(),0,'f',8).arg(QFileInfo(file).fileName()).toUtf8();
            if(csv.write(row)!=row.size()||!csv.flush())throw std::runtime_error("坐标保存失败");
            emit recorded(job,index,tile.feedback,file);
            if(++index==scan.tiles.size()){finishScan({});return;}
            phase=Phase::SendX;deadline.restart();
        }catch(const std::exception& e){abortScan(QString::fromUtf8(e.what()));}
    }

    void enableOutputs(){
        if(!ready){emit event("使能失败：设备状态未知");return;}
        try{device.enableOutputs();emit event("控制器脉冲使能 rc=0");refresh();}
        catch(const std::exception& e){emit event(QString::fromUtf8(e.what()));}
    }
    void probe(){
        try { emit event("SDK "+device.version()); }
        catch(const std::exception& e){ emit event(e.what()); }
    }
    void open(bool,int interval){
        if(timer) return;
        try{
            device.open();
            try{emit event("Z 原点来源："+device.zReferenceSource());}
            catch(const std::exception& e){emit event("读取 Z 原点来源失败："+QString::fromUtf8(e.what()));}
            timer=new QTimer(this);
            connect(timer,&QTimer::timeout,this,&MotionWorker::refresh);
            normalPollMs=interval;
            timer->setTimerType(Qt::PreciseTimer);
            timer->start(interval);
            ready=true; emit event("ACT420 初始化 rc=0");refresh();
        }catch(const std::exception& e){emit event(e.what());emit display("初始化失败");}
    }
    void halt(int axis){
        if(job){finishScan("扫描已停止");axis=-1;}
        homeAxis=-1;
        if(jogging>=0 && (axis<0 || axis==jogging)){
            try{device.jogEnd();}catch(const std::exception& e){ready=false;emit event(e.what());}
            jogging=-1;
        }
        for(int i=0;i<3;i++) if(axis<0 || axis==i){
            try{
                device.stop(i);
                if(ready){
                    stops[i].pending=true;
                    stops[i].retried=false;
                    stops[i].elapsed.start();
                    if(timer && timer->isActive()) timer->setInterval(stopPollMs);
                }
            }catch(const std::exception& e){ready=false;emit event(e.what());emit display("停止指令失败 · 状态未知");}
        }
        emit event(QString("软件停止 axis=%1").arg(axis));
    }
    void refresh(){
        if(!ready)return;
        try{
            auto s=device.snapshot();
            for(int i=0;i<3;i++){
                auto& stop=stops[i];
                if(!stop.pending) continue;
                if(s.axes[i].flags & MASK_MOTION_DONE){
                    stop.pending=false;
                    emit event(QString("%1 轴反馈已停止").arg(QString("XYZ").at(i)));
                }else if(!stop.retried && stop.elapsed.elapsed()>=stopRetryMs){
                    stop.retried=true;
                    device.stop(i);
                    emit event(QString("%1 轴未确认停止，已重发减速停止").arg(QString("XYZ").at(i)));
                }
            }
            bool fastPoll=false;
            for(const auto& stop:stops)
                if(stop.pending && stop.elapsed.elapsed()<1000) fastPoll=true;
            const int interval=fastPoll?stopPollMs:normalPollMs;
            if(timer->interval()!=interval)timer->setInterval(interval);
            if(homeAxis>=0){
                auto f=s.axes[homeAxis].flags;
                if((s.global&MASK_ESTOP) || !(f&1) || (f&(MASK_RI_FAILED|MASK_FOLLOW_ERR)) || homeClock.elapsed()>60000){
                    halt(-1);emit event("找原点序列中止");
                }else if(!(f&MASK_MOTION_DONE) || !(f&MASK_RI_FOUND)){
                    homeInProgress=true;
                }else if(homeInProgress){
                    if(++homeAxis==3){homeAxis=-1;emit event("XYZ 已回原点");}
                    else{homeInProgress=false;homeClock.restart();device.execute("home",homeAxis,homeDirections,homeSpeed);}
                }
            }
            if(jogging>=0){
                auto f=s.axes[jogging].flags;
                if((s.global&MASK_ESTOP)||!(f&1)||(f&MASK_FOLLOW_ERR)||(f&(jogDirection>0?(MASK_POS_LIMIT|MASK_SoftPoslimit):(MASK_NEG_LIMIT|MASK_SoftNeglimit))))halt(jogging);
            }
            if(observedAxis>=0){
                logAxis(s,observedAxis,"运动采样");
                if(jogging<0 && (s.axes[observedAxis].flags&MASK_MOTION_DONE)) observedAxis=-1;
            }
            tickScan(s);emit sample(s);
        }catch(const std::exception& e){ready=false;halt(-1);timer->stop();emit event(e.what());emit display("通信异常 · 状态未知");}
    }
    void move(QString kind,int axis,QVector<double> values,double speed){
        if(!ready||job)return;
        emit event(QString("%1 axis=%2 XYZ=(%3,%4,%5) speed=%6").arg(kind).arg(axis).arg(values.value(0)).arg(values.value(1)).arg(values.value(2)).arg(speed));
        try{
            for(const auto& stop:stops) if(stop.pending){emit event("等待停止反馈");return;}
            if(homeAxis>=0){emit event("正在找原点");return;}
            if(kind=="sequence"){
                homeAxis=0;homeDirections=values;homeSpeed=speed;homeInProgress=false;homeClock.start();kind="home";
            }
            if(kind=="jog"){jogging=axis;jogDirection=values[axis]>0?1:-1;}
            if(kind=="jog" || kind=="step") logAxis(device.snapshot(),axis,"请求前");
            device.execute(kind,axis,values,speed);
            if(kind=="jog" || kind=="step") observedAxis=axis;
            emit event("运动指令 rc=0");}
        catch(const std::exception& e){halt(-1);emit event(e.what());}
    }
    void close(){
        if(timer){timer->stop();halt(-1);timer->deleteLater();timer=nullptr;}
        ready=false;observedAxis=-1;stops={};
        try{device.close();emit display("未连接");}catch(const std::exception& e){emit event(e.what());emit display("关闭失败");}
    }
signals:
    void originRead(QPointF,QString);
    void workPosition(quint64,QVector<double>,QString);
    void expose(quint64,int,QString);
    void recorded(quint64,int,QPointF,QString);
    void scanFinished(quint64,QString);
    void event(QString);
    void display(QString);
    void sample(MotionState);
};
