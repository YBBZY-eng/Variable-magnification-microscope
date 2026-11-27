#include "ScanPanel.h"
#include <QDesktopServices>
#include <QtConcurrent>
#include "scan/StitchEngine.h"
namespace {
QString point(QPointF p){return QString("%1 / %2 mm").arg(p.x(),0,'f',3).arg(p.y(),0,'f',3);}
QString calibrationKey(double zoom){return "Fov/"+QString::number(zoom,'f',4)+"/";}
}
ScanPanel::ScanPanel(QGroupBox* group,QGraphicsView* preview,ImageView* mosaic,QTabWidget* tabs,QLabel* meta,QHBoxLayout* files,MotionPanel* m,CameraController* c,LensController* l):
 QObject(group),motion(m),camera(c),lens(l),route(preview),viewer(mosaic),images(tabs),info(meta),box(group){
    auto layout=qobject_cast<QVBoxLayout*>(box->layout());
    auto grid=new QGridLayout;grid->setHorizontalSpacing(4);grid->setVerticalSpacing(3);
    auto spin=[&](int min,int max,int value,QString suffix){auto s=new QSpinBox;s->setMaximumWidth(75);s->setRange(min,max);s->setValue(value);s->setSuffix(suffix);return s;};
    ox=spin(5,50,15,"%");oy=spin(5,50,15,"%");cols=spin(1,64,4,"");rows=spin(1,64,4,"");
    fieldLabel=new QLabel;grid->addWidget(fieldLabel,0,0,1,3);
    calibrate=new QPushButton("视野标定");grid->addWidget(calibrate,0,3);
    grid->addWidget(new QLabel("重叠 X"),1,0);grid->addWidget(ox,1,1);grid->addWidget(new QLabel("重叠 Y"),1,2);grid->addWidget(oy,1,3);
    grid->addWidget(new QLabel("列数"),2,0);grid->addWidget(cols,2,1);grid->addWidget(new QLabel("行数"),2,2);grid->addWidget(rows,2,3);
    spacing=new QLabel;originLabel=new QLabel;bounds=new QLabel;check=new QLabel;progress=new QLabel;
    auto details=new QGroupBox("扫描范围");auto range=new QVBoxLayout(details);range->setContentsMargins(5,9,5,4);range->setSpacing(3);
    auto upper=new QHBoxLayout;upper->addLayout(grid,3);upper->addWidget(details,2);layout->insertLayout(0,upper);
    for(auto label:{spacing,originLabel,bounds,check,progress})label->setWordWrap(true);
    grid->addWidget(spacing,3,0,1,4);range->addWidget(originLabel);range->addWidget(bounds);
    layout->addWidget(check);layout->addWidget(progress);
    auto buttons=[&](){auto h=new QHBoxLayout;h->setSpacing(3);layout->addLayout(h);return h;};
    auto add=[](QHBoxLayout* row,QString title){auto b=new QPushButton(title);row->addWidget(b);return b;};
    setOrigin=new QPushButton("设置当前为扫描起点");clearOrigin=new QPushButton("清除起点");range->addWidget(setOrigin);range->addWidget(clearOrigin);
    auto scanRow=buttons();auto calc=add(scanRow,"计算区域");start=add(scanRow,"开始扫描");stitch=add(scanRow,"开始拼接");stop=add(scanRow,"停止");start->setObjectName("primary");
    openFolder=add(files,"查看原始图像");saveResult=add(files,"保存拼接图像");layout->addStretch();
    saveResult->hide();connect(images,&QTabWidget::currentChanged,this,[this](int i){saveResult->setVisible(i==2);});
    start->setObjectName("startScan");setOrigin->setObjectName("setScanOrigin");route->setObjectName("scanRoute");
    route->setScene(&scene);route->setRenderHint(QPainter::Antialiasing);
    connect(setOrigin,&QPushButton::clicked,this,[this]{
        motion->bus()->requestOrigin();
    });
    connect(motion->bus(),&MotionController::originRead,this,[this](QPointF p,QString error){
        if(busy())return;
        if(!error.isEmpty()){origin.reset();progress->setText(error);}
        else if(motion->feedback())origin=p;
        recalculate();
    });
    connect(clearOrigin,&QPushButton::clicked,this,[this]{origin.reset();recalculate();});
    connect(calibrate,&QPushButton::clicked,this,&ScanPanel::setField);
    ox->setObjectName("overlapX");oy->setObjectName("overlapY");
    for(auto s:{rows,cols,ox,oy})connect(s,&QSpinBox::valueChanged,this,&ScanPanel::recalculate);
    connect(calc,&QPushButton::clicked,this,[this]{images->setCurrentIndex(1);recalculate();});
    connect(motion,&MotionPanel::referenceLost,this,[this]{origin.reset();recalculate();});
    connect(camera,&CameraController::stateChanged,this,&ScanPanel::controls);
    connect(images,&QTabWidget::currentChanged,this,[this](int i){if(i==1)QTimer::singleShot(0,this,&ScanPanel::drawRoute);});
    auto poll=new QTimer(this);connect(poll,&QTimer::timeout,this,[this]{
        auto state=motion->feedback();
        if(origin&&(!state||!(state->axes[0].flags&MASK_RI_FOUND)||!(state->axes[1].flags&MASK_RI_FOUND))){origin.reset();recalculate();}
        else if(!scanning && !plan.tiles.isEmpty() && plan.travelError(state)!=plan.error)recalculate();
        controls();
    });poll->start(250);
    connect(openFolder,&QPushButton::clicked,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(directory));});
    auto watcher=new QFutureWatcher<StitchResult>(this);
    connect(stitch,&QPushButton::clicked,this,[this,watcher]{
        if(busy()||completed!=run.tiles.size()||!completed)return;
        stitching=true;controls();emit task("正在拼接");progress->setText("正在计算重叠区匹配与融合…");
        watcher->setFuture(QtConcurrent::run(stitchTiles,run));
    });
    connect(watcher,&QFutureWatcher<StitchResult>::finished,this,[this,watcher]{
        stitching=false;auto out=watcher->result();
        if(!out.error.isEmpty()){progress->setText("拼接失败 · "+out.error);emit task("拼接失败");}
        else{
            result=out.image;double px=run.field.width/run.field.pixels.width(),py=run.field.height/run.field.pixels.height();
            viewer->showImage(result,px,out.footprints);images->setCurrentIndex(2);
            info->setText(QString("拼接结果  |  %1 × %2 px    %3 × %4 mm    %5 X    %6 张（%7 列 × %8 行）").arg(result.width()).arg(result.height()).arg(result.width()*px,0,'f',3).arg(result.height()*py,0,'f',3).arg(run.field.zoom,0,'f',2).arg(completed).arg(run.cols).arg(run.rows));
            progress->setText("拼接完成");emit task("拼接完成");
        }controls();
    });
    auto writer=new QFutureWatcher<QString>(this);
    connect(saveResult,&QPushButton::clicked,this,[this,writer]{
        if(result.isNull()||busy())return;QString filter;
        auto file=QFileDialog::getSaveFileName(box,"保存拼接图像",directory+"/mosaic","TIFF (*.tif *.tiff);;PNG (*.png)",&filter);
        if(file.isEmpty())return;if(QFileInfo(file).suffix().isEmpty())file+=filter.startsWith("PNG")?".png":".tif";
        stitching=true;controls();writer->setFuture(QtConcurrent::run(saveMosaic,result,file));
    });
    connect(writer,&QFutureWatcher<QString>::finished,this,[this,writer]{stitching=false;auto error=writer->result();progress->setText(error.isEmpty()?"拼接图像已保存":error);controls();});
    connect(motion,&MotionPanel::scanInterrupt,this,&ScanPanel::cancelScan);
    auto bus=motion->bus();
    connect(start,&QPushButton::clicked,this,&ScanPanel::startScan);
    connect(stop,&QPushButton::clicked,this,&ScanPanel::cancelScan);
    connect(bus,&MotionController::expose,this,[this,bus](quint64 id,int n,QString path){
        if(!scanning||id!=ticket||cancelRequested)return;
        pendingIndex=n;
        if(!camera->shoot(id,path))bus->frameSaved(id,n,path,"相机未就绪，软触发失败");
    });
    connect(camera,&CameraController::shotFinished,this,[this,bus](quint64 id,QString path,QImage image,QString error){
        if(!scanning||id!=ticket||cancelRequested)return;
        if(image.size()!=run.field.pixels && error.isEmpty())error="实拍分辨率与视野标定不一致";
        bus->frameSaved(id,pendingIndex,path,error);
    });
    connect(bus,&MotionController::recorded,this,[this](quint64 id,int n,QPointF xy,QString path){
        if(id!=ticket||n!=completed||n>=run.tiles.size())return;
        run.tiles[n].feedback=xy;run.tiles[n].file=path;++completed;
        progress->setText(QString("已采集 %1 / %2  ·  实际 XY %3").arg(completed).arg(run.tiles.size()).arg(point(xy)));
        emit task(progress->text());drawRoute();
    });
    connect(bus,&MotionController::scanFinished,this,[this](quint64 id,QString reason){
        if(id!=ticket)return;if(!reason.isEmpty())camera->cancelShot();scanning=false;cancelRequested=false;motion->lockForScan(false);emit lockOptics(false);
        progress->setText(QString("%1 · %2/%3").arg(reason.isEmpty()?"扫描完成":reason).arg(completed).arg(run.tiles.size()));
        emit task(progress->text());controls();drawRoute();
    });
    connect(lens,&LensController::stateChanged,this,[this]{if(scanning&&(!lens->responseConfirmed()||lens->locked()))cancelScan();});
    connect(camera,&CameraController::stateChanged,this,[this]{if(scanning&&!camera->connected())cancelScan();});
    updateZoom({});
}
void ScanPanel::updateZoom(std::optional<double> value){
    if(scanning && value!=zoom)cancelScan();
    zoom=value;field={};
    if(zoom){QSettings s(QCoreApplication::applicationDirPath()+"/config/FieldCalibration.ini",QSettings::IniFormat);
        auto k=calibrationKey(*zoom);field={*zoom,s.value(k+"widthMm").toDouble(),s.value(k+"heightMm").toDouble(),s.value(k+"pixels").toSize(),s.value(k+"imageX").toInt(),s.value(k+"imageY").toInt()};}
    recalculate();
}
void ScanPanel::setField(){
    if(!zoom||!lens->responseConfirmed()||lens->locked()||camera->latest().isNull())return;
    const auto atZoom=zoom;const QSize size=camera->latest().size();
    QDialog dialog(box);dialog.setWindowTitle("录入实测视野标定");QFormLayout form(&dialog);
    form.addRow(new QLabel(QString("实际倍率 %1 X  ·  图像 %2 × %3 px").arg(*zoom).arg(size.width()).arg(size.height())));
    QDoubleSpinBox w,h;for(auto s:{&w,&h}){s->setDecimals(6);s->setRange(0,1000);s->setSuffix(" mm");}
    w.setValue(field.width);h.setValue(field.height);form.addRow("实测视野宽度",&w);form.addRow("实测视野高度",&h);
    QComboBox x,y;x.addItems({"选择","向右","向左"});y.addItems({"选择","向下","向上"});
    if(field.valid()){x.setCurrentIndex(field.imageX>0?1:2);y.setCurrentIndex(field.imageY>0?1:2);}
    form.addRow("机械 +X 对应图块位置",&x);form.addRow("机械 +Y 对应图块位置",&y);
    QDialogButtonBox ok(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    connect(&ok,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&ok,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);form.addRow(&ok);
    if(dialog.exec()!=QDialog::Accepted||zoom!=atZoom||lens->locked()||!lens->responseConfirmed()||camera->latest().size()!=size)return;
    if(!w.value()||!h.value()||!x.currentIndex()||!y.currentIndex()){QMessageBox::warning(box,"标定未保存","请填写实测尺寸和两个方向");return;}
    QSettings s(QCoreApplication::applicationDirPath()+"/config/FieldCalibration.ini",QSettings::IniFormat);auto k=calibrationKey(*zoom);
    s.setValue(k+"widthMm",w.value());s.setValue(k+"heightMm",h.value());s.setValue(k+"pixels",size);
    s.setValue(k+"imageX",x.currentIndex()==1?1:-1);s.setValue(k+"imageY",y.currentIndex()==1?1:-1);s.sync();
    if(s.status()!=QSettings::NoError)QMessageBox::warning(box,"标定","标定文件写入失败");updateZoom(zoom);
}
void ScanPanel::recalculate(){
    plan=ScanPlan::make(field,origin,rows->value(),cols->value(),ox->value(),oy->value(),MotionConfig::direction(0),MotionConfig::direction(1),motion->feedback());
    fieldLabel->setText(field.valid()?QString("视野 a × b   %1 × %2 mm").arg(field.width).arg(field.height):"视野 a × b   未标定");
    spacing->setText(field.valid()?"重叠 c1/c2  "+point(plan.overlap)+"\n步距 X/Y  "+point(plan.step):"重叠距离 / 步距   —");
    originLabel->setText("扫描起点 X₀ / Y₀   "+(origin?point(*origin):"未设置"));
    bounds->setText(plan.tiles.isEmpty()?QString("计划 %1 张 · 扫描范围待计算").arg(rows->value()*cols->value()):
        QString("%1 张 · 跨度 %2\n范围终点 %3 · 蛇形末点 %4").arg(plan.tiles.size()).arg(point(plan.corner-*origin),point(plan.corner),point(plan.tiles.last().target)));
    check->setText(plan.error.isEmpty()?"扫描范围在导轨行程范围内":plan.error);check->setStyleSheet(plan.error.isEmpty()?"color:#57cf73":plan.error.contains("超出")?"color:#ff6868":"color:#e8b658");
    controls();drawRoute();
}
void ScanPanel::startScan(){
    recalculate();if(!start->isEnabled())return;
    const auto reviewed=plan;
    auto choice=QMessageBox::question(box,"开始实际 XY 扫描",QString("将从 %1 开始，按当前速度移动 X/Y 并拍摄 %2 张。请确认样品、行程与现场安全。").arg(point(plan.tiles.first().target)).arg(plan.tiles.size()),QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
    if(choice!=QMessageBox::Yes)return;
    recalculate();if(!start->isEnabled()||plan.corner!=reviewed.corner||plan.field.zoom!=reviewed.field.zoom)return;
    auto root=QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)+"/MicroscopeXYZ";
    QString dest=root+"/"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")+"-"+QUuid::createUuid().toString(QUuid::Id128).left(8);
    if(!QDir().mkpath(dest)){progress->setText("无法创建采集目录");return;}
    QSaveFile metadata(QDir(dest).filePath("scan.json"));
    QJsonObject data{{"zoom",plan.field.zoom},{"fieldWidthMm",plan.field.width},{"fieldHeightMm",plan.field.height},
        {"pixelWidth",plan.field.pixels.width()},{"pixelHeight",plan.field.pixels.height()},
        {"imageX",plan.field.imageX},{"imageY",plan.field.imageY},{"rows",plan.rows},{"columns",plan.cols},
        {"overlapXPercent",ox->value()},{"overlapYPercent",oy->value()},{"originXmm",origin->x()},{"originYmm",origin->y()},
        {"stepXmm",plan.step.x()},{"stepYmm",plan.step.y()},{"speedMmPerSec",motion->selectedSpeed()},{"settleMs",300},{"positionToleranceMm",0.0005}};
    auto json=QJsonDocument(data).toJson();if(!metadata.open(QIODevice::WriteOnly)||metadata.write(json)!=json.size()||!metadata.commit()){
        progress->setText("采集参数无法保存");return;
    }
    directory=dest;run=plan;completed=0;pendingIndex=-1;++ticket;scanning=true;cancelRequested=false;
    result={};viewer->showImage({},0,{});info->clear();images->setCurrentIndex(1);
    motion->lockForScan(true);emit lockOptics(true);
    progress->setText(QString("采集 0 / %1").arg(run.tiles.size()));emit task(progress->text());controls();drawRoute();
    motion->bus()->beginScan(ticket,run,motion->selectedSpeed(),directory);
}
void ScanPanel::cancelScan(){
    if(!scanning||cancelRequested)return;cancelRequested=true;motion->bus()->halt(-1);camera->cancelShot();progress->setText("正在停止扫描");
}
void ScanPanel::controls(){
    bool idle=!busy();auto s=motion->feedback();
    bool referenced=s.has_value();
    if(s)for(int i=0;i<2;++i)referenced &= s->axes[i].scale && (s->axes[i].flags&MASK_RI_FOUND)!=0 && (s->axes[i].flags&MASK_MOTION_DONE)!=0;
    setOrigin->setEnabled(idle&&referenced);clearOrigin->setEnabled(idle&&origin.has_value());
    calibrate->setToolTip("先连接相机并采集一帧，连接镜头并读取当前倍率，再录入实测尺寸及图块方向");
    calibrate->setEnabled(idle&&zoom&&lens->responseConfirmed()&&!lens->locked()&&camera->connected()&&!camera->latest().isNull());
    start->setEnabled(camera->latest().size()==field.pixels&&idle&&referenced&&plan.error.isEmpty()&&motion->scanArmed()&&camera->connected()&&!camera->isRunning()&&lens->responseConfirmed()&&!lens->locked());
    start->setToolTip("先获取一帧与标定分辨率匹配的图像，停止连续采集，确认速度、现场方向、XY 原点与实际倍率");
    stop->setEnabled(scanning);stitch->setEnabled(idle&&completed>0&&completed==run.tiles.size());
    openFolder->setEnabled(!directory.isEmpty());saveResult->setEnabled(!result.isNull()&&idle);
    for(auto b:{rows,cols,ox,oy})b->setEnabled(idle);
}
void ScanPanel::drawRoute(){
    const auto& p=scanning?run:plan;scene.clear();
    const int count=p.rows*p.cols;if(count<1)return;
    bool same=p.tiles.size()==run.tiles.size()&&!p.tiles.isEmpty()&&p.rows==run.rows&&p.cols==run.cols&&p.corner==run.corner&&p.step==run.step;
    for(int r=0;r<p.rows;++r)for(int k=0;k<p.cols;++k){
        int n=r*p.cols+k,c=r%2?p.cols-1-k:k;
        QColor color=same&&n<completed?QColor("#235f43"):scanning&&n==completed?QColor("#186eb3"):QColor("#24292e");
        QRectF cell(c*94,r*52,90,48);scene.addRect(cell,QPen(QColor("#68727f")),color);
        auto t=scene.addSimpleText(QString("%1  %2\nR%3 C%4").arg(n+1).arg(k==p.cols-1?(r==p.rows-1?"■":"↓"):(r%2?"←":"→")).arg(r+1).arg(c+1));t->setBrush(Qt::white);t->setPos(cell.topLeft()+QPointF(5,1));
    }
    scene.setSceneRect(scene.itemsBoundingRect());route->fitInView(scene.sceneRect(),Qt::KeepAspectRatio);
}