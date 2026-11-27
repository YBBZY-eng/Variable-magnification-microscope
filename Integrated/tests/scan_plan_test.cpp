#include "scan/ScanPlan.h"
#include <iostream>
int main(){
    FieldCalibration f{3,2,1.5,{200,150},1,1};
    MotionState s;for(auto& a:s.axes){a.lower=-10;a.upper=30;a.flags=MASK_RI_FOUND;a.scale=true;}
    auto plan=[&](int ox,int oy,int dx,int dy){return ScanPlan::make(f,QPointF(12.5,8.2),4,4,ox,oy,dx,dy,s);};
    auto p=plan(15,20,1,1);
    if(!p.error.isEmpty()||p.tiles.size()!=16||p.overlap!=QPointF(.3,.3)||p.step!=QPointF(1.7,1.2))return 1;
    for(int i=0;i<16;++i){int r=i/4,c=r%2?3-i%4:i%4;
        if(p.tiles[i].row!=r||p.tiles[i].col!=c||p.tiles[i].target!=QPointF(12.5+c*1.7,8.2+r*1.2))return 2;}
    if(p.corner!=QPointF(17.6,11.8)||p.tiles.last().col!=0)return 3;
    s.axes[0].upper=16.0;if(plan(15,20,1,1).error.isEmpty()||!plan(15,20,-1,-1).error.isEmpty())return 4;
    if(plan(4,20,1,1).error.isEmpty()||plan(15,51,1,1).error.isEmpty())return 5;
    if(ScanPlan::make(f,{},4,4,15,15,1,1,s).error.isEmpty())return 6;
    f.width=0;if(plan(15,15,1,1).error.isEmpty())return 7;
    std::cout<<"PASS calibrated overlap, 16 serpentine XY targets, reversed axes, interior travel violations and invalid inputs\n";
}