#pragma once
#include <QtCore>
#include <array>
struct AxisState {
    double position=0, lower=0, upper=0, maximumSpeed=0;
    long counts=0;
    unsigned flags=0;
    bool scale=false;
};
struct MotionState {
    std::array<AxisState,3> axes;
    unsigned global=0;
};
Q_DECLARE_METATYPE(MotionState)
