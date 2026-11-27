#pragma once
#include <QMainWindow>
#include <QLabel>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPlainTextEdit>
#include "camera/CameraController.h"
#include "lens/LensController.h"
class MainWindow:public QMainWindow{
 Q_OBJECT
public: MainWindow(); ~MainWindow() override; void diagnostic(); bool checkCalibrationDisplay();
private:
 std::optional<double> lastRaw;
 CameraController camera; LensController lens;
 QLabel *preview,*cameraStatus,*lensStatus,*lensConnectionDot,*actual;QComboBox *cameras,*ports;QDoubleSpinBox *target,*exposure,*gain;QCheckBox*autoExposure;QPlainTextEdit*logs;
 void log(const QString&s);void updateStates();void display();
protected:void resizeEvent(QResizeEvent*e)override;
};

