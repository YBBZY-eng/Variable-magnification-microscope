#pragma once
#include <QtCore>
#include "../SDK/VMA300.h"
#include <stdexcept>
#include <cmath>
#include "AxisState.h"

class Act420Controller {
    QLibrary dll{QCoreApplication::applicationDirPath()+"/VMA300.dll"};
    bool connected = false;
    template<class F> F api(const char* name) {
        auto ptr = dll.resolve(name);
        if (!ptr) throw std::runtime_error(dll.errorString().toStdString());
        return reinterpret_cast<F>(ptr);
    }
    static void check(int rc, const char* name) {
        if (rc) throw std::runtime_error(QString("%1 rc=%2").arg(name).arg(rc).toStdString());
    }
#define ACT_CALL(name, ...) check(api<decltype(&VMA300_##name)>("VMA300_" #name)(__VA_ARGS__), #name)
public:
    virtual ~Act420Controller()=default;
    QString version() {
        char value[100]{};
        ACT_CALL(get_dll_version,value);
        return QString::fromLatin1(value);
    }
    virtual void open() {
        if (connected) return;
        if (!QFileInfo::exists(QCoreApplication::applicationDirPath()+"/config/Motor/MT4200/MT4200.ini"))
            throw std::runtime_error("MT4200.ini missing");
        ACT_CALL(initial);
        connected=true;
    }
    virtual void close() {
        if (connected) { ACT_CALL(close); connected=false; }
    }

    virtual QString zReferenceSource() {
        int source[4]{};
        ACT_CALL(Get_RI_Source,source);
        switch(source[2]){
        case 0: return "光栅尺原点";
        case 1: return "正限位";
        case -1: return "负限位";
        default: return QString("未知值 %1").arg(source[2]);
        }
    }
    virtual MotionState snapshot() {
        MotionState state;
        unsigned flags[4]{};
        int scale[4]{};
        double pos[3]{}, speed[4]{};
        long counts[4]{};
        ACT_CALL(get_motion_status,&state.global);
        ACT_CALL(get_axis_status,flags);
        ACT_CALL(Get_IS_Scale,scale);
        ACT_CALL(get_scale,&pos[0],&pos[1],&pos[2]);
        ACT_CALL(get_pulse_count,counts);
        ACT_CALL(get_max_speed,speed);
        for(int i=0;i<3;i++){
            auto& a=state.axes[i];
            a.flags=flags[i]; a.position=pos[i]; a.counts=counts[i];
            a.scale=scale[i]==1; a.maximumSpeed=speed[i];
            ACT_CALL(get_soft_limit,i,&a.upper,&a.lower);
        }
        return state;
    }
    virtual void stop(int axis) { if(connected) { ACT_CALL(stop,axis,0); } }
    void enableOutputs(){
        if(!connected) throw std::runtime_error("控制器未连接");
        unsigned global{}, flags[4]{};
        ACT_CALL(get_motion_status,&global);
        ACT_CALL(get_axis_status,flags);
        if(global & (MASK_ESTOP|MASK_ERROR_MSG|MASK_JOYSTICK_ENABLE))
            throw std::runtime_error("控制器联锁，无法使能");
        for(unsigned flag:flags)
            if((flag&MASK_FOLLOW_ERR) || !(flag&MASK_MOTION_DONE))
                throw std::runtime_error("请检查各轴停止及跟随超差状态");
        ACT_CALL(enable_pulse_output,1);
    }
    void jogEnd(){ ACT_CALL(jog_stop); }
    virtual void execute(QString kind,int axis,QVector<double> values,double speed){
        if(!connected || axis<0 || axis>2 || values.size()!=3) throw std::runtime_error("invalid request");
        auto state=snapshot();
        if(state.global & (MASK_ESTOP|MASK_ERROR_MSG|MASK_JOYSTICK_ENABLE))
            throw std::runtime_error("controller interlock active");
        if(kind=="relative"){
            int movingAxes=0;
            for(int i=0;i<3;++i){
                if(values[i]!=0){axis=i;++movingAxes;}
            }
            if(movingAxes==0) throw std::runtime_error("相对位移为零");
            if(movingAxes==1) kind="step";
        }
        double target[4]{};
        for(int i=0;i<3;i++){
            const auto& a=state.axes[i];
            bool multi=kind=="absolute" || kind=="relative";
            if(!multi && i!=axis) continue;
            if(!a.scale || !(a.flags&1) || !(a.flags&MASK_MOTION_DONE) || (a.flags&MASK_FOLLOW_ERR)
                || !std::isfinite(a.position) || !std::isfinite(speed) || !(speed>0 && speed<=a.maximumSpeed))
                throw std::runtime_error(QString("%1 轴启动条件未满足：静止=%2，脉冲使能=%3，跟随超差=%4，光栅配置=%5，反馈=%6 mm，请求速度=%7，速度上限=%8 mm/s")
                    .arg(QString("XYZ").at(i)).arg(bool(a.flags&MASK_MOTION_DONE)).arg(bool(a.flags&1))
                    .arg(bool(a.flags&MASK_FOLLOW_ERR)).arg(a.scale).arg(a.position).arg(speed).arg(a.maximumSpeed).toUtf8().constData());
            double delta=(kind=="absolute" || kind=="scanAxis") ? values[i]-a.position : values[i];
            target[i]=a.position+delta;
            if(!std::isfinite(delta) || (delta>0 && (a.flags&(MASK_POS_LIMIT|MASK_SoftPoslimit))) ||
                (delta<0 && (a.flags&(MASK_NEG_LIMIT|MASK_SoftNeglimit))))
                throw std::runtime_error("direction blocked by limit");
            const bool manual = kind=="jog" || kind=="step";
            // Before referencing, machine-coordinate travel bounds have no physical origin.
            // Manual motion still uses the live drive and directional limit interlocks above.
            if(kind!="home" && (!manual || (a.flags&MASK_RI_FOUND))){
                QString reason;
                if(!(a.flags&MASK_RI_FOUND))
                    reason="控制器尚未确认该轴原点";
                else if(!std::isfinite(a.lower) || !std::isfinite(a.upper) || !(a.lower<a.upper))
                    reason="控制器返回的软限位范围无效";
                else if(!(target[i]>=a.lower && target[i]<=a.upper))
                    reason="目标超出软限位范围";
                if(!reason.isEmpty()){
                    const auto detail=QString("%1 轴：%2；状态字 0x%3，位置 %4 mm，检查位置 %5 mm，范围 [%6, %7] mm")
                        .arg(QString("XYZ").at(i)).arg(reason).arg(a.flags,4,16,QChar('0'))
                        .arg(a.position).arg(target[i]).arg(a.lower).arg(a.upper);
                    throw std::runtime_error(detail.toUtf8().constData());
                }
            }
        }
        if(kind=="jog"){
            ACT_CALL(jog_start,axis,speed);
            ACT_CALL(change_speed,axis,std::copysign(speed,values[axis]));
        }else if(kind=="scanAxis"){ ACT_CALL(single_move_to,axis,speed,values[axis]); }
        else if(kind=="step"){ ACT_CALL(single_move_to_rel,axis,speed,values[axis]); }
        else if(kind=="absolute" || kind=="relative"){ ACT_CALL(XYZ_move_to,speed,target); }
        else if(kind=="home"){ ACT_CALL(go_home,axis,std::copysign(speed,values[axis])); }
        else throw std::runtime_error("unknown motion request");
    }
#undef ACT_CALL
};
