// Koren tube models with analytic derivatives.
// Triode: N. Koren, "Improved VT models for SPICE simulations" (1996).
#pragma once
#include <cmath>
#include <algorithm>
#include <vector>

namespace amp {

struct TriodeParams {
    double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
    // grid conduction: Ig = kgc * max(0, Vgk)^1.5
    double kgc = 0.0004;
    static TriodeParams ecc83() { return {}; }
};

struct TriodeEval { double ip, dVpk, dVgk; };

inline double softplus(double z, double& sig) {
    if (z > 30.0) { sig = 1.0; return z; }
    if (z < -30.0) { double e = std::exp(z); sig = e; return e; }
    double e = std::exp(z);
    sig = e / (1.0 + e);
    return std::log1p(e);
}

inline TriodeEval triode(const TriodeParams& p, double vpk, double vgk) {
    vpk = std::max(vpk, 1e-3);
    const double s = std::sqrt(p.kvb + vpk * vpk);
    const double z = p.kp * (1.0 / p.mu + vgk / s);
    double sig;
    const double L = softplus(z, sig);
    const double e1 = vpk / p.kp * L;
    if (e1 <= 1e-12) return {0.0, 0.0, 0.0};
    const double pw = std::pow(e1, p.ex - 1.0);
    const double ip = 2.0 * pw * e1 / p.kg1;
    const double dIdE = 2.0 * p.ex * pw / p.kg1;
    const double dEdVg = vpk * sig / s;
    const double dEdVp = L / p.kp - vpk * vpk * vgk * sig / (s * s * s);
    return {ip, dIdE * dEdVp, dIdE * dEdVg};
}

// Tabulated 12AX7 (bilinear, consistent derivatives) - ~5x faster than the closed form.
class TriodeTable {
public:
    static const TriodeTable& ecc83() { static const TriodeTable t(TriodeParams::ecc83()); return t; }
    TriodeEval eval(double vpk, double vgk) const {
        const double fx = (vpk - p0) * invDp, fy = (vgk - g0) * invDg;
        if (fx < 0.0 || fy < 0.0 || fx >= NP - 1 || fy >= NG - 1) return triode(par, vpk, vgk);
        const int i = (int)fx, j = (int)fy;
        const double ax = fx - i, ay = fy - j;
        const float* r0 = &tab[j * NP + i];
        const float* r1 = r0 + NP;
        const double c00 = r0[0], c10 = r0[1], c01 = r1[0], c11 = r1[1];
        const double lo = c00 + ax * (c10 - c00), hi = c01 + ax * (c11 - c01);
        return {lo + ay * (hi - lo),
                ((1 - ay) * (c10 - c00) + ay * (c11 - c01)) * invDp,
                (hi - lo) * invDg};
    }
private:
    static constexpr int NP = 1201, NG = 701;
    static constexpr double p0 = 0.0, dP = 0.5, g0 = -30.0, dG = 0.05;
    static constexpr double invDp = 1.0 / dP, invDg = 1.0 / dG;
    TriodeParams par;
    std::vector<float> tab;
    explicit TriodeTable(const TriodeParams& p) : par(p), tab((size_t)NP * NG) {
        for (int j = 0; j < NG; ++j)
            for (int i = 0; i < NP; ++i)
                tab[(size_t)j * NP + i] = (float)triode(p, p0 + i * dP, g0 + j * dG).ip;
    }
};

// grid current (diode-ish), returns current and derivative
inline double gridCurrent(double kgc, double vgk, double& d) {
    if (vgk <= 0.0) { d = 0.0; return 0.0; }
    const double r = std::sqrt(vgk);
    d = 1.5 * kgc * r;
    return kgc * vgk * r;
}

struct PentodeParams {
    // 6L6GC (Koren)
    double mu = 8.7, ex = 1.35, kg1 = 1460.0, kg2 = 4500.0, kp = 48.0, kvb = 12.0;
    double kgc = 0.0005;
};

struct PentodeEval { double ip, dVp, ig2; };

// vg1, vg2, vp relative to cathode (cathode grounded)
inline PentodeEval pentode(const PentodeParams& p, double vg1, double vg2, double vp) {
    vg2 = std::max(vg2, 1.0);
    vp = std::max(vp, 0.0);
    const double z = p.kp * (1.0 / p.mu + vg1 / vg2);
    double sig;
    const double L = softplus(z, sig);
    const double e1 = vg2 / p.kp * L;
    PentodeEval r{0.0, 0.0, 0.0};
    if (e1 > 1e-12) {
        const double a = 2.0 * std::pow(e1, p.ex) / p.kg1;
        const double at = std::atan(vp / p.kvb);
        r.ip = a * at;
        r.dVp = a * (1.0 / p.kvb) / (1.0 + (vp / p.kvb) * (vp / p.kvb));
    }
    const double x = vg2 / p.mu + vg1;
    if (x > 0.0) r.ig2 = std::pow(x, p.ex) / p.kg2;
    return r;
}

// Tabulated 6L6: the vg1/vg2-dependent factor and screen current are tabled; atan(Vp) stays analytic.
class PentodeTable {
public:
    static const PentodeTable& l6() { static const PentodeTable t{PentodeParams{}}; return t; }
    PentodeEval eval(double vg1, double vg2, double vp) const {
        const double fx = (vg1 - g0) * invDg, fy = (vg2 - s0) * invDs;
        if (fx < 0.0 || fy < 0.0 || fx >= NG - 1 || fy >= NS - 1) return pentode(par, vg1, vg2, vp);
        const int i = (int)fx, j = (int)fy;
        const double ax = fx - i, ay = fy - j;
        const float* r0 = &tab[(size_t)j * NG + i];
        const float* r1 = r0 + NG;
        const double a = (1 - ay) * (r0[0] + ax * (r0[1] - r0[0])) + ay * (r1[0] + ax * (r1[1] - r1[0]));
        vp = std::max(vp, 0.0);
        const double u = vp / par.kvb;
        PentodeEval r;
        r.ip = a * std::atan(u);
        r.dVp = a / (par.kvb * (1.0 + u * u));
        const float* q0 = &scr[(size_t)j * NG + i];
        const float* q1 = q0 + NG;
        r.ig2 = (1 - ay) * (q0[0] + ax * (q0[1] - q0[0])) + ay * (q1[0] + ax * (q1[1] - q1[0]));
        return r;
    }
    double screenCurrent(double vg1, double vg2) const {
        const double fx = (vg1 - g0) * invDg, fy = (vg2 - s0) * invDs;
        if (fx < 0.0 || fy < 0.0 || fx >= NG - 1 || fy >= NS - 1) return pentode(par, vg1, vg2, 0.0).ig2;
        const int i = (int)fx, j = (int)fy;
        const double ax = fx - i, ay = fy - j;
        const float* q0 = &scr[(size_t)j * NG + i];
        const float* q1 = q0 + NG;
        return (1 - ay) * (q0[0] + ax * (q0[1] - q0[0])) + ay * (q1[0] + ax * (q1[1] - q1[0]));
    }
private:
    static constexpr int NG = 841, NS = 461;
    static constexpr double g0 = -170.0, dG = 0.25, s0 = 40.0, dS = 1.0;
    static constexpr double invDg = 1.0 / dG, invDs = 1.0 / dS;
    PentodeParams par;
    std::vector<float> tab, scr;
    explicit PentodeTable(const PentodeParams& p) : par(p), tab((size_t)NG * NS), scr((size_t)NG * NS) {
        for (int j = 0; j < NS; ++j)
            for (int i = 0; i < NG; ++i) {
                auto e = pentode(p, g0 + i * dG, s0 + j * dS, 1e9); // atan -> pi/2
                tab[(size_t)j * NG + i] = (float)(e.ip / (kPiHalf));
                scr[(size_t)j * NG + i] = (float)e.ig2;
            }
    }
    static constexpr double kPiHalf = 1.57079632679489661923;
};

} // namespace amp
