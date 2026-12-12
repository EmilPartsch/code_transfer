// Full chain at the oversampled rate: OD-808 -> GP-1000 preamp -> Mesa 2:Ninety power amp.
#pragma once
#include "Overdrive808.h"
#include "PreampGP1k.h"
#include "MesaPowerAmp.h"

namespace amp {

class AmpModel {
public:
    Overdrive808 od;
    PreampGP1k pre;
    MesaPowerAmp power;
    bool odOn = false, powerOn = true;
    double inputVolts = 0.5;   // volts peak for a 0 dBFS input
    double outputScale = 1.0 / 60.0;

    void prepare(double fs) {
        od.prepare(fs); pre.prepare(fs); power.prepare(fs);
        calibrateFeedback(fs);
        dcBlock.highpass1(5.0, fs);
    }
    void update() { od.update(); pre.update(); power.updateParams(); }

    double process(double x) {
        double v = x * inputVolts;
        if (odOn) v = od.process(v);
        v = pre.process(v);
        double y;
        if (powerOn) y = power.process(v) * outputScale;
        else y = v * (1.0 / 80.0);
        return dcBlock.process(y);
    }

private:
    Biquad dcBlock;
    // pick NFB polarity so the loop reduces gain (checked with a small 1 kHz tone)
    void calibrateFeedback(double fs) {
        double best = 1.0, bestAmp = 1e30;
        for (double sgn : {1.0, -1.0}) {
            power.fbSign = sgn;
            power.prepare(fs);
            power.fbSign = sgn;
            double amp = 0;
            const int n = (int)(fs * 0.15);
            for (int i = 0; i < n; ++i) {
                const double y = power.process(0.02 * std::sin(2 * kPi * 1000.0 * i / fs));
                if (!std::isfinite(y)) { amp = 1e30; break; }
                if (i > n / 2) amp = std::max(amp, std::fabs(y));
            }
            if (amp < bestAmp) { bestAmp = amp; best = sgn; }
        }
        power.fbSign = best;
        power.prepare(fs);
        power.fbSign = best;
    }
};

} // namespace amp
