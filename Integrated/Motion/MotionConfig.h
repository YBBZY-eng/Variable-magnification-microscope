#pragma once
#include <QSettings>
#include <QString>
struct MotionConfig {
    static int direction(int axis) {
        QSettings settings("config/MotionPanel.ini",QSettings::IniFormat);
        int sign=settings.value("Direction/"+QString("XYZ").mid(axis,1),1).toInt();
        return sign==1 || sign==-1 ? sign : 0;
    }
};
