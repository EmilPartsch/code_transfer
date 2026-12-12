// Lee Jackson / Perfect Connection GP-1000 (88er model), drawn by SJAS rev 3.0.
#pragma once
#include "TriodeStage.h"
#include "Filters.h"

namespace amp {

class PreampGP1k {
public:
    // ---- user parameters ----
    double volume = 0.6, treble = 0.6, bass = 0.5, middle = 0.5;
    double distortion = 0.7, distLevel = 0.35, master = 0.5;
    int midShift = 1;           // 0 = off, 1..5 = C10..C14
    bool treblePull = false, bassPull = false;
    bool distortionOn = true;   // relay / Distortion Pull
    bool cathodeUpdate = true;  // V1A cathode: true = 825R / 0.68uF (factory update), false = 1k5 / 22uF

    void prepare(double fs) {
        build();
        for (auto* s : {&v1a, &v1b, &v2a, &v2b}) s->B = 365.0;
        v1a.Ra = 220e3; v1a.setCathode(cathodeUpdate ? 825.0 : 1500.0, cathodeUpdate ? 0.68e-6 : 22e-6);
        v1b.Ra = 100e3; v1b.setCathode(1500.0, 680e-9);
        v2a.Ra = 95e3;  v2a.setCathode(5600.0, 22e-9);
        v2b.Ra = 110e3; v2b.setCathode(10e3, 0.0); v2b.Rtap = 100e3;
        for (auto* s : {&v1a, &v1b, &v2a, &v2b}) s->prepare(fs);
        appliedCathode = cathodeUpdate;
        toneNet.setSource(tnSrc, v1a.plateOutputResistance());
        distNet.setSource(dnSrc, v1b.plateOutputResistance());
        mClean.setSource(mcSrc, v1b.plateOutputResistance());
        v2bNet.setSource(vbSrc, v2a.plateOutputResistance());
        mDist.setSource(mdSrc, 92e3);
        for (auto* n : {&inNet, &toneNet, &distNet, &v2bNet, &mClean, &mDist}) n->prepare(fs);
        // R205 47k5 || C202 1n on V2A plate: treble shelf (plate load 95k -> 47k5 at HF)
        const double fp = 1.0 / (2 * kPi * 47.5e3 * 1e-9);
        v2aShelf.shelf1(fp / 0.72, fp, fs);
        xfadeStep = 1.0 / (0.02 * fs);
        xfade = distortionOn ? 1.0 : 0.0;
        update();
    }

    void update() {
        if (appliedCathode != cathodeUpdate) {
            appliedCathode = cathodeUpdate;
            v1a.setCathode(cathodeUpdate ? 825.0 : 1500.0, cathodeUpdate ? 0.68e-6 : 22e-6);
            v1a.initDC();
        }
        static const double shiftC[6] = {1e-15, 220e-12, 1e-9, 2.2e-9, 3.3e-9, 4.7e-9};
        toneNet.setC(cMid, shiftC[std::clamp(midShift, 0, 5)]);
        const double t = taperA(treble);
        toneNet.setR(rTrebTop, 10.0 + 250e3 * (1.0 - t));
        toneNet.setR(rTrebBot, 10.0 + 250e3 * t);
        toneNet.setR(rBass, 10.0 + 250e3 * taperA(bass));
        toneNet.setR(rMid, 10.0 + 10e3 * middle);
        toneNet.setSwitch(swNormal, !treblePull);
        toneNet.setSwitch(swPullA, treblePull);
        toneNet.setSwitch(swPullB, treblePull);
        toneNet.setSwitch(swBass, bassPull);
        const double v = taperA(volume);
        toneNet.setR(rVolTop, 10.0 + 1e6 * (1.0 - v));
        toneNet.setR(rVolBot, 10.0 + 1e6 * v);
        distNet.setR(rDist, 10.0 + 1e6 * taperA(1.0 - distortion));
        mDist.setR(rP100Top, 10.0 + 1e6 * (1.0 - distLevel));
        mDist.setR(rP100Bot, 10.0 + 1e6 * distLevel);
        const double m = taperA(master);
        for (auto* n : {&mClean, &mDist}) { n->setR(n == &mClean ? rMcTop : rMdTop, 10.0 + 1e6 * (1.0 - m)); n->setR(n == &mClean ? rMcBot : rMdBot, 10.0 + 1e6 * m); }
        for (auto* n : {&inNet, &toneNet, &distNet, &v2bNet, &mClean, &mDist}) n->rebuild();
    }

    double process(double x) {
        inNet.solveOC(x);
        const double a = v1a.process(inNet);
        toneNet.solveOC(a);
        const double b = v1b.process(toneNet);

        // distortion channel (always running so switching is seamless)
        distNet.solveOC(b);
        const double c = v2aShelf.process(v2a.process(distNet));
        v2bNet.solveOC(c);
        const double d = v2b.process(v2bNet);
        const double dist = mDist.process(d);
        const double clean = mClean.process(b);

        const double target = distortionOn ? 1.0 : 0.0;
        if (xfade < target) xfade = std::min(target, xfade + xfadeStep);
        else if (xfade > target) xfade = std::max(target, xfade - xfadeStep);
        // V3A cathode follower output (unity-ish buffer)
        return 0.98 * (clean + xfade * (dist - clean));
    }

    static double taperA(double x) { x = std::clamp(x, 0.0, 1.0); return (std::pow(30.0, x) - 1.0) / 29.0; }

private:
    TriodeStage v1a, v1b, v2a, v2b;
    LinearCircuit inNet, toneNet, distNet, v2bNet, mClean, mDist;
    Biquad v2aShelf;
    bool appliedCathode = true;
    double xfade = 1.0, xfadeStep = 0.001;
    int tnSrc = 0, dnSrc = 0, mcSrc = 0, vbSrc = 0, mdSrc = 0;
    int cMid = 0, rTrebTop = 0, rTrebBot = 0, rBass = 0, rMid = 0, swNormal = 0, swPullA = 0, swPullB = 0, swBass = 0;
    int rVolTop = 0, rVolBot = 0, rDist = 0, rP100Top = 0, rP100Bot = 0, rMcTop = 0, rMcBot = 0, rMdTop = 0, rMdBot = 0;

    void build() {
        const int G = LinearCircuit::GND;
        inNet = LinearCircuit(); toneNet = LinearCircuit(); distNet = LinearCircuit();
        v2bNet = LinearCircuit(); mClean = LinearCircuit(); mDist = LinearCircuit();
        { // J1 -> R100 1M to gnd, R101 68k1 grid stopper -> V1A grid (Miller C)
            auto& c = inNet; int a = c.addNode(), g = c.addNode();
            c.setSource(a, 1e3);
            c.addR(a, G, 1e6); c.addR(a, g, 68.1e3); c.addC(g, G, 105e-12);
            c.setOutputs(g);
        }
        { // tone stack + treble/bass pulls + volume
            auto& c = toneNet;
            int P = c.addNode(), S = c.addNode(), TT = c.addNode(), Bn = c.addNode(), M = c.addNode();
            int W = c.addNode(), V = c.addNode(), O = c.addNode(), X = c.addNode(), Y = c.addNode(), Z = c.addNode(), Q = c.addNode();
            tnSrc = P;
            c.setSource(P, 48e3);
            c.addR(P, S, 100e3);                 // R20
            c.addC(P, TT, 220e-12);              // C17
            cMid = c.addC(P, TT, 220e-12);       // C10..C14 via SW4 (Mid-Shift)
            rTrebTop = c.addR(TT, W, 125e3);     // P3 treble 250k
            rTrebBot = c.addR(W, Bn, 125e3);
            c.addC(S, Bn, 200e-9);               // C18
            rBass = c.addR(Bn, M, 125e3);        // P4 bass 250k (rheostat)
            c.addC(S, M, 100e-9);                // C19
            rMid = c.addR(M, G, 5e3);            // P5 middle 10k (rheostat)
            c.addC(S, Q, 22e-9);                 // C20 ...
            swBass = c.addSwitch(Q, G, false);   // ... to ground with Bass Pull (SW3)
            swNormal = c.addSwitch(W, V, true);  // SW2 normal: treble wiper -> volume
            c.addR(P, Y, 150e3);                 // R19
            c.addC(Y, X, 150e-12);               // C16
            swPullA = c.addSwitch(W, X, false);  // SW2 pulled: wiper -> top node
            c.addR(X, Z, 680e3);                 // R18
            c.addC(X, Z, 470e-12);               // C15
            swPullB = c.addSwitch(Z, V, false);  //   -> volume
            rVolTop = c.addR(V, O, 5e5);         // P1 volume 1M
            rVolBot = c.addR(O, G, 5e5);
            c.addC(O, G, 90e-12);                // V1B Miller
            c.setOutputs(O);
        }
        { // V1B plate (C200 470p) -> C9 2n2 -> P2 distortion -> R17 221k / R207 68k1 -> V2A
            auto& c = distNet; int a = c.addNode(), b = c.addNode(), n = c.addNode(), g = c.addNode();
            dnSrc = a; c.setSource(a, 38e3);
            c.addC(a, G, 470e-12);
            c.addC(a, b, 2.2e-9);
            rDist = c.addR(b, n, 100e3);
            c.addR(n, G, 221e3);
            c.addR(n, g, 68.1e3); c.addC(g, G, 105e-12);
            c.setOutputs(g);
        }
        { // V2A plate -> C201 22n -> R203 221k / R202 221k -> V2B
            auto& c = v2bNet; int a = c.addNode(), b = c.addNode(), g = c.addNode();
            vbSrc = a; c.setSource(a, 37e3);
            c.addC(a, b, 22e-9); c.addR(b, g, 221e3); c.addR(g, G, 221e3); c.addC(g, G, 20e-12);
            c.setOutputs(g);
        }
        { // clean: V1B -> C9 -> MASTER P6 1M -> C5 22n -> V3A (bootstrapped 1M grid leak)
            auto& c = mClean; int a = c.addNode(), m = c.addNode(), w = c.addNode(), g = c.addNode();
            mcSrc = a; c.setSource(a, 38e3);
            c.addC(a, G, 470e-12); c.addC(a, m, 2.2e-9);
            rMcTop = c.addR(m, w, 5e5); rMcBot = c.addR(w, G, 5e5);
            c.addC(w, g, 22e-9); c.addR(g, G, 10e6);
            c.setOutputs(g);
        }
        { // dist: V2B tap -> C4 22n -> P100 1M (wiper) -> MASTER P6 -> C5 -> V3A
            auto& c = mDist; int a = c.addNode(), p = c.addNode(), m = c.addNode(), w = c.addNode(), g = c.addNode();
            mdSrc = a; c.setSource(a, 92e3);
            c.addC(a, p, 22e-9);
            rP100Top = c.addR(p, m, 5e5); rP100Bot = c.addR(m, G, 5e5);
            rMdTop = c.addR(m, w, 5e5); rMdBot = c.addR(w, G, 5e5);
            c.addC(w, g, 22e-9); c.addR(g, G, 10e6);
            c.setOutputs(g);
        }
    }
};

} // namespace amp
