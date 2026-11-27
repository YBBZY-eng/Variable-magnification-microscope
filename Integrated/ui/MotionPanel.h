#pragma once
#include <QtWidgets>
#include <optional>
#include "Motion/MotionConfig.h"
#include "Motion/MotionController.h"

class MotionPanel : public QWidget {
    Q_OBJECT
private:
    QElapsedTimer sampleAge;
    MotionController controller;
    MotionState latest{};
    bool valid=false, scanActive=false;
    int held=-1;
    QVector<double> saved;
    QDoubleSpinBox* speed=new QDoubleSpinBox;
    QComboBox* mode=new QComboBox;
    QComboBox* step=new QComboBox;
    QCheckBox* armed=new QCheckBox("现场已核实方向、速度和行程");
    QWidget* commands=new QWidget;
    QTableWidget* coords=new QTableWidget(3,5);
    QLabel* status=new QLabel("○ 未连接");
    QLabel* lockReason=new QLabel("运动锁定 · 等待有效位置反馈");
    QLabel* monitor=new QLabel("等待设备反馈");
    QPlainTextEdit* history=new QPlainTextEdit;
    QPushButton* enable=new QPushButton("使能电机");
    QPushButton* link=nullptr;
    QVector<double> workZero;
    quint64 zeroGeneration=0;
    QLabel* zeroSummary=new QLabel("工作零点 · 未设置");
    QWidget* zeroPage=new QWidget;
    void setWorkZero(QVector<double> xyz){
        ++zeroGeneration;
        workZero=xyz;
        zeroSummary->setText(xyz.isEmpty()?"工作零点 · 未设置":
            QString("工作零点（机械坐标）   X %1   Y %2   Z %3 mm").arg(xyz[0],0,'f',3).arg(xyz[1],0,'f',3).arg(xyz[2],0,'f',3));
        for(int i=0;i<3;++i)coords->setItem(i,4,new QTableWidgetItem(
            valid&&latest.axes[i].scale&&!xyz.isEmpty()?QString::number(latest.axes[i].position-xyz[i],'f',3):"—"));
        if(!xyz.isEmpty())record(zeroSummary->text());
    }
    QDateTime lastLog;
    void record(QString text){
        auto line=QDateTime::currentDateTime().toString("[hh:mm:ss.zzz] ")+text;
        history->appendPlainText(line);
        QDir().mkpath("logs"); QFile f("logs/motion.log");
        if(f.open(QIODevice::Append))f.write(line.toUtf8()+'\n');
    }
    void release(){
        if(held>=0){controller.halt(held);held=-1;}
    }
    void invalidate(QString msg){
        release();valid=false;setWorkZero({});emit referenceLost();saved.clear();armed->setChecked(false);commands->setEnabled(false);
        coords->clearContents();status->setText(msg);monitor->setText("状态未知");updateControls();
    }
    void updateControls(){
        QStringList reasons;
        if(!valid) reasons<<"等待有效位置反馈";
        else {
            if(latest.global&MASK_ESTOP) reasons<<"急停已触发";
            if(speed->value()<=0) reasons<<"操作速度为 0";
            if(!armed->isChecked()) reasons<<"尚未确认现场方向、速度和行程";
        }
        bool needsEnable=false;
        if(valid) for(const auto& a:latest.axes) needsEnable |= !(a.flags&1);
        enable->setEnabled(!scanActive && needsEnable && !(latest.global & (MASK_ESTOP|MASK_ERROR_MSG|MASK_JOYSTICK_ENABLE)));
        commands->setEnabled(reasons.isEmpty()&&!scanActive);zeroPage->setEnabled(valid&&!scanActive);
        QStringList missing;
        if(valid){
            for(int i=0;i<3;i++)
                if(!(latest.axes[i].flags&MASK_RI_FOUND)) missing<<QString("XYZ").mid(i,1);
        }
        QString text=reasons.isEmpty()?"执行前将校验轴状态":"运动锁定 · "+reasons.join("；");
        if(!missing.isEmpty()) text+=" ｜ "+missing.join("/")+" 未回原点：可单轴点动、步进；机械坐标软限位尚未生效";
        if(lockReason->text()!=text){lockReason->setText(text);record(text);}
    }
    void dispatch(QString kind,int axis,QVector<double> values){
        if(kind=="home"||kind=="sequence"){setWorkZero({});emit referenceLost();}
        if(commands->isEnabled()) controller.move(kind,axis,values,speed->value());
    }
signals:
    void referenceLost();
    void scanInterrupt();
public:
    std::optional<MotionState> feedback()const{return valid&&sampleAge.isValid()&&sampleAge.elapsed()<1000?std::optional<MotionState>(latest):std::nullopt;}
    bool scanArmed()const{return commands->isEnabled()&&armed->isChecked()&&speed->value()>0;}
    MotionController* bus(){return &controller;}
    double selectedSpeed()const{return speed->value();}
    void lockForScan(bool locked){scanActive=locked;++zeroGeneration;armed->setDisabled(locked);speed->setDisabled(locked);updateControls();}
    MotionPanel(){
        auto layout=new QVBoxLayout(this);
        auto title=new QLabel("ACT420   /   XYZ 运动控制");title->setObjectName("section");layout->addWidget(title);
        auto bar=new QHBoxLayout;layout->addLayout(bar);
        link=new QPushButton("连接 ACT420");auto unlink=new QPushButton("断开");
        bar->addWidget(status);bar->addStretch();bar->addWidget(link);bar->addWidget(enable);bar->addWidget(unlink);
        enable->setEnabled(false);
        connect(enable,&QPushButton::clicked,this,[this]{
            if(QMessageBox::question(this,"使能电机","确认现场可安全使能控制器脉冲输出？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
                controller.enableOutputs();
        });
        layout->addWidget(new QLabel("SDK 候选地址   192.168.237.232"));
        auto sdk=new QLabel("SDK 待检查");layout->addWidget(sdk);
        coords->setHorizontalHeaderLabels({"机械 mm","指令 counts","输入目标 mm","状态","工作 mm"});
        coords->setVerticalHeaderLabels({"X","Y","Z"});coords->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        coords->setEditTriggers(QAbstractItemView::NoEditTriggers);coords->setFixedHeight(123);
        coords->setFont(QFont("Consolas",11));layout->addWidget(coords);
        auto form=new QFormLayout;layout->addLayout(form);speed->setRange(0,1000);speed->setDecimals(3);
        speed->setSuffix(" mm/s");form->addRow("操作速度",speed);layout->addWidget(armed);lockReason->setWordWrap(true);layout->addWidget(lockReason);
        auto tabs=new QTabWidget; layout->addWidget(tabs,1);
        auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(commands);tabs->addTab(scroll,"手动与定位");
        auto zeroLayout=new QVBoxLayout(zeroPage);
        zeroLayout->addWidget(zeroSummary);
        auto note=new QLabel("工作坐标 = 机械反馈 − 工作零点。设置零点时导轨保持原位。定位和扫描使用机械坐标。");note->setWordWrap(true);zeroLayout->addWidget(note);
        auto formZero=new QFormLayout;zeroLayout->addLayout(formZero);
        std::array<QDoubleSpinBox*,3> entries;
        for(int i=0;i<3;++i){
            entries[i]=new QDoubleSpinBox;entries[i]->setRange(-100000,100000);entries[i]->setDecimals(3);entries[i]->setSuffix(" mm");
            formZero->addRow("指定机械 "+QString("XYZ").mid(i,1),entries[i]);
        }
        auto specified=new QPushButton("将指定位置设为工作零点");auto current=new QPushButton("将当前位置设为工作零点");
        auto clear=new QPushButton("清除工作零点");
        zeroLayout->addWidget(specified);zeroLayout->addWidget(current);zeroLayout->addWidget(clear);zeroLayout->addStretch();
        auto zeroScroll=new QScrollArea;zeroScroll->setWidgetResizable(true);zeroScroll->setWidget(zeroPage);tabs->addTab(zeroScroll,"工作零点");zeroPage->setDisabled(true);
        connect(specified,&QPushButton::clicked,this,[this,entries]{if(feedback()&&!scanActive)setWorkZero({entries[0]->value(),entries[1]->value(),entries[2]->value()});});
        connect(current,&QPushButton::clicked,this,[this]{if(feedback()&&!scanActive)controller.requestWorkPosition(++zeroGeneration);});
        connect(clear,&QPushButton::clicked,this,[this]{setWorkZero({});});
        connect(&controller,&MotionController::workPosition,this,[this](quint64 token,QVector<double> xyz,QString error){
            if(token!=zeroGeneration||!valid||scanActive)return;
            if(!error.isEmpty()){record(error);QMessageBox::warning(this,"工作零点",error);return;}
            if(xyz.size()==3)setWorkZero(xyz);
        });
        auto grid=new QGridLayout(commands);
        mode->addItems({"连续点动","步进点动"});step->addItems({"0.001","0.005","0.01","0.05","0.1","0.5","1","5"});
        grid->addWidget(mode,0,0);grid->addWidget(new QLabel("步长 mm"),0,1);grid->addWidget(step,0,2);
        const int rows[]={2,2,3,1,3,1},cols[]={0,2,1,1,3,3};
        for(int k=0;k<6;k++){
            int axis=k/2,sign=k%2?1:-1;
            auto b=new QPushButton(QString("XYZ").mid(axis,1)+(sign>0?" +":" −")); grid->addWidget(b,rows[k],cols[k]);
            connect(b,&QPushButton::pressed,this,[=]{
                if(held>=0)return;
                QVector<double> v(3);int direction=MotionConfig::direction(axis); if(!direction){record("轴方向配置无效");return;} v[axis]=direction*sign*(mode->currentIndex()?step->currentText().toDouble():0.000001);
                held=axis;dispatch(mode->currentIndex()?"step":"jog",axis,v);
            });connect(b,&QPushButton::released,this,[this]{release();});
        }
        int row=4;
        for(QString kind:{"absolute","relative"}){
            std::array<QDoubleSpinBox*,3> inputs;
            for(int i=0;i<3;i++){
                auto box=new QDoubleSpinBox;inputs[i]=box;box->setDecimals(3);box->setRange(-100000,100000);
                box->setPrefix((kind=="relative"?"Δ":"")+QString("XYZ").mid(i,1)+" ");
                grid->addWidget(box,row,i);
                if(kind=="absolute")connect(box,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[=](double v){coords->setItem(i,2,new QTableWidgetItem(QString::number(v,'f',3)));});
            }
            auto go=new QPushButton(kind=="absolute"?"绝对定位":"相对定位");grid->addWidget(go,row++,3);
            connect(go,&QPushButton::clicked,this,[=]{dispatch(kind,0,{inputs[0]->value(),inputs[1]->value(),inputs[2]->value()});});
        }
        auto save=new QPushButton("保存当前位置"),back=new QPushButton("返回保存位置");
        grid->addWidget(save,row,0,1,2);grid->addWidget(back,row++,2,1,2);
        connect(save,&QPushButton::clicked,this,[this]{
            for(auto a:latest.axes)if(!a.scale || !(a.flags&MASK_RI_FOUND) || !(a.flags&MASK_MOTION_DONE))return;
            saved={latest.axes[0].position,latest.axes[1].position,latest.axes[2].position};record("已保存 XYZ 位置");
        });connect(back,&QPushButton::clicked,this,[this]{if(saved.size()==3)dispatch("absolute",0,saved);});
        for(int i=0;i<3;i++){
            auto b=new QPushButton(QString("XYZ").mid(i,1)+" 找原点");grid->addWidget(b,row,i);
            connect(b,&QPushButton::clicked,this,[=]{
                bool ok=false;auto dir=QInputDialog::getItem(this,"确认现场找原点方向","搜索方向",{ "负向","正向"},0,false,&ok);
                if(ok){QVector<double> v(3);v[i]=dir=="负向"?-1:1;dispatch("home",i,v);}
            });
        }
        auto homeAll=new QPushButton("XYZ 找原点");grid->addWidget(homeAll,row,3);
        connect(homeAll,&QPushButton::clicked,this,[this]{
            QVector<double> directions;
            for(int i=0;i<3;i++){
                bool ok=false;
                auto choice=QInputDialog::getItem(this,"XYZ 依次找原点",QString("XYZ").mid(i,1)+" 搜索方向",{"负向","正向"},0,false,&ok);
                if(!ok)return;
                directions.append(choice=="负向"?-1:1);
            }
            dispatch("sequence",0,directions);
        });
        for(int k=0;k<grid->count();++k){auto w=grid->itemAt(k)->widget();if(w){w->setMinimumWidth(0);w->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);}}
        for(int col=0;col<4;col++)grid->setColumnStretch(col,1);
        grid->setRowStretch(row+1,1);monitor->setWordWrap(true);tabs->addTab(monitor,"轴状态");history->setReadOnly(true);history->setMaximumBlockCount(1500);tabs->addTab(history,"运动日志");
        auto stops=new QHBoxLayout;layout->addLayout(stops);
        for(int i=0;i<4;i++){
            auto b=new QPushButton(i==3?"停止全部":"停止 "+QString("XYZ").mid(i,1));stops->addWidget(b);b->setObjectName("halt");
            connect(b,&QPushButton::pressed,this,[this,i]{
                if(scanActive)emit scanInterrupt();
                if(i==3 || held==i) held=-1;
                controller.halt(i==3?-1:i);
            });
        }
        connect(link,&QPushButton::clicked,this,[=]{
            if(QMessageBox::question(this,"连接 ACT420","初始化可能使能电机。确认现场安全并连接？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
                link->setEnabled(false);status->setText("连接中");controller.open(false,200);}
        });connect(unlink,&QPushButton::clicked,this,[this]{if(scanActive)emit scanInterrupt();invalidate("断开中");controller.close();});
        connect(&controller,&MotionController::log,this,[=](QString msg){record(msg);if(msg.startsWith("SDK "))sdk->setText(msg);});
        connect(&controller,&MotionController::state,this,[=](QString s){invalidate(s);link->setEnabled(s=="未连接" || s=="初始化失败");});
        connect(&controller,&MotionController::sample,this,[=](MotionState s){
            if(valid)for(int i=0;i<3;++i)if((latest.axes[i].flags^s.axes[i].flags)&MASK_RI_FOUND){setWorkZero({});break;}
            sampleAge.start();valid=true;latest=s;status->setText(s.global&MASK_ESTOP?"● 急停":"● 已连接");status->setStyleSheet(s.global&MASK_ESTOP?"color:#ff5050":"color:#49c569");QStringList states;
            for(int i=0;i<3;i++){
                auto a=s.axes[i];auto put=[&](int col,QString text){coords->setItem(i,col,new QTableWidgetItem(text));};
                put(0,a.scale?QString::number(a.position,'f',3):"未知");put(1,QString::number(a.counts));put(4,workZero.size()==3&&a.scale?QString::number(a.position-workZero[i],'f',3):"—");put(3,a.flags&MASK_MOTION_DONE?"停止":"运动");
                states<<QString("%1   限位 +%2 / −%3   已回原点 %4   脉冲使能 %5   超差 %6").arg(QString("XYZ").mid(i,1)).arg(bool(a.flags&MASK_POS_LIMIT)).arg(bool(a.flags&MASK_NEG_LIMIT)).arg(bool(a.flags&MASK_RI_FOUND)).arg(bool(a.flags&1)).arg(bool(a.flags&MASK_FOLLOW_ERR));
            }
            monitor->setText(states.join("\n")+"\n急停 "+QString::number(bool(s.global&MASK_ESTOP)));updateControls();
            if(!lastLog.isValid() || lastLog.secsTo(QDateTime::currentDateTime())>=5){lastLog=QDateTime::currentDateTime();record("XYZ 光栅反馈 "+coords->item(0,0)->text()+" / "+coords->item(1,0)->text()+" / "+coords->item(2,0)->text());}
        });
        connect(armed,&QCheckBox::toggled,this,[this]{release();updateControls();});
        connect(speed,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{updateControls();});
        connect(tabs,&QTabWidget::currentChanged,this,[this]{release();});
        connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState s){if(s!=Qt::ApplicationActive)release();});
        commands->setEnabled(false);controller.probe();
    }
};


