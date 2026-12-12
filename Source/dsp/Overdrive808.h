// Maxon OD-808 (Tube Screamer family) from the matsumin Ver1.2 schematic.
// Clipping stage: non-inverting op-amp, 4k7 + 0.05uF to bias, feedback
// (51k + 500kA drive) || 50pF || antiparallel silicon diodes.
// Tone stage: 1k / 0.22uF low-pass into an active tone control (20kA, 220R + 0.22uF, 1k feedback).
#pragma once
#include "LinearCircuit.h"
#include "Filters.h"
#include <cmath>

namespace amp {

class Overdrive808 {
public:
    double drive = 0.5, tone = 0.5, level = 0.5;

    void prepare(double fs) {
        T = 1.0 / fs;
        inHP.highpass1(1.0 / (2 * kPi * 10e3 * 1e-6), fs);   // 1uF into 10k (to bias)
        outHP.highpass1(1.0 / (2 * kPi * 100e3 * 1e-6), fs);  // 1uF into 100k (to bias)
        gcf = 2.0 * 50e-12 / T;
        tn = LinearCircuit();
        const int G = LinearCircuit::GND;
        int A = tn.addNode(), W = tn.addNode(), X = tn.addNode(), M = tn.addNode(), O = tn.addNode();
        tn.setSource(A, 1e3);
        tn.addC(A, G, 0.22e-6); tn.addR(A, G, 10e3);
        rA = tn.addR(A, W, 10e3); rM = tn.addR(W, M, 10e3);
        tn.addR(W, X, 220.0); tn.addC(X, G, 0.22e-6);
        tn.addR(M, O, 1e3);
        tn.addOpamp(A, M, O);
        tn.setOutputs(O);
        tn.prepare(fs);
        reset();
        update();
    }
    void reset() { vc = 0; iPrev = 0; vf = 0; cfv = 0; cfi = 0; tn.reset(); inHP.reset(); outHP.reset(); }

    void update() {
        Rf = 51e3 + 500e3 * taperA(drive);
        const double t = taperA(tone);
        tn.setR(rA, 10.0 + 20e3 * t);
        tn.setR(rM, 10.0 + 20e3 * (1.0 - t));
        tn.rebuild();
    }

    double process(double vin) {
        vin = inHP.process(vin);
        // current through 4k7 + 0.05uF from V- (= vin) to bias (trapezoidal)
        const double k = T / (2.0 * 0.05e-6);
        const double i = (vin - vc - k * iPrev) / (4.7e3 + k);
        vc += k * (i + iPrev);
        iPrev = i;
        // feedback element voltage vf: i = vf/Rf + C50 + diodes
        const double J = gcf * cfv + cfi;
        double v = vf;
        for (int it = 0; it < 20; ++it) {
            const double x = v / nVt;
            const double ex = std::exp(std::clamp(x, -40.0, 40.0)), emx = 1.0 / ex;
            const double id = Is * (ex - emx), did = Is * (ex + emx) / nVt;
            const double f = v / Rf + gcf * v - J + id - i;
            const double fp = 1.0 / Rf + gcf + did;
            const double d = -f / fp;
            v += std::clamp(d, -0.2, 0.2);
            if (std::fabs(d) < 1e-9) break;
        }
        vf = v;
        cfi = gcf * v - J; cfv = v;
        double clip = rail(vin + v);
        tn.solveOC(clip);
        double y = rail(tn.voc(0));
        tn.commit();
        return outHP.process(y) * taperB(level) * 1.6;
    }

private:
    static double taperA(double x) { x = std::clamp(x, 0.0, 1.0); return (std::pow(30.0, x) - 1.0) / 29.0; }
    static double taperB(double x) { return std::clamp(x, 0.0, 1.0); }
    static double rail(double v) { const double r = 3.6; return r * std::tanh(v / r); } // 9V supply, ~+/-3.6V swing
    static constexpr double Is = 2.52e-9, nVt = 1.752 * 0.02585;
    double T = 1.0 / 48000, Rf = 100e3, gcf = 0;
    double vc = 0, iPrev = 0, vf = 0, cfv = 0, cfi = 0;
    int rA = 0, rM = 0;
    LinearCircuit tn;
    Biquad inHP, outHP;
};

} // namespace amp
