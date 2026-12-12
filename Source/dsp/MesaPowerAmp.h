// Mesa/Boogie 2:Ninety "Simul-Class" power amp, channel A.
// V1a input stage -> Level -> long-tail pair PI with global NFB through the
// presence network -> 4x 6L6 (outer pair hotter, 2k7 screens; inner pair
// colder, 470R screens) -> output transformer, with supply sag.
#pragma once
#include "TriodeStage.h"
#include "Filters.h"

namespace amp {

class MesaPowerAmp {
public:
    // ---- user parameters ----
    bool lineInput = true;     // INPUT LEVEL switch: LINE (padded) / INST
    double level = 0.6;        // LEVEL pot 0..1
    double presence = 0.5;     // PRESENCE pot 0..1
    bool deep = false;         // RV1/RV2 switch (feedback network mode)
    double sag = 1.0;          // supply impedance multiplier

    // ---- fixed circuit values ----
    static constexpr double Bpre = 426.0;
    static constexpr double Raa = 1900.0;      // plate-to-plate load
    static constexpr double tapInner = 0.9;    // inner tubes on primary taps (estimate)
    static constexpr double nTurns8 = 15.41;   // sqrt(Raa/8)

    void prepare(double fs) {
        sr = fs; T = 1.0 / fs;
        buildNetworks();
        v1.B = Bpre; v1.Ra = 120e3; v1.Rk = 1e3; v1.Ck = 15e-6;
        v1.prepare(fs);
        inNet.prepare(fs); levelNet.prepare(fs); nfbNet.prepare(fs); drvA.prepare(fs); drvB.prepare(fs);
        levelNet.setSource(lvSrc, v1.plateOutputResistance());
        initPI();
        initPower();
        otHP.highpass1(18.0, fs);
        otLP.lowpass(19000.0, 0.6, fs);
        updateParams(true);
        spkPrev = 0;
    }

    void updateParams(bool force = false) {
        inNet.setSwitch(swLine, lineInput);
        levelNet.setR(rLevel, 10.0 + 250e3 * taperA(level));
        // PRESENCE is a 250k variable resistor in series with the feedback path.
        // 3k minimum keeps the (one-sample-delayed) model loop stable at full feedback.
        nfbNet.setR(rPres, 3e3 + 247e3 * taperA(presence));
        nfbNet.setSwitch(swRV1, !deep);
        nfbNet.setSwitch(swRV2, !deep);
        const double rs = 45.0 * sag;
        if (force || rs != Rsup) { Rsup = rs; V0 = Bidle + Rsup * Iidle; }
        inNet.rebuild(); levelNet.rebuild(); nfbNet.rebuild();
    }

    static double taperA(double x) { x = std::clamp(x, 0.0, 1.0); return (std::pow(30.0, x) - 1.0) / 29.0; }

    // input: preamp output in volts (AC). returns speaker voltage at 8 ohm tap
    double process(double vin) {
        // input stage
        inNet.solveOC(vin);
        const double a1 = v1.process(inNet);

        // feedback network sees last speaker voltage
        nfbNet.solveOC(fbSign * spkPrev);
        levelNet.solveOC(a1);
        const double vgbAC = levelNet.voc(0);
        levelNet.commit();

        // ---- long-tail pair: unknowns I (tail), Vpa, Vpb ----
        const double toc = nfbNet.voc(0), Z = std::max(nfbNet.z(0, 0), 1.0);
        const double Rt = RkPI + Rtail;
        for (int it = 0; it < 8; ++it) {
            const double Tn = Tdc + toc + Z * (piI - Idc);
            const double vk = Tn + Rt * piI;
            const double vga = Gdc + (Tn - Tdc), vgb = Gdc + vgbAC;
            auto ea = TriodeTable::ecc83().eval(piVpa - vk, vga - vk);
            auto eb = TriodeTable::ecc83().eval(piVpb - vk, vgb - vk);
            const double dIa = -ea.dVpk * (Z + Rt) - ea.dVgk * Rt;
            const double dIb = -(eb.dVpk + eb.dVgk) * (Z + Rt);
            double F[3] = {ea.ip + eb.ip - piI, (Bpre - piVpa) / RaA - ea.ip, (Bpre - piVpb) / RaB - eb.ip};
            double J[3][3] = {{dIa + dIb - 1.0, ea.dVpk, eb.dVpk},
                              {-dIa, -1.0 / RaA - ea.dVpk, 0.0},
                              {-dIb, 0.0, -1.0 / RaB - eb.dVpk}};
            double dx[3];
            if (!solve3(J, F, dx)) break;
            piI += std::clamp(dx[0], -1e-3, 1e-3);
            piVpa += std::clamp(dx[1], -50.0, 50.0);
            piVpb += std::clamp(dx[2], -50.0, 50.0);
            if (std::fabs(dx[0]) * 1e4 + std::fabs(dx[1]) + std::fabs(dx[2]) < 2e-5) break;
        }
        nfbNet.commit(-(piI - Idc));

        // ---- drive networks to the 6L6 grids ----
        drvA.solveOC(piVpb - VpbDC); // V3b plate -> tubes on primary half A
        drvB.solveOC(piVpa - VpaDC);
        solveGrids(drvA, gA);
        solveGrids(drvB, gB);

        // ---- output stage ----
        const double vo1 = OdcV + gA[0], vi1 = IdcV + gA[1];
        const double vo2 = OdcV + gB[0], vi2 = IdcV + gB[1];
        updateScreen(vo1, scr[0], 2700.0); updateScreen(vi1, scr[1], 470.0);
        updateScreen(vo2, scr[2], 2700.0); updateScreen(vi2, scr[3], 470.0);
        const double Rh = Raa / 4.0, t = tapInner;
        double v = vHalf;
        PentodeEval o1{}, i1{}, o2{}, i2{};
        for (int it = 0; it < 8; ++it) {
            o1 = PentodeTable::l6().eval(vo1, scr[0], B - v);
            i1 = PentodeTable::l6().eval(vi1, scr[1], B - t * v);
            o2 = PentodeTable::l6().eval(vo2, scr[2], B + v);
            i2 = PentodeTable::l6().eval(vi2, scr[3], B + t * v);
            const double Ieff = o1.ip - o2.ip + t * (i1.ip - i2.ip);
            const double f = v - Rh * Ieff;
            const double fp = 1.0 + Rh * (o1.dVp + o2.dVp + t * t * (i1.dVp + i2.dVp));
            const double d = -f / fp;
            v += std::clamp(d, -100.0, 100.0);
            if (std::fabs(d) < 1e-4) break;
        }
        vHalf = v;
        const double Itot = o1.ip + i1.ip + o2.ip + i2.ip + o1.ig2 + i1.ig2 + o2.ig2 + i2.ig2;
        B += T / Csup * ((V0 - B) / Rsup - Itot);
        B = std::clamp(B, 50.0, V0);

        double spk = 2.0 * v / nTurns8;
        spk = otHP.process(spk);
        if (!std::isfinite(spk)) { reset(); return 0.0; }
        spkPrev = spk;              // NFB tap (wideband)
        return otLP.process(spk);   // OT HF roll-off applied outside the loop
    }

    void reset() { prepare(sr); }
    double fbSign = 1.0; // set during prepare so feedback is negative

private:
    double sr = 48000, T = 1.0 / 48000;
    TriodeStage v1;
    TriodeParams tp = TriodeParams::ecc83();
    PentodeParams pp;
    LinearCircuit inNet, levelNet, nfbNet, drvA, drvB;
    int swLine = 0, rLevel = 0, rPres = 0, swRV1 = 0, swRV2 = 0, lvSrc = 0;

    // PI
    static constexpr double RaA = 100e3, RaB = 82e3, RkPI = 456.0, Rtail = 22e3, RtDC = 4.8e3;
    double piI = 0, piVpa = 0, piVpb = 0, Idc = 0, Tdc = 0, Gdc = 0, VpaDC = 0, VpbDC = 0;

    // power stage
    double gA[2] = {0, 0}, gB[2] = {0, 0};
    double scr[4] = {450, 450, 450, 450};
    double OdcV = 0, IdcV = 0, vHalf = 0;
    double B = 455, Bidle = 455, V0 = 460, Rsup = 45, Csup = 120e-6, Iidle = 0.1;
    double spkPrev = 0;
    Biquad otHP, otLP;

    void buildNetworks() {
        inNet = LinearCircuit(); levelNet = LinearCircuit(); nfbNet = LinearCircuit(); drvA = LinearCircuit(); drvB = LinearCircuit();
        const int G = LinearCircuit::GND;
        { // input jack -> R342 4k7 -> grid; R332 1k5 + R262 47k to ground; LINE shorts R262
            auto& c = inNet; int a = c.addNode(), g = c.addNode(), n = c.addNode();
            c.setSource(a, 600.0);
            c.addR(a, g, 4.7e3); c.addR(g, n, 1.5e3); c.addR(n, G, 47e3);
            swLine = c.addSwitch(n, G, true);
            c.addC(g, G, 105e-12); // Miller
            c.setOutputs(g);
        }
        { // V1a plate -> C13 47n -> R241 22k -> LEVEL (var R to gnd) -> C16 .1 -> PI grid (R312 150k)
            auto& c = levelNet; int a = c.addNode(), b = c.addNode(), L = c.addNode(), g = c.addNode();
            lvSrc = a; c.setSource(a, 40e3);
            c.addC(a, b, 47e-9); c.addR(b, L, 22e3);
            rLevel = c.addR(L, G, 150e3);
            c.addC(L, g, 0.1e-6); c.addR(g, G, 150e3);
            c.addC(g, G, 55e-12);
            c.setOutputs(g);
        }
        { // NFB: speaker -> C6 .1 -> [C4 3n || RV1*3k3] -> PRESENCE -> [R333 15k || C8 5n || RV2*56k] -> T
          // T -> R326 1k5 -> (R274 3k3 || C12 47n) -> gnd
            auto& c = nfbNet; int s = c.addNode(), a = c.addNode(), b = c.addNode(), bb = c.addNode(), cc = c.addNode(), Tn = c.addNode(), d = c.addNode();
            c.setSource(s, 0.5);
            c.addC(s, a, 0.1e-6);
            c.addC(a, b, 3e-9);
            swRV1 = c.addSwitch(a, bb, true); c.addR(bb, b, 3.3e3);
            rPres = c.addR(b, cc, 100e3);
            c.addR(cc, Tn, 15e3); c.addC(cc, Tn, 5e-9);
            int e = c.addNode();
            swRV2 = c.addSwitch(cc, e, true); c.addR(e, Tn, 56e3);
            c.addR(Tn, d, 1.5e3); c.addR(d, G, 3.3e3); c.addC(d, G, 47e-9);
            c.setOutputs(Tn);
        }
        for (auto* cp : {&drvA, &drvB}) { // PI plate -> C22 .1 -> N; R225 220k bias; R228 220k -> outer grid (R294 2M2); R230 1k5 -> inner grid
            auto& c = *cp; int s = c.addNode(), N = c.addNode(), o = c.addNode(), i = c.addNode();
            c.setSource(s, 38e3);
            c.addC(s, G, 500e-12); // C2 250p plate-to-plate, as seen single-ended
            c.addC(s, N, 0.1e-6);
            c.addR(N, G, 220e3);
            c.addR(N, o, 220e3); c.addR(o, G, 2.2e6);
            c.addR(N, i, 1.5e3);
            c.addC(o, G, 15e-12); c.addC(i, G, 15e-12);
            c.setOutputs(o, i);
        }
    }

    void initPI() {
        // DC solve, NFB node impedance = RtDC
        double I = 1.8e-3, vpa = 300, vpb = 300;
        for (int it = 0; it < 200; ++it) {
            const double Tn = RtDC * I, vk = Tn + (RkPI + Rtail) * I, g = Tn + Rtail * I;
            auto ea = triode(tp, vpa - vk, g - vk), eb = triode(tp, vpb - vk, g - vk);
            const double Rs = RtDC + RkPI + Rtail;
            const double dIa = -ea.dVpk * Rs - ea.dVgk * RkPI, dIb = -eb.dVpk * Rs - eb.dVgk * RkPI;
            double F[3] = {ea.ip + eb.ip - I, (Bpre - vpa) / RaA - ea.ip, (Bpre - vpb) / RaB - eb.ip};
            double J[3][3] = {{dIa + dIb - 1, ea.dVpk, eb.dVpk}, {-dIa, -1 / RaA - ea.dVpk, 0}, {-dIb, 0, -1 / RaB - eb.dVpk}};
            double dx[3]; if (!solve3(J, F, dx)) break;
            I += std::clamp(dx[0], -1e-4, 1e-4); vpa += std::clamp(dx[1], -20.0, 20.0); vpb += std::clamp(dx[2], -20.0, 20.0);
            if (std::fabs(dx[0]) * 1e4 + std::fabs(dx[1]) + std::fabs(dx[2]) < 1e-10) break;
        }
        Idc = piI = I; Tdc = RtDC * I; Gdc = Tdc + Rtail * I;
        VpaDC = piVpa = vpa; VpbDC = piVpb = vpb;
    }

    void updateScreen(double vg1, double& vg2, double Rs) {
        // contraction (Rs * dIg2/dVg2 < 0.5), warm-started from the previous sample
        for (int it = 0; it < 3; ++it) {
            const double nv = B - Rs * PentodeTable::l6().screenCurrent(vg1, vg2);
            const double d = nv - vg2; vg2 = nv;
            if (std::fabs(d) < 2e-3) break;
        }
    }

    void solveGrids(LinearCircuit& net, double g[2]) {
        const double v0 = net.voc(0), v1o = net.voc(1);
        const double z00 = net.z(0, 0), z01 = net.z(0, 1), z10 = net.z(1, 0), z11 = net.z(1, 1);
        double a = g[0], b = g[1], ia = 0, ib = 0;
        for (int it = 0; it < 10; ++it) {
            double da, db;
            ia = gridCurrent(pp.kgc, OdcV + a, da);
            ib = gridCurrent(pp.kgc, IdcV + b, db);
            const double F0 = a - v0 + z00 * ia + z01 * ib;
            const double F1 = b - v1o + z10 * ia + z11 * ib;
            const double J00 = 1 + z00 * da, J01 = z01 * db, J10 = z10 * da, J11 = 1 + z11 * db;
            const double det = J00 * J11 - J01 * J10;
            const double d0 = (-F0 * J11 + F1 * J01) / det, d1 = (-F1 * J00 + F0 * J10) / det;
            a += std::clamp(d0, -50.0, 50.0); b += std::clamp(d1, -50.0, 50.0);
            if (std::fabs(d0) + std::fabs(d1) < 1e-5) break;
        }
        double d;
        ia = gridCurrent(pp.kgc, OdcV + a, d);
        ib = gridCurrent(pp.kgc, IdcV + b, d);
        g[0] = a; g[1] = b;
        net.commit(ia, ib);
    }

    void initPower() {
        // bias: -59V through R225 220k, DC path R228 220k + R294 2M2 to ground
        const double vb = -59.0, rB = 220e3, rO = 220e3 + 2.2e6;
        const double N = vb * rO / (rB + rO);
        IdcV = N; OdcV = N * 2.2e6 / rO;
        gA[0] = gA[1] = gB[0] = gB[1] = 0;
        B = Bidle; vHalf = 0;
        for (auto& s : scr) s = B;
        for (int k = 0; k < 30; ++k) {
            updateScreen(OdcV, scr[0], 2700.0); updateScreen(IdcV, scr[1], 470.0);
            scr[2] = scr[0]; scr[3] = scr[1];
        }
        auto o = pentode(pp, OdcV, scr[0], B), i = pentode(pp, IdcV, scr[1], B);
        Iidle = 2 * (o.ip + i.ip + o.ig2 + i.ig2);
        V0 = Bidle + Rsup * Iidle;
        otHP.reset(); otLP.reset();
    }
public:
    double idleCurrentOuter() const { return pentode(pp, OdcV, scr[0], Bidle).ip; }
    double idleCurrentInner() const { return pentode(pp, IdcV, scr[1], Bidle).ip; }
    double supply() const { return B; }
};

} // namespace amp
