#pragma once
#include <QtCore>
#include "../Motion/AxisState.h"
#include "../SDK/VMA300.h"
#include <cmath>
#include <optional>

struct FieldCalibration {
    double zoom=0, width=0, height=0;
    QSize pixels;
    int imageX=0, imageY=0;
    bool valid() const {
        return std::isfinite(zoom)&&zoom>0&&std::isfinite(width)&&width>0&&std::isfinite(height)&&height>0&&
            !pixels.isEmpty()&&std::abs(imageX)==1&&std::abs(imageY)==1;
    }
};
struct ScanTile { int row=0,col=0; QPointF target,feedback; QString file; };
struct ScanPlan {
    FieldCalibration field;
    QList<ScanTile> tiles;
    int rows=0,cols=0;
    QPointF overlap,step,corner;
    QString error;
    static ScanPlan make(FieldCalibration f, std::optional<QPointF> origin, int rows,int cols,int ox,int oy,
                         int dx,int dy,const std::optional<MotionState>& state){
        ScanPlan p;p.field=f;p.rows=rows;p.cols=cols;
        if(!f.valid()){p.error="当前反馈倍率的视野未标定";return p;}
        if(rows<1||cols<1||rows>64||cols>64||ox<5||ox>50||oy<5||oy>50||std::abs(dx)!=1||std::abs(dy)!=1){
            p.error="行列、方向或重叠率无效";return p;
        }
        p.overlap={f.width*ox/100.,f.height*oy/100.};
        p.step={dx*(f.width-p.overlap.x()),dy*(f.height-p.overlap.y())};
        if(!origin){p.error="请设置当前为扫描起点";return p;}
        p.corner=*origin+QPointF((cols-1)*p.step.x(),(rows-1)*p.step.y());
        for(int r=0;r<rows;++r) for(int k=0;k<cols;++k){
            int c=r%2?cols-1-k:k;
            p.tiles.append({r,c,*origin+QPointF(c*p.step.x(),r*p.step.y()),{},{}});
        }
        p.error=p.travelError(state);
        return p;
    }
    QString travelError(const std::optional<MotionState>& state) const {
        if(!state)return "等待 ACT420 实际反馈";
        for(int i=0;i<2;++i){
            const auto& a=state->axes[i];
            if(!a.scale||!(a.flags&MASK_RI_FOUND)||!std::isfinite(a.lower)||!std::isfinite(a.upper)||a.lower>=a.upper)
                return QString("%1 轴原点或行程范围未确认").arg(i?"Y":"X");
            for(const auto& tile:tiles){
                double v=i?tile.target.y():tile.target.x();
                if(!std::isfinite(v)||v<a.lower||v>a.upper)
                    return QString("%1 轴目标 %2 mm 超出 [%3, %4]，请调整起点或行列数").arg(i?"Y":"X").arg(v).arg(a.lower).arg(a.upper);
            }
        }
        return {};
    }
};
Q_DECLARE_METATYPE(ScanPlan)