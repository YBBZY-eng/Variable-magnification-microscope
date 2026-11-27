#include "StitchEngine.h"
#include <opencv2/opencv.hpp>
#include <opencv2/geometry/3d.hpp>
#include <algorithm>
#include <stdexcept>
namespace {
cv::Mat loadRgb(const QString& path,QSize expected){
    QImage im(path);
    if(im.isNull()||im.size()!=expected)throw std::runtime_error(("原图缺失或尺寸不符："+path).toUtf8().constData());
    im=im.convertToFormat(QImage::Format_RGB888);
    return cv::Mat(im.height(),im.width(),CV_8UC3,im.bits(),im.bytesPerLine()).clone();
}
std::optional<cv::Point> match(const cv::Mat& a,const cv::Mat& b,cv::Point predicted){
    cv::Rect bounds(0,0,a.cols,a.rows);
    cv::Rect overlap=bounds & (bounds+predicted);
    if(overlap.width<12||overlap.height<12)return {};
    cv::Mat ga,gb;cv::cvtColor(a(overlap),ga,cv::COLOR_RGB2GRAY);cv::cvtColor(b(overlap-predicted),gb,cv::COLOR_RGB2GRAY);
    auto detector=cv::SIFT::create(1400);std::vector<cv::KeyPoint> ka,kb;cv::Mat da,db;
    detector->detectAndCompute(ga,cv::noArray(),ka,da);detector->detectAndCompute(gb,cv::noArray(),kb,db);
    if(da.rows<6||db.rows<6)return {};
    std::vector<std::vector<cv::DMatch>> pairs;cv::BFMatcher(cv::NORM_L2).knnMatch(da,db,pairs,2);
    std::vector<cv::Point2f> src,dst;
    for(auto& pair:pairs)if(pair.size()==2 && pair[0].distance<.75f*pair[1].distance){
        dst.push_back(ka[pair[0].queryIdx].pt);src.push_back(kb[pair[0].trainIdx].pt);}
    if(src.size()<6)return {};
    cv::Mat mask;auto affine=cv::estimateAffinePartial2D(src,dst,mask,cv::RANSAC,2.0);
    if(affine.empty()||cv::countNonZero(mask)<6||cv::countNonZero(mask)*2<int(src.size())||
       std::abs(affine.at<double>(0,0)-1)>.025||std::abs(affine.at<double>(1,0))>.025)return {};
    std::vector<float> x,y;for(int i=0;i<int(src.size());++i)if(mask.at<uchar>(i)){auto d=dst[i]-src[i];x.push_back(d.x);y.push_back(d.y);}
    auto median=[](auto& v){auto mid=v.begin()+v.size()/2;std::nth_element(v.begin(),mid,v.end());return *mid;};
    cv::Point delta(cvRound(median(x)),cvRound(median(y)));
    if(std::abs(delta.x)>overlap.width*.4||std::abs(delta.y)>overlap.height*.4)return {};
    return predicted+delta;
}
}
StitchResult stitchTiles(const ScanPlan& p){
    try{
        if(!p.field.valid()||p.tiles.isEmpty()||p.rows*p.cols!=p.tiles.size())throw std::runtime_error("采集数据不完整");
        auto size=p.field.pixels;const auto ref=p.tiles.first().feedback;
        QList<cv::Point> predicted,positions;QHash<QPair<int,int>,int> placed;
        cv::Rect canvas;
        for(int n=0;n<p.tiles.size();++n){
            const auto& t=p.tiles[n];auto xy=t.feedback-ref;
            double x=xy.x()*size.width()/p.field.width*p.field.imageX,y=xy.y()*size.height()/p.field.height*p.field.imageY;
            if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>1e7||std::abs(y)>1e7)throw std::runtime_error("图块坐标无效");
            predicted.append(cv::Point(cvRound(x),cvRound(y)));auto image=loadRgb(t.file,size);cv::Point pos{};
            if(n){
                QList<cv::Point> estimates;
                for(auto neighbor:{qMakePair(t.row,t.col-1),qMakePair(t.row,t.col+1),qMakePair(t.row-1,t.col)}){
                    if(!placed.contains(neighbor))continue;int k=placed.value(neighbor);
                    auto delta=match(loadRgb(p.tiles[k].file,size),image,predicted[n]-predicted[k]);
                    if(delta)estimates.append(positions[k]+*delta);
                }
                if(estimates.empty())throw std::runtime_error(QString("第 %1 张重叠区匹配不足，请检查视野标定、方向、焦点或重叠率").arg(n+1).toUtf8().constData());
                pos=estimates.first();
                if(estimates.size()>1){
                    if(cv::norm(pos-estimates.last())>5)throw std::runtime_error("相邻图块的位置修正不一致");
                    pos=(pos+estimates.last())*.5;
                }
            }
            positions.append(pos);placed.insert({t.row,t.col},n);canvas|=cv::Rect(pos,cv::Size(size.width(),size.height()));
        }
        if(qint64(canvas.width)*canvas.height>180000000)throw std::runtime_error("拼接画布超过内存预算，请减少行列数");
        QImage out(canvas.width,canvas.height,QImage::Format_RGB888);if(out.isNull())throw std::bad_alloc();out.fill(Qt::black);
        cv::Mat rgb(canvas.height,canvas.width,CV_8UC3,out.bits(),out.bytesPerLine());
        cv::Mat weights=cv::Mat::zeros(canvas.size(),CV_32F);QList<QRectF> footprints;
        for(int n=0;n<p.tiles.size();++n){
            auto image=loadRgb(p.tiles[n].file,size);auto pos=positions[n]-canvas.tl();
            footprints.append(QRectF(pos.x,pos.y,size.width(),size.height()));
            for(int y=0;y<image.rows;++y){auto src=image.ptr<cv::Vec3b>(y);auto dst=rgb.ptr<cv::Vec3b>(pos.y+y)+pos.x;auto weight=weights.ptr<float>(pos.y+y)+pos.x;
                for(int x=0;x<image.cols;++x){
                    float w=float(std::min({x+1,y+1,image.cols-x,image.rows-y,64}));
                    if(weight[x]==0)dst[x]=src[x];else for(int k=0;k<3;++k)dst[x][k]=cv::saturate_cast<uchar>((dst[x][k]*weight[x]+src[x][k]*w)/(weight[x]+w));
                    weight[x]+=w;
                }
            }
        }
        return {out,footprints,{}};
    }catch(const std::exception& e){return {{},{},QString::fromUtf8(e.what())};}
}
QString saveMosaic(const QImage& image,const QString& path){
    try{
        cv::Mat rgb(image.height(),image.width(),CV_8UC3,const_cast<uchar*>(image.constBits()),image.bytesPerLine()),bgr;
        cv::cvtColor(rgb,bgr,cv::COLOR_RGB2BGR);std::vector<uchar> bytes;
        auto ext=QFileInfo(path).suffix().toLower();
        if(ext!="png"&&ext!="tif"&&ext!="tiff")return "请选择 PNG 或 TIFF 扩展名";
        if(!cv::imencode(("."+ext).toStdString(),bgr,bytes))return "OpenCV 编码失败";
        QSaveFile f(path);if(!f.open(QIODevice::WriteOnly)||f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size())!=qint64(bytes.size())||!f.commit())return f.errorString();
        return {};
    }catch(const std::exception& e){return QString::fromUtf8(e.what());}
}