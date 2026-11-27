#include "lens/Protocol.h"
#include "lens/LensController.h"
#include <cstdio>
#include <QCoreApplication>
class LensResetTest {public: static void begin(LensController& lens){lens.beginResetFeedback();} static void move(LensController& lens){begin(lens);lens.zoomMotion=true;} static void expire(LensController& lens){lens.timeout.stop();QMetaObject::invokeMethod(&lens.timeout,"timeout");}};
int main(int argc,char**argv){QCoreApplication app(argc,argv);int failures=0;auto check=[&](bool ok,const char*name){printf("%s %s\n",ok?"PASS":"FAIL",name);if(!ok)failures++;};
check(LensController::frame(0x11,300)==QByteArray::fromHex("AB11012CCD"),"3.00X big-endian encoding");
check(LensController::frame(0xE5,10)==QByteArray::fromHex("ABE5000ACD"),"reset encoding only; no hardware");
QByteArray b;check(extractFrames(b,QByteArray::fromHex("0001AB5300")).isEmpty(),"partial reply not emitted");auto f=extractFrames(b,QByteArray::fromHex("46CDAB53012CCD"));check(f.size()==2&&f[0]==QByteArray::fromHex("AB530046CD")&&b.isEmpty(),"fragmented and concatenated replies");
f=extractFrames(b,QByteArray::fromHex("AB53004600AB530046CD"));check(f.size()==1&&f[0]==QByteArray::fromHex("AB530046CD"),"invalid tail resynchronization");
check(extractFrames(b,QByteArray(10000,'x')).isEmpty()&&b.isEmpty(),"noise does not accumulate");
LensController lens;int updates=0,invalidations=0;double zoom=-1;
QObject::connect(&lens,&LensController::actual,[&](double v){updates++;zoom=v;});
QObject::connect(&lens,&LensController::actualUnavailable,[&]{invalidations++;});
lens.acceptBytes(QByteArray::fromHex("AB53"));check(updates==0,"controller waits for full reply");
lens.acceptBytes(QByteArray::fromHex("0046CD"));check(updates==1&&zoom==0.70,"actual zoom comes from reply");
lens.acceptBytes(QByteArray::fromHex("AB530000CD"));check(updates==1&&invalidations==1,"zero reply invalidates stale zoom");
lens.acceptBytes(QByteArray::fromHex("AB990001CD"));check(updates==1,"unknown status cannot update zoom");
lens.close();check(invalidations==2,"disconnect invalidates actual zoom");
LensResetTest::begin(lens);
lens.acceptBytes(QByteArray::fromHex("AB510000CDAB53003CCDAB540000CDAB57"));
check(lens.locked(),"early zero or zoom alone cannot unlock");
lens.acceptBytes(QByteArray::fromHex("0000CDAB510000CD"));
check(!lens.locked(),"recorded split reset completion unlocks");
LensResetTest::begin(lens);
lens.acceptBytes(QByteArray::fromHex("AB510000CD"));
check(lens.locked(),"new reset clears old status");
lens.acceptBytes(QByteArray::fromHex("AB53003CCDAB5700E1CDAB510000CD"));
check(lens.locked(),"motor fault keeps reset locked");
const auto model=Calibration::load();
const double targets[]={1,2,3,4,5,6,7,7.2};
const unsigned short expected[]={76,152,229,305,381,457,533,548};
for(int i=0;i<8;++i){
 auto ticks=model.command(targets[i]);
 check(ticks && *ticks==expected[i],"inverse calibration");
 if(ticks)printf("%.2f -> %.2f   %s\n",targets[i],*ticks/100.0,LensController::frame(0x11,*ticks).toHex(' ').constData());
}
check(LensController::frame(0x11,model.command(3).value_or(0))==QByteArray::fromHex("AB1100E5CD"),"compensated frame");
check(QString::number(model.calibrated(2.29),'f',2)=="3.01","forward display precision");
check(!model.command(.6) && !model.command(model.calibrated(.59999)) && !model.command(model.calibrated(7.20001)),"reject before rounding");
check(model.command(model.calibrated(.6))==60 && model.command(model.calibrated(7.2))==720,"inclusive limits");
LensResetTest::move(lens);
int before=updates;
lens.acceptBytes(QByteArray::fromHex("AB5300E5CDAB540000CDAB570000CD"));
check(updates==before && lens.locked(),"wait for movement completion");
lens.acceptBytes(QByteArray::fromHex("AB520000CD"));
check(updates==before+1 && zoom==2.29 && !lens.locked(),"publish reported zoom on completion");
LensResetTest::move(lens);
LensResetTest::expire(lens);
check(lens.awaitingStopConfirmation() && lens.motorStatus=="反馈超时","missing feedback locks movement");
lens.close();
bool asked=false;
lens.setZoom(3,[&](unsigned short){asked=true;return true;});
check(!asked && !lens.locked(),"disconnected move ignored");
return failures?1:0;}

