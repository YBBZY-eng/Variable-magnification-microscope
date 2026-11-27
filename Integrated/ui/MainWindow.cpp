#include "MainWindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QGroupBox>
#include <QSerialPortInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QTimer>
#include <QApplication>
#include <QScrollArea>
#include <QSlider>
#include <QFormLayout>
#include <QSignalBlocker>
#include <cmath>
#include <QSplitter>
#include "MotionPanel.h"
#include "ImageView.h"
#include "ScanPanel.h"
MainWindow::MainWindow(){
 setWindowTitle("自动变倍显微镜控制系统");resize(1600,900);
 auto root=new QWidget;setCentralWidget(root);auto page=new QVBoxLayout(root);page->setContentsMargins(10,6,10,6);page->setSpacing(6);
 auto header=new QHBoxLayout;auto title=new QLabel("MICROSCOPE  /  显微成像工作台");title->setObjectName("title");header->addWidget(title);auto navigation=new QTabBar;navigation->setObjectName("workbenchNav");navigation->setExpanding(false);navigation->setDrawBase(false);for(QString text:{"实时成像","自动扫描与拼接","图像分析","设备日志","系统设置"})navigation->addTab(text);header->addWidget(navigation);header->addStretch();auto badge=new QLabel("相机采集  ·  光学变倍");badge->setObjectName("badge");header->addWidget(badge);page->addLayout(header);
 auto split=new QSplitter(Qt::Horizontal);page->addWidget(split,1);
 auto opticsColumn=new QWidget;auto left=new QVBoxLayout(opticsColumn);split->addWidget(opticsColumn);
 auto liveHeader=new QHBoxLayout;auto live=new QLabel("图像显示");live->setObjectName("section");liveHeader->addWidget(live);liveHeader->addStretch();auto save=new QPushButton("保存图像");liveHeader->addWidget(save);left->addLayout(liveHeader);
 preview=new QLabel("等待相机连接\n\n连接设备后，点击「开始采集」");preview->setObjectName("preview");preview->setAlignment(Qt::AlignCenter);preview->setMinimumSize(180,110);preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);auto images=new QTabWidget;auto route=new QGraphicsView;auto mosaic=new ImageView;
 images->addTab(preview,"实时图像");images->addTab(route,"扫描预览");images->addTab(mosaic,"拼接结果");left->addWidget(images,6);
 auto toolbar=new QWidget;auto actions=new QHBoxLayout(toolbar);actions->setContentsMargins(0,0,0,0);
 auto tool=[&](QString name,auto fn){auto b=new QPushButton(name);actions->addWidget(b);connect(b,&QPushButton::clicked,this,fn);};
 tool("＋",[mosaic]{mosaic->zoom(1.25);});tool("－",[mosaic]{mosaic->zoom(.8);});tool("1:1",[mosaic]{mosaic->original();});tool("适应窗口",[mosaic]{mosaic->fit();});
 for(bool isGrid:{true,false}){auto cb=new QCheckBox(isGrid?"网格":"比例尺");cb->setChecked(!isGrid);actions->addWidget(cb);connect(cb,&QCheckBox::toggled,this,[=](bool on){(isGrid?mosaic->grid:mosaic->ruler)=on;mosaic->viewport()->update();});}
 liveHeader->insertWidget(2,toolbar);toolbar->hide();connect(images,&QTabWidget::currentChanged,toolbar,[=](int i){toolbar->setVisible(i==2);});
 auto imageInfo=new QLabel;auto imageFooter=new QHBoxLayout;imageFooter->addWidget(imageInfo);imageFooter->addStretch();left->addLayout(imageFooter);
 connect(images,&QTabWidget::currentChanged,this,[=](int i){save->setVisible(i==0);imageInfo->setVisible(i==2);});
 cameraStatus=new QLabel;cameraStatus->setObjectName("status");statusBar()->addWidget(cameraStatus);
 auto tabs=new QTabWidget;tabs->setMinimumHeight(145);left->addWidget(tabs,4);tabs->tabBar()->hide();
 auto scroll=new QScrollArea;scroll->setObjectName("opticsScroll");scroll->setWidgetResizable(true);tabs->addTab(scroll,"光学设备");
 auto panel=new QWidget;auto cards=new QHBoxLayout(panel);cards->setSizeConstraint(QLayout::SetMinAndMaxSize);scroll->setWidget(panel);
 auto cameraColumn=new QVBoxLayout;auto lensColumn=new QVBoxLayout;cards->addLayout(cameraColumn,23);cards->addLayout(lensColumn,20);
 cameraColumn->setSpacing(3);lensColumn->setSpacing(3);auto scanBox=new QGroupBox("自动扫描与拼接");cards->addWidget(scanBox,57);new QVBoxLayout(scanBox);
 auto settings=new QWidget;auto settingsForm=new QVBoxLayout(settings);auto settingsScroll=new QScrollArea;settingsScroll->setObjectName("settingsScroll");settingsScroll->setWidgetResizable(true);settingsScroll->setWidget(settings);tabs->addTab(settingsScroll,"系统设置");
 logs=new QPlainTextEdit;logs->setReadOnly(true);logs->setMaximumBlockCount(1500);tabs->addTab(logs,"设备日志");
 connect(navigation,&QTabBar::currentChanged,this,[=](int i){tabs->setCurrentIndex(i==3?2:i==4?1:0);if(i<3)images->setCurrentIndex(i);});
 auto motion=new MotionPanel;auto scan=new ScanPanel(scanBox,route,mosaic,images,imageInfo,imageFooter,motion,&camera,&lens);
 connect(&lens,&LensController::actual,scan,[this,scan](double raw){if(lens.calibration.valid())scan->updateZoom(lens.calibration.calibrated(raw));});connect(&lens,&LensController::actualUnavailable,scan,[scan]{scan->updateZoom({});});
 split->addWidget(motion);split->setSizes({1060,540});split->setChildrenCollapsible(false);
 auto card=[&](QString name){auto g=new QGroupBox(name.mid(5));(name.startsWith("03")?settingsForm:name.startsWith("02")?lensColumn:cameraColumn)->addWidget(g);auto v=new QVBoxLayout(g);v->setContentsMargins(8,14,8,6);v->setSpacing(4);return v;};
 auto buttons=[&](QVBoxLayout*l){auto h=new QHBoxLayout;h->setSpacing(8);l->addLayout(h);return h;};
 auto button=[&](QHBoxLayout*l,QString name,auto action,bool primary=false){auto b=new QPushButton(name);if(primary)b->setObjectName("primary");l->addWidget(b);connect(b,&QPushButton::clicked,this,action);return b;};
 auto c=card("01   相机与光学设置");cameras=new QComboBox;cameras->setMinimumWidth(0);cameras->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);cameras->setMinimumContentsLength(10);c->addWidget(cameras);auto cr=buttons(c);button(cr,"刷新相机",[this]{if(!camera.connected()){cameras->clear();cameras->addItems(camera.enumerate());}});button(cr,"连接相机",[this]{camera.open(cameras->currentIndex());},true);button(cr,"断开相机",[this]{camera.close();});auto captureMode=new QComboBox;captureMode->addItems({"连续采集","软件单次触发"});c->addWidget(captureMode);
 auto ar=buttons(c);button(ar,"开始采集",[this,captureMode]{if(captureMode->currentIndex())camera.shoot(0);else camera.begin();},true);button(ar,"单次拍摄",[this]{camera.shoot(0);});button(ar,"停止采集",[this]{camera.stop();});
 const auto& calibration=lens.calibration;
 const int lower=calibration.valid()?int(qBound(1.0,std::ceil(calibration.calibrated(0.6)*100),9999.0)):0;
 const int upper=calibration.valid()?int(qBound(double(lower),std::floor(calibration.calibrated(7.2)*100),9999.0)):0;
 auto optics=card("02   自动变倍镜头");auto l=card("03   镜头校准与诊断");actual=new QLabel("校准倍率：未知");actual->setObjectName("actual");optics->addWidget(actual);auto targetRow=new QHBoxLayout;targetRow->addWidget(new QLabel("目标倍率"));target=new QDoubleSpinBox;target->setObjectName("targetZoom");target->setRange(lower/100.0,upper/100.0);target->setEnabled(calibration.valid());target->setDecimals(2);target->setSingleStep(0.10);target->setSuffix(" X");target->setButtonSymbols(QAbstractSpinBox::NoButtons);
 targetRow->addWidget(target,1);
 for(int direction:{-1,1}){
     auto adjust=new QPushButton(direction>0?"＋":"−");
     adjust->setObjectName(direction>0?"targetZoomUp":"targetZoomDown");
     adjust->setFixedSize(30,30);
     adjust->setToolTip(direction>0?"调高目标倍率":"调低目标倍率");
     targetRow->addWidget(adjust);
     connect(adjust,&QPushButton::clicked,target,[this,direction]{if(direction>0)target->stepUp();else target->stepDown();});
     auto refreshStep=[this,adjust,direction]{adjust->setEnabled(target->isEnabled()&&(direction>0?target->value()<target->maximum():target->value()>target->minimum()));};
     connect(target,&QDoubleSpinBox::valueChanged,adjust,refreshStep);refreshStep();
 }optics->addLayout(targetRow);
 auto slider=new QSlider(Qt::Horizontal);slider->setObjectName("zoomSlider");slider->setRange(lower,upper);slider->setEnabled(calibration.valid());slider->setSingleStep(10);slider->setPageStep(50);slider->setValue(lower);slider->setMinimumHeight(30);optics->addWidget(slider);
 connect(slider,&QSlider::valueChanged,this,[this](int v){target->setValue(v/100.0);});connect(target,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[slider](double v){QSignalBlocker block(slider);slider->setValue(int(std::lround(v*100)));});
 auto marks=new QHBoxLayout;marks->addWidget(new QLabel(QString::number(lower/100.0,'f',2)+" X"));marks->addStretch();marks->addWidget(new QLabel(QString::number(upper/100.0,'f',2)+" X"));optics->addLayout(marks);auto hint=new QLabel("校准倍率由镜头反馈按模型换算");hint->setObjectName("muted");l->addWidget(hint);
 auto raw=new QLabel("原始控制器倍率：未知"); l->addWidget(raw);
 auto motor=new QLabel("电机状态：未知"); optics->addWidget(motor);
 connect(&lens,&LensController::stateChanged,this,[this,motor]{motor->setText("电机状态："+lens.motorStatus);});
 const auto& model=lens.calibration;
 l->addWidget(new QLabel(model.valid()?QString("校准已启用   系数 %1   截距 %2").arg(model.slope,0,'f',8).arg(model.intercept,0,'f',8):QString("校准配置无效")));
 auto previewZoom=new QLabel; l->addWidget(previewZoom);
 connect(target,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,previewZoom](double v){
     auto ticks=lens.calibration.command(v);
     previewZoom->setText(ticks?QString("控制器发送倍率：%1 X").arg(*ticks/100.0,0,'f',2):QString("倍率超出控制范围或校准配置无效"));
 });
 target->setValue(3.00);
 auto request=[this](double value){
     lens.setZoom(value,[this,value](unsigned short ticks){
         return QMessageBox::question(this,"确认变倍",QString("目标校准倍率 %1 X，控制器发送倍率 %2 X。是否执行？").arg(value,0,'f',2).arg(ticks/100.0,0,'f',2),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes;
     });
 };
 auto step=[this,request](double delta){
     if(!lastRaw){log("请先读取当前倍率");return;}
     const double current=std::round(lens.calibration.calibrated(*lastRaw)*100)/100.; const double next=qBound(target->minimum(),current+delta,target->maximum());
     if((delta>0 && next<=current)||(delta<0 && next>=current)){
         log(QString("倍率超出控制范围，可选目标为 %1～%2 X").arg(target->minimum(),0,'f',2).arg(target->maximum(),0,'f',2));
         return;
     }
     target->setValue(next);
     request(target->value());
 };
 auto zr=buttons(optics);
 button(zr,"倍率 -0.1",[step]{step(-0.1);});
 button(zr,"设置倍率",[this,request]{if(target->hasAcceptableInput())request(target->value());},true);
 button(zr,"倍率 +0.1",[step]{step(0.1);});
 auto rr=buttons(optics);button(rr,"读取当前倍率",[this]{lens.query();});button(rr,"一键复位 / 归零",[this]{if(!lens.connected()||lens.locked())return;if(QMessageBox::question(this,"确认镜头运动","镜头将执行复位运动，请确认行程空间安全。\n软件将根据镜头返回的复位状态确认完成。是否执行？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)lens.reset();});

 auto recover=new QPushButton("已确认镜头停止，读取倍率");recover->setObjectName("recoverLens");l->addWidget(recover);
 connect(recover,&QPushButton::clicked,this,[this]{lens.confirmStopped();});
lensStatus = new QLabel;
lensStatus->setWordWrap(true);
lensConnectionDot = new QLabel;
lensConnectionDot->setObjectName("lensConnectionDot");
lensConnectionDot->setFixedSize(10, 10);
auto lensStatusRow = new QHBoxLayout;
lensStatusRow->setSpacing(8);
lensStatusRow->addWidget(lensConnectionDot, 0, Qt::AlignVCenter);
lensStatusRow->addWidget(lensStatus, 1);
optics->insertLayout(0,lensStatusRow);ports=new QComboBox;ports->setMinimumContentsLength(7);ports->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);ports->setPlaceholderText("选择镜头串口");optics->insertWidget(1,ports);auto refresh=[this]{if(lens.connected())return;ports->clear();for(auto p:QSerialPortInfo::availablePorts())ports->addItem(p.portName()+" | "+p.description(),p.portName());};auto lr=new QHBoxLayout;optics->insertLayout(2,lr);button(lr,"刷新端口",refresh);button(lr,"连接镜头",[this]{if(ports->currentIndex()>=0)lens.open(ports->currentData().toString());},true);button(lr,"断开镜头",[this]{lens.close();})->setObjectName("disconnectLens");
 auto e=c;auto form=new QFormLayout;e->addLayout(form);exposure=new QDoubleSpinBox;exposure->setRange(1,10000000);exposure->setSuffix(" μs");exposure->setValue(10000);form->addRow("曝光时间",exposure);gain=new QDoubleSpinBox;gain->setRange(0,100);form->addRow("增益",gain);gain->setSuffix(" dB");autoExposure=new QCheckBox("自动曝光");auto er=buttons(e);er->addWidget(autoExposure);button(er,"读取参数",[this]{camera.readParameters();});button(er,"应用参数",[this]{camera.parameters(exposure->value(),autoExposure->isChecked(),gain->value());});cameraColumn->addStretch();lensColumn->addStretch();
 auto motionSummary=new QLabel;auto lensSummary=new QLabel;auto taskSummary=new QLabel("任务 · 空闲");
 statusBar()->addWidget(motionSummary);statusBar()->addWidget(lensSummary);statusBar()->addWidget(taskSummary,1);
 connect(scan,&ScanPanel::task,this,[=](QString text){taskSummary->setText("任务 · "+text);log(text);});
 connect(scan,&ScanPanel::lockOptics,this,[=](bool locked){for(auto column:{cameraColumn,lensColumn})for(int i=0;i<column->count();++i)if(auto w=column->itemAt(i)->widget())w->setDisabled(locked);settings->setDisabled(locked);});
 auto summaryTimer=new QTimer(this);connect(summaryTimer,&QTimer::timeout,this,[=]{
    auto s=motion->feedback();QStringList axes;
    if(s)for(const auto& a:s->axes)axes<<((a.flags&MASK_FOLLOW_ERR)?"故障":(a.flags&MASK_MOTION_DONE)?"静止":"运动");
    bool fault=s&&(s->global&(MASK_ESTOP|MASK_ERROR_MSG));
    motionSummary->setText(s?"● ACT420 · "+QString(fault?"异常":"已连接")+"    XYZ · "+axes.join("/"):"● ACT420 · 未连接    XYZ · 未知");
    motionSummary->setStyleSheet(fault?"color:#ff6464":s?"color:#66ca7a":"color:#daa953");
    lensSummary->setText("● 镜头 · "+lensStatus->text());lensSummary->setStyleSheet(lens.responseConfirmed()?"color:#66ca7a":"color:#daa953");
 });summaryTimer->start(400);
 connect(&camera,&CameraController::shotFinished,this,[this](quint64 id,QString,QImage im,QString error){if(id==0){log(error.isEmpty()?"单次拍摄完成":error);if(!im.isNull())display();}});
 connect(save,&QPushButton::clicked,this,[this]{auto im=camera.latest();if(im.isNull())return;auto path=QFileDialog::getSaveFileName(this,"保存图像",{},"PNG (*.png)");if(!path.isEmpty())log(im.save(path)?"图像已保存："+path:"图像保存失败");});
 connect(&camera,&CameraController::log,this,&MainWindow::log);connect(&lens,&LensController::log,this,&MainWindow::log);connect(&camera,&CameraController::stateChanged,this,&MainWindow::updateStates);connect(&lens,&LensController::stateChanged,this,&MainWindow::updateStates);connect(&camera,&CameraController::frameReady,this,&MainWindow::display,Qt::QueuedConnection);connect(&camera,&CameraController::parametersRead,this,[this](double e,double g,bool a){exposure->setValue(e);gain->setValue(g);autoExposure->setChecked(a);});connect(&lens,&LensController::actualUnavailable,this,[this,raw]{lastRaw.reset();raw->setText("原始控制器倍率：未知");actual->setText("校准倍率：未知");});connect(&lens,&LensController::actual,this,[this,raw](double v){
     lastRaw=v;
     raw->setText(QString("原始控制器倍率：%1 X").arg(v,0,'f',2));
     if(!lens.calibration.valid())return;
     actual->setText(QString("校准倍率：%1 X").arg(lens.calibration.calibrated(v),0,'f',2));
     log(raw->text()+" → "+actual->text());
 });
 setStyleSheet(R"(
 QWidget {background:#181818;color:#e3e3e3;font-family:'Microsoft YaHei UI';font-size:12px;}
 QLabel {background:transparent;} QLabel#title {font-size:21px;font-weight:600;color:#f7f7f7;} QLabel#badge {color:#a8a8a8;background:#2b2b2b;border-radius:12px;padding:7px 14px;}
 QLabel#section {font-size:15px;font-weight:600;} QLabel#muted {color:#949494;font-size:11px;} QLabel#preview {background:#0f0f0f;border:1px solid #393939;border-radius:12px;color:#8d8d8d;font-size:16px;}
 QLabel#status {color:#a9a9a9;padding:6px;} QLabel#actual {font-size:22px;font-weight:600;color:#ffffff;padding:4px 0 8px;}
 QGroupBox {background:#242424;border:1px solid #3a3a3a;border-radius:5px;font-weight:600;margin-top:8px;} QGroupBox::title {subcontrol-origin:margin;left:14px;padding:0 5px;color:#bfbfbf;}
 QPushButton {background:#363636;border:1px solid #494949;border-radius:6px;padding:4px 6px;} QPushButton:hover {background:#4b4b4b;border-color:#7e7e7e;} QPushButton:pressed {background:#2a2a2a;} QPushButton:disabled {background:#292929;color:#727272;border-color:#3a3a3a;} QPushButton#primary {background:#145d9f;border-color:#267ecc;color:white;} QPushButton#primary:disabled {background:#363636;color:#828282;border-color:#3f3f3f;}
 QComboBox,QDoubleSpinBox {background:#1c1c1c;border:1px solid #494949;border-radius:6px;padding:4px;selection-background-color:#585858;} QDoubleSpinBox#targetZoom {font-size:19px;color:#f6f6f6;} QComboBox QAbstractItemView {background:#242424;selection-background-color:#525252;}
 QTabBar::tab {background:#24272a;padding:5px 12px;} QGraphicsView {border:1px solid #363c43;} QTableWidget {background:#181a1c;gridline-color:#35383c;} QHeaderView::section {background:#212427;color:#e0e5ea;padding:4px;border:1px solid #303339;} QPushButton#halt {color:#ff9a92;} QTabBar::tab:selected {background:#135b9b;color:white;} QPlainTextEdit {background:#161616;border:1px solid #363636;border-radius:8px;padding:7px;font-family:Consolas;font-size:11px;color:#a5a5a5;}
 QSlider::groove:horizontal {height:6px;background:#464646;border-radius:3px;} QSlider::sub-page:horizontal {background:#868686;border-radius:3px;} QSlider::handle:horizontal {background:#f2f2f2;border:3px solid #868686;width:16px;margin:-8px 0;border-radius:10px;}
 QScrollBar:vertical {width:7px;background:#181818;} QScrollBar::handle:vertical {background:#494949;border-radius:3px;min-height:30px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
 )");cameras->addItems(camera.enumerate());refresh();updateStates();
}
MainWindow::~MainWindow(){
 disconnect(&camera,nullptr,this,nullptr);disconnect(&lens,nullptr,this,nullptr);
 delete takeCentralWidget();
 camera.close();lens.close();
}
void MainWindow::updateStates(){
 const bool responseConfirmed = lens.responseConfirmed();
 QString connectionDescription = QStringLiteral("串口未连接");
 QString indicatorColor = QStringLiteral("#727272");
 if (lens.connected()) {
     connectionDescription = QStringLiteral("串口已打开 · 镜头响应未确认");
 }
 if (lens.awaitingResponse()) {
     connectionDescription = QStringLiteral("串口已打开 · 正在等待镜头响应");
     indicatorColor = QStringLiteral("#a3a3a3");
 } else if (responseConfirmed) {
     connectionDescription = QStringLiteral("镜头已响应 · 通信已确认");
     indicatorColor = QStringLiteral("#39bd55");
 }
 if (lens.locked()) {
     connectionDescription = lens.awaitingResponse() ? QStringLiteral("正在核实镜头倍率") :
         lens.awaitingStopConfirmation() ? QStringLiteral("请现场确认镜头已停止") : QStringLiteral("镜头运动中，请等待");
 }
 lensConnectionDot->setStyleSheet(
     QString("background-color: %1; border-radius: 5px;").arg(indicatorColor));
 lensConnectionDot->setToolTip(connectionDescription);
 lensConnectionDot->setAccessibleName(connectionDescription);
 findChild<QPushButton*>("recoverLens")->setVisible(lens.awaitingStopConfirmation());
 lensStatus->setText(connectionDescription);for(auto b:findChildren<QPushButton*>()){auto t=b->text();if(t=="开始采集"||t=="单次拍摄")b->setEnabled(camera.connected()&&!camera.isRunning());if(t=="停止采集")b->setEnabled(camera.isRunning());if(t=="连接相机"||t=="刷新相机")b->setEnabled(!camera.connected());if(t=="断开相机")b->setEnabled(camera.connected());if(t=="设置倍率"||t.startsWith("倍率 ")||t=="一键复位 / 归零"||t=="读取当前倍率")b->setEnabled(lens.connected()&&!lens.locked());}cameraStatus->setStyleSheet(camera.connected()?"color:#66ca7a":"color:#daa953");cameraStatus->setText(camera.connected()?(camera.isRunning()?"相机已连接 · 正在采集":"相机已连接 · 停止采集"):"相机未连接");}
void MainWindow::log(const QString&s){QString line=QDateTime::currentDateTime().toString(Qt::ISODateWithMs)+" "+s;logs->appendPlainText(line);QDir().mkpath("logs");QFile f("logs/session.log");if(f.open(QIODevice::WriteOnly|QIODevice::Append))f.write((line+"\n").toUtf8());if(s.startsWith("采集 "))cameraStatus->setText(s);}
void MainWindow::display(){auto im=camera.latest();if(!im.isNull())preview->setPixmap(QPixmap::fromImage(im).scaled(preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}
void MainWindow::resizeEvent(QResizeEvent*e){QMainWindow::resizeEvent(e);display();}
void MainWindow::diagnostic(){if(cameras->count()) {camera.open(0);camera.begin();}int i=ports->findData("COM9");if(i>=0){lens.open("COM9");lens.query();}QTimer::singleShot(8000,this,[this]{camera.stop();auto im=camera.latest();if(!im.isNull())log(im.save("logs/camera_test.png")?"真实帧测试图已保存":"测试图保存失败");grab().save("logs/window_test.png");lens.close();camera.close();QApplication::quit();});}








bool MainWindow::checkCalibrationDisplay(){
 if(lens.connected())return false;
 lens.acceptBytes(QByteArray::fromHex("AB5300E5CD"));
 bool ok=actual->text()==QStringLiteral("校准倍率：3.01 X");
 target->setValue(5.0);
 ok=ok && actual->text()==QStringLiteral("校准倍率：3.01 X");
 lens.close();
 return ok && actual->text()==QStringLiteral("校准倍率：未知");
}
