#pragma once
#include <QtWidgets>
#include <cmath>
class ImageView : public QGraphicsView {
    QGraphicsScene canvas;
    bool follow=true;
    double pitch=0;
    QList<QRectF> tiles;
public:
    bool grid=false,ruler=true;
    ImageView(){setScene(&canvas);setDragMode(ScrollHandDrag);setTransformationAnchor(AnchorUnderMouse);setBackgroundBrush(QColor("#101214"));}
    void showImage(const QImage& image,double mmPerPixel,const QList<QRectF>& footprints){
        canvas.clear();canvas.addPixmap(QPixmap::fromImage(image));canvas.setSceneRect(QRectF(QPointF(),image.size()));
        pitch=mmPerPixel;tiles=footprints;fit();
    }
    void fit(){follow=true;if(!canvas.sceneRect().isEmpty())fitInView(canvas.sceneRect(),Qt::KeepAspectRatio);}
    void original(){follow=false;resetTransform();scale(1/devicePixelRatioF(),1/devicePixelRatioF());}
    void zoom(double factor){follow=false;if(transform().m11()*factor>=0.002 && transform().m11()*factor<=64)scale(factor,factor);}
protected:
    void resizeEvent(QResizeEvent* e)override{QGraphicsView::resizeEvent(e);if(follow)fit();}
    void wheelEvent(QWheelEvent* e)override{zoom(std::pow(1.2,e->angleDelta().y()/120.));e->accept();}
    void drawForeground(QPainter* p,const QRectF&)override{
        if(grid){p->setPen(QPen(QColor("#42a5fa"),0));for(auto r:tiles)p->drawRect(r);}
        if(!ruler||pitch<=0)return;
        const double mm=std::pow(10.,std::floor(std::log10(120.*pitch/transform().m11())));
        const int width=qRound(mm*transform().m11()/pitch);
        p->save();p->resetTransform();
        int x=viewport()->width()-width-24,y=viewport()->height()-30;
        p->fillRect(QRect(x-6,y-6,qMax(width+15,65),34),QColor(10,10,10,205));
        p->setPen(QPen(Qt::white,2));p->drawLine(x,y,x+width,y);p->drawText(x,y+19,QString::number(mm*1000,'g',4)+" μm");p->restore();
    }
};