// Common-cathode triode gain stage solved per sample (Newton, 3 unknowns:
// grid, cathode, plate), driven by a LinearCircuit input network so grid
// current loads the previous circuit (blocking distortion / bias shift).
#pragma once
#include "Koren.h"
#include "LinearCircuit.h"

namespace amp {

inline bool solve3(double J[3][3], double F[3], double dx[3]) {
    const double det = J[0][0] * (J[1][1] * J[2][2] - J[1][2] * J[2][1])
                     - J[0][1] * (J[1][0] * J[2][2] - J[1][2] * J[2][0])
                     + J[0][2] * (J[1][0] * J[2][1] - J[1][1] * J[2][0]);
    if (std::fabs(det) < 1e-300) return false;
    const double id = 1.0 / det;
    double b[3] = {-F[0], -F[1], -F[2]};
    dx[0] = id * (b[0] * (J[1][1] * J[2][2] - J[1][2] * J[2][1]) - J[0][1] * (b[1] * J[2][2] - J[1][2] * b[2]) + J[0][2] * (b[1] * J[2][1] - J[1][1] * b[2]));
    dx[1] = id * (J[0][0] * (b[1] * J[2][2] - J[1][2] * b[2]) - b[0] * (J[1][0] * J[2][2] - J[1][2] * J[2][0]) + J[0][2] * (J[1][0] * b[2] - b[1] * J[2][0]));
    dx[2] = id * (J[0][0] * (J[1][1] * b[2] - b[1] * J[2][1]) - J[0][1] * (J[1][0] * b[2] - b[1] * J[2][0]) + b[0] * (J[1][0] * J[2][1] - J[1][1] * J[2][0]));
    return true;
}

class TriodeStage {
public:
    TriodeParams tube = TriodeParams::ecc83();
    double B = 365.0, Ra = 100e3, Rk = 1.5e3, Ck = 0.0;
    double Rtap = 0.0; // if > 0, output is taken at B - Ip*Rtap (split plate load)

    void prepare(double sampleRate) { T = 1.0 / sampleRate; gck = Ck > 0 ? 2.0 * Ck / T : 0.0; initDC(); }
    void setCathode(double rk, double ck) {
        Rk = rk; Ck = ck; gck = Ck > 0 ? 2.0 * Ck / T : 0.0;
    }

    void initDC() {
        double vk = 1.0, vp = B * 0.6;
        for (int it = 0; it < 100; ++it) {
            auto e = triode(tube, vp - vk, -vk);
            double F0 = e.ip - vk / Rk, F1 = (B - vp) / Ra - e.ip;
            double a = e.dVpk, b = e.dVgk;
            double J00 = -a - b - 1.0 / Rk, J01 = a, J10 = a + b, J11 = -1.0 / Ra - a;
            double det = J00 * J11 - J01 * J10;
            double d0 = (-F0 * J11 + F1 * J01) / det, d1 = (-F1 * J00 + F0 * J10) / det;
            vk += std::clamp(d0, -5.0, 5.0); vp += std::clamp(d1, -50.0, 50.0);
            if (std::fabs(d0) + std::fabs(d1) < 1e-9) break;
        }
        vg = 0.0; this->vk = vk; this->vp = vp;
        ckv = vk; cki = 0.0;
        ip = (B - vp) / Ra;
        outDC = Rtap > 0 ? B - ip * Rtap : vp;
        // small-signal output resistance (for the next network's source resistance)
        auto e = triode(tube, vp - vk, -vk);
        rp = e.dVpk > 0 ? 1.0 / e.dVpk : 1e6;
        gm = e.dVgk;
    }
    double plateOutputResistance() const { return 1.0 / (1.0 / Ra + 1.0 / rp); }
    double smallSignalGain() const { const double mu = gm * rp; return mu * Ra / (rp + Ra); }

    // Runs one sample. 'net' must already have had solveOC() called; its output 0 is our grid.
    double process(LinearCircuit& net) {
        const double vth = net.voc(0);
        const double rth = std::max(net.z(0, 0), 1.0);
        const double Jk = gck * ckv + cki;
        double ig = 0.0;
        for (int it = 0; it < 8; ++it) {
            double dig;
            ig = gridCurrent(tube.kgc, vg - vk, dig);
            auto e = TriodeTable::ecc83().eval(vp - vk, vg - vk);
            const double a = e.dVpk, b = e.dVgk;
            double F[3] = {
                (vth - vg) / rth - ig,
                e.ip + ig - vk / Rk - (gck * vk - Jk),
                (B - vp) / Ra - e.ip };
            double J[3][3] = {
                {-1.0 / rth - dig, dig, 0.0},
                {b + dig, -a - b - dig - 1.0 / Rk - gck, a},
                {-b, a + b, -1.0 / Ra - a} };
            double dx[3];
            if (!solve3(J, F, dx)) break;
            vg += std::clamp(dx[0], -20.0, 20.0);
            vk += std::clamp(dx[1], -20.0, 20.0);
            vp += std::clamp(dx[2], -100.0, 100.0);
            ip = e.ip;
            if (std::fabs(dx[0]) + std::fabs(dx[1]) + std::fabs(dx[2]) < 2e-5) break;
        }
        double dig;
        ig = gridCurrent(tube.kgc, vg - vk, dig);
        ip = (B - vp) / Ra;
        net.commit(ig);
        const double ic = gck * vk - Jk;
        ckv = vk; cki = ic;
        const double out = Rtap > 0 ? B - ip * Rtap : vp;
        if (!std::isfinite(out)) { initDC(); return 0.0; }
        return out - outDC;
    }

    double outDC = 0.0;
private:
    double T = 1.0 / 48000.0, gck = 0.0;
    double vg = 0, vk = 0, vp = 0, ip = 0, ckv = 0, cki = 0, rp = 62e3, gm = 1.6e-3;
};

} // namespace amp
