#include "scan/StitchEngine.h"
#include "ui/ImageView.h"
#include <QApplication>
#include <opencv2/opencv.hpp>
#include <iostream>
int main(int argc,char** argv){
    QApplication app(argc,argv);if(argc<2)return 1;
    QImage picture(QString::fromLocal8Bit(argv[1]));if(picture.width()<460||picture.height()<360)return 2;
    QTemporaryDir folder;ScanPlan p;p.rows=2;p.cols=2;p.field={3,2.8,2.2,{280,220},1,1};
    for(int i=0;i<4;++i){
        int r=i/2,c=r?1-i%2:i%2;
        QString name=folder.filePath(QString::number(i)+".png");
        if(!picture.copy(c*180,r*140,280,220).save(name))return 3;
        QPointF xy(c*1.83,r*1.38);p.tiles.append({r,c,xy,xy,name});
    }
    auto out=stitchTiles(p);if(!out.error.isEmpty()){std::cerr<<out.error.toStdString();return 4;}
    if(out.image.size()!=QSize(460,360)||out.footprints.size()!=4)return 5;
    ImageView view;view.showImage(out.image,.01,out.footprints);view.grid=true;view.ruler=true;view.show();app.processEvents();
    if(view.scene()->items().size()!=1)return 6;
    for(auto ext:{"png","tif"}){
        auto path=folder.filePath(QString("mosaic.")+ext);if(!saveMosaic(out.image,path).isEmpty())return 7;
        QFile f(path);if(!f.open(QIODevice::ReadOnly))return 8;auto bytes=f.readAll();
        auto decoded=cv::imdecode(std::vector<uchar>(bytes.begin(),bytes.end()),cv::IMREAD_COLOR);
        if(decoded.cols!=460||decoded.rows!=360)return 9;
        auto original=picture.copy(0,0,460,360).convertToFormat(QImage::Format_RGB888);
        cv::Mat rgb,bgr(original.height(),original.width(),CV_8UC3,original.bits(),original.bytesPerLine());cv::cvtColor(bgr,rgb,cv::COLOR_RGB2BGR);
        if(cv::norm(decoded,rgb,cv::NORM_INF)>1)return 10;
    }
    p.tiles[0].file=folder.filePath("missing.png");if(stitchTiles(p).error.isEmpty())return 11;
    std::cout<<"PASS 2x2 photographic fixture, biased XY corrected, pixels, viewer, PNG/TIFF and missing-frame failure\n";
}