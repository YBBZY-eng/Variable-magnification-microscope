#pragma once
#include <QSettings>
#include <QCoreApplication>
#include <cmath>
#include <optional>

struct Calibration {
    double slope, intercept;
    static Calibration load() {
        QSettings settings(QCoreApplication::applicationDirPath() + "/config/Calibration.ini", QSettings::IniFormat);
        bool s, i;
        double a = settings.value("calibration/slope").toDouble(&s);
        double b = settings.value("calibration/intercept").toDouble(&i);
        return {s && i ? a : 0.0, b};
    }
    bool valid() const { return slope > 0 && std::isfinite(slope) && std::isfinite(intercept); }
    double calibrated(double raw) const { return slope * raw + intercept; }
    std::optional<unsigned short> command(double target) const {
        if (!valid() || !std::isfinite(target)) return {};
        double raw = (target - intercept) / slope;
        if (raw < 0.6 || raw > 7.2) return {};
        return static_cast<unsigned short>(std::lround(raw * 100));
    }
};
