#pragma once
#include <cmath>

namespace amp {

constexpr double kPi = 3.14159265358979323846;

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
    // analog prototype H(s) = (B0 + B1 s + B2 s^2)/(A0 + A1 s + A2 s^2), bilinear with prewarp at fw
    void setAnalog(double B0, double B1, double B2, double A0, double A1, double A2, double fs, double fw) {
        const double w = 2.0 * kPi * fw;
        const double K = w / std::tan(w / (2.0 * fs));
        const double K2 = K * K;
        const double a0 = A0 + A1 * K + A2 * K2;
        b0 = (B0 + B1 * K + B2 * K2) / a0;
        b1 = (2 * B0 - 2 * B2 * K2) / a0;
        b2 = (B0 - B1 * K + B2 * K2) / a0;
        a1 = (2 * A0 - 2 * A2 * K2) / a0;
        a2 = (A0 - A1 * K + A2 * K2) / a0;
    }
    void lowpass(double f, double q, double fs) { const double w = 2 * kPi * f; setAnalog(w * w, 0, 0, w * w, w / q, 1, fs, f); }
    void highpass(double f, double q, double fs) { const double w = 2 * kPi * f; setAnalog(0, 0, 1, w * w, w / q, 1, fs, f); }
    void highpass1(double f, double fs) { const double w = 2 * kPi * f; setAnalog(0, 1, 0, w, 1, 0, fs, f); }
    void lowpass1(double f, double fs) { const double w = 2 * kPi * f; setAnalog(w, 0, 0, w, 1, 0, fs, f); }
    // first-order shelf (1 + s/wz)/(1 + s/wp)
    void shelf1(double fz, double fp, double fs) { const double wz = 2 * kPi * fz, wp = 2 * kPi * fp; setAnalog(1, 1 / wz, 0, 1, 1 / wp, 0, fs, std::sqrt(fz * fp)); }
    void peak(double f, double q, double gainDb, double fs) {
        const double A = std::pow(10.0, gainDb / 40.0), w = 2 * kPi * f;
        setAnalog(w * w, A * w / q, 1, w * w, w / (A * q), 1, fs, f);
    }
};

} // namespace amp
