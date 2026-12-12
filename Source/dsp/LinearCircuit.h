// Small modified-nodal-analysis solver for linear R/C networks.
// Capacitors use trapezoidal companion models. One voltage source with series
// resistance drives the input node; up to 2 "output" nodes can have nonlinear
// currents (tube grid current) drawn from them, so the network is presented to
// the tube as a per-sample Thevenin equivalent.  All voltages are AC (relative
// to the DC operating point), which works because the network is linear.
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace amp {

class LinearCircuit {
public:
    static constexpr int GND = -1;
    static constexpr int kMaxOut = 2;

    int addNode() { return numNodes++; }

    int addR(int a, int b, double r) { res.push_back({a, b, r}); dirty = true; return (int)res.size() - 1; }
    void setR(int idx, double r) {
        r = std::max(r, 1e-3);
        if (res[idx].v != r) { res[idx].v = r; dirty = true; }
    }
    int addC(int a, int b, double c) { caps.push_back({a, b, c, 0, 0, 0}); dirty = true; return (int)caps.size() - 1; }
    void setC(int idx, double c) { if (caps[idx].c != c) { caps[idx].c = c; dirty = true; } }
    // ideal switch as resistor
    int addSwitch(int a, int b, bool closed) { return addR(a, b, closed ? kOn : kOff); }
    void setSwitch(int idx, bool closed) { setR(idx, closed ? kOn : kOff); }

    // ideal op-amp: forces v(plus) == v(minus), output node is driven
    void addOpamp(int plus, int minus, int out) { opamps.push_back({plus, minus, out}); dirty = true; }

    void setSource(int node, double rs) { srcNode = node; srcG = 1.0 / rs; dirty = true; }
    void setOutputs(int o0, int o1 = -2) { outs[0] = o0; nOut = 1; if (o1 >= 0) { outs[1] = o1; nOut = 2; } }

    void prepare(double sampleRate) {
        T = 1.0 / sampleRate;
        n = numNodes + (int)opamps.size();
        A.assign(n * n, 0.0); Ainv.assign(n * n, 0.0); x.assign(n, 0.0); bvec.assign(n, 0.0);
        dirty = true;
        rebuild();
        reset();
    }
    void reset() { for (auto& c : caps) { c.v = 0; c.i = 0; } std::fill(x.begin(), x.end(), 0.0); }

    void rebuild() {
        if (!dirty) return;
        dirty = false;
        std::fill(A.begin(), A.end(), 0.0);
        auto stamp = [&](int a, int b, double g) {
            if (a >= 0) A[a * n + a] += g;
            if (b >= 0) A[b * n + b] += g;
            if (a >= 0 && b >= 0) { A[a * n + b] -= g; A[b * n + a] -= g; }
        };
        for (auto& r : res) stamp(r.a, r.b, 1.0 / r.v);
        for (auto& c : caps) { c.g = 2.0 * c.c / T; stamp(c.a, c.b, c.g); }
        if (srcNode >= 0) A[srcNode * n + srcNode] += srcG;
        for (size_t k = 0; k < opamps.size(); ++k) {
            const int r = numNodes + (int)k; auto& o = opamps[k];
            A[o.out * n + r] -= 1.0;
            if (o.p >= 0) A[r * n + o.p] += 1.0;
            if (o.m >= 0) A[r * n + o.m] -= 1.0;
        }
        for (int i = 0; i < numNodes; ++i) A[i * n + i] += 1e-12; // keep floating nodes regular
        invert();
    }

    // Step 1: open-circuit solve. Returns Thevenin voltage of output k via voc(k), impedance via z(k,l)
    void solveOC(double vin) {
        std::fill(bvec.begin(), bvec.end(), 0.0);
        if (srcNode >= 0) bvec[srcNode] += vin * srcG;
        for (auto& c : caps) {
            const double J = c.g * c.v + c.i;
            c.J = J;
            if (c.a >= 0) bvec[c.a] += J;
            if (c.b >= 0) bvec[c.b] -= J;
        }
        for (int r = 0; r < n; ++r) {
            const double* row = &Ainv[r * n];
            double s = 0.0;
            for (int k = 0; k < n; ++k) s += row[k] * bvec[k];
            x[r] = s;
        }
    }
    double voc(int k) const { return x[outs[k]]; }
    double z(int k, int l) const { return Ainv[outs[k] * n + outs[l]]; }

    // Step 2: commit currents drawn OUT of output nodes (e.g. grid current), update caps.
    void commit(double i0 = 0.0, double i1 = 0.0) {
        if (i0 != 0.0 || i1 != 0.0) {
            for (int r = 0; r < n; ++r) {
                double d = Ainv[r * n + outs[0]] * i0;
                if (nOut > 1) d += Ainv[r * n + outs[1]] * i1;
                x[r] -= d;
            }
        }
        for (auto& c : caps) {
            const double va = c.a >= 0 ? x[c.a] : 0.0, vb = c.b >= 0 ? x[c.b] : 0.0;
            c.v = va - vb;
            c.i = c.g * c.v - c.J;
        }
    }
    double node(int i) const { return x[i]; }
    // Convenience for purely linear use
    double process(double vin) { rebuild(); solveOC(vin); double y = voc(0); commit(); return y; }

private:
    static constexpr double kOn = 1.0, kOff = 1e10;
    struct R { int a, b; double v; };
    struct C { int a, b; double c, g, v, i; double J = 0; };
    std::vector<R> res;
    std::vector<C> caps;
    struct Op { int p, m, out; };
    std::vector<Op> opamps;
    int numNodes = 0, n = 0, srcNode = -1, nOut = 1;
    int outs[kMaxOut] = {0, 0};
    double srcG = 1.0, T = 1.0 / 48000.0;
    bool dirty = true;
    std::vector<double> A, Ainv, x, bvec;

    void invert() {
        std::vector<double> M(A);
        std::fill(Ainv.begin(), Ainv.end(), 0.0);
        for (int i = 0; i < n; ++i) Ainv[i * n + i] = 1.0;
        for (int col = 0; col < n; ++col) {
            int piv = col; double best = std::fabs(M[col * n + col]);
            for (int r = col + 1; r < n; ++r) if (std::fabs(M[r * n + col]) > best) { best = std::fabs(M[r * n + col]); piv = r; }
            if (piv != col) for (int k = 0; k < n; ++k) { std::swap(M[col * n + k], M[piv * n + k]); std::swap(Ainv[col * n + k], Ainv[piv * n + k]); }
            const double d = 1.0 / M[col * n + col];
            for (int k = 0; k < n; ++k) { M[col * n + k] *= d; Ainv[col * n + k] *= d; }
            for (int r = 0; r < n; ++r) {
                if (r == col) continue;
                const double f = M[r * n + col];
                if (f == 0.0) continue;
                for (int k = 0; k < n; ++k) { M[r * n + k] -= f * M[col * n + k]; Ainv[r * n + k] -= f * Ainv[col * n + k]; }
            }
        }
    }
};

} // namespace amp
