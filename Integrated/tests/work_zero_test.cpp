#include "ui/MotionPanel.h"
#include <iostream>

int main(int argc,char** argv){
    QApplication app(argc,argv);
    MotionPanel panel;
    auto tabs=panel.findChild<QTabWidget*>();
    QWidget* page=nullptr;
    for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)=="工作零点")page=tabs->widget(i);
    if(auto scroll=qobject_cast<QScrollArea*>(page))page=scroll->widget();
    if(!page)return 1;
    auto fields=page->findChildren<QDoubleSpinBox*>();
    auto table=panel.findChild<QTableWidget*>();
    auto click=[&](QString text){
        for(auto b:page->findChildren<QPushButton*>())if(b->text()==text){b->click();return true;}
        return false;
    };
    if(fields.size()!=3||page->isEnabled()||!table)return 2;
    MotionState s;
    for(int i=0;i<3;++i){s.axes[i].scale=true;s.axes[i].position=10+i;s.axes[i].flags=MASK_MOTION_DONE|MASK_RI_FOUND;}
    int moves=0;
    QObject::connect(panel.bus(),&MotionController::move,&app,[&]{++moves;});
    panel.bus()->sample(s);
    for(int i=0;i<3;++i)fields[i]->setValue(1+i);
    if(!click("将指定位置设为工作零点"))return 3;
    for(int i=0;i<3;++i)if(table->item(i,4)->text()!="9.000"||table->item(i,0)->text().toDouble()!=10+i)return 4;
    quint64 requested=0;
    QObject::connect(panel.bus(),&MotionController::requestWorkPosition,&app,[&](quint64 token){requested=token;});
    click("将当前位置设为工作零点");
    if(!requested)return 5;
    panel.bus()->workPosition(requested,{10,11,12},{});
    for(int i=0;i<3;++i)if(table->item(i,4)->text()!="0.000")return 6;
    s.axes[0].position=9.25;panel.bus()->sample(s);
    if(table->item(0,4)->text()!="-0.750")return 7;
    click("清除工作零点");panel.bus()->workPosition(requested,{10,11,12},{});
    if(table->item(0,4)->text()!="—"||moves)return 8;
    std::cout<<"PASS manual zero, feedback zero, signed travel, stale reply and no motion\n";
}
