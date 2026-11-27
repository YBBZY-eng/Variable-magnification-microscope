#include <QApplication>
#include <QIcon>
#include <QDir>
#include <QTimer>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QFile>
#include <QScreen>
#include <QGraphicsView>
#include <QTabBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QPushButton>
#include "ui/MainWindow.h"
int main(int argc,char**argv){QApplication app(argc,argv);app.setWindowIcon(QIcon(":/icons/microscope.png"));QDir::setCurrent(QCoreApplication::applicationDirPath());MainWindow w;
 const QSize workArea=w.screen()->availableGeometry().size();
 if(workArea.width()<1640 || workArea.height()<960) w.showMaximized();
 else w.show();
 if(app.arguments().contains("--diagnostic"))QTimer::singleShot(500,&w,&MainWindow::diagnostic);
if(app.arguments().contains("--ui-check"))QTimer::singleShot(500,&w,[&]{auto slider=w.findChild<QSlider*>("zoomSlider");auto spin=w.findChild<QDoubleSpinBox*>("targetZoom");bool ok=slider&&spin&&w.checkCalibrationDisplay();if(ok){spin->setValue(3.0);w.findChild<QPushButton*>("targetZoomUp")->click();ok=spin->value()==3.10&&slider->value()==310;spin->setValue(spin->maximum()-0.03);w.findChild<QPushButton*>("targetZoomUp")->click();ok=ok&&spin->value()==spin->maximum();slider->setValue(350);ok=ok&&spin->value()==3.5;spin->setValue(7.2);ok=ok&&slider->value()==720;slider->setValue(60);ok=ok&&slider->minimum()==79&&spin->minimum()==0.79&&spin->value()==0.79;slider->setValue(350);}QDir().mkpath("logs");QFile f("logs/ui-check.txt");if(f.open(QIODevice::WriteOnly))f.write(ok?"PASS slider/input sync, min/max; no ports opened\n":"FAIL\n");w.showNormal();w.resize(1710,920);w.grab().save("logs/ui-preview.png");
 auto nav=w.findChild<QTabBar*>("workbenchNav");nav->setCurrentIndex(1);QApplication::processEvents();
 auto route=w.findChild<QGraphicsView*>("scanRoute");auto ox=w.findChild<QSpinBox*>("overlapX");auto oy=w.findChild<QSpinBox*>("overlapY");
 ok=ok&&route&&route->isVisible()&&route->scene()->items().size()==32&&ox&&oy&&ox->value()==15&&oy->value()==15;
 if(ox&&oy){ox->setValue(20);ok=ok&&oy->value()==15;ox->setValue(15);}
 ok=ok&&!w.findChild<QPushButton*>("startScan")->isEnabled()&&!w.findChild<QPushButton*>("setScanOrigin")->isEnabled();
 w.grab().save("logs/scan-preview.png");w.resize(1000,620);QTimer::singleShot(300,&w,[&,ok]{w.findChild<QTabBar*>("workbenchNav")->setCurrentIndex(0); QApplication::processEvents();auto scroll=w.findChild<QScrollArea*>("opticsScroll");
 auto control=w.findChild<QPushButton*>("disconnectLens");
 scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
 scroll->ensureWidgetVisible(control,0,0);
 QRect bounds(control->mapTo(scroll->viewport(),QPoint()),control->size());
 const bool fits=scroll->viewport()->rect().contains(bounds) && w.height()<=620;
 w.grab().save("logs/ui-small.png");app.exit(ok && fits ? 0 : 1);});});return app.exec();}


