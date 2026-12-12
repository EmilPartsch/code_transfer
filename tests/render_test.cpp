// Offline checks for the DSP (no JUCE): operating points, stability, gain, frequency response, CPU.
#include "../Source/dsp/AmpModel.h"
#include <cstdio>
#include <chrono>
#include <vector>

using namespace amp;

static double toneGain(AmpModel& m, double f, double fs, double ampl, double secs = 0.25) {
    m.prepare(fs); m.update();
    const int n = (int)(fs * secs);
    double s2 = 0; int cnt = 0;
    for (int i = 0; i < n; ++i) {
        double y = m.process(ampl * std::sin(2 * kPi * f * i / fs));
        if (i > n / 2) { s2 += y * y; cnt++; }
    }
    return std::sqrt(2 * s2 / cnt);
}

int main(int argc, char** argv) {
    const double fs = 96000.0;
    AmpModel m;
    m.prepare(fs);
    printf("6L6 idle: outer %.1f mA, inner %.1f mA, B+ %.1f V, fbSign %.0f\n",
           m.power.idleCurrentOuter() * 1e3, m.power.idleCurrentInner() * 1e3, m.power.supply(), m.power.fbSign);

    // CPU
    {
        m.pre.distortionOn = true; m.odOn = true; m.update();
        const int n = (int)fs * 5;
        auto t0 = std::chrono::steady_clock::now();
        double acc = 0;
        for (int i = 0; i < n; ++i) acc += m.process(0.3 * std::sin(2 * kPi * 110.0 * i / fs));
        auto t1 = std::chrono::steady_clock::now();
        double sec = std::chrono::duration<double>(t1 - t0).count();
        printf("CPU: %.1f%% of one core at %.0f Hz (%.3f s for 5 s audio) acc=%g\n", 100 * sec / 5.0, fs, sec, acc);
    }

    // Level/drive check across channels
    for (int ch = 0; ch < 2; ++ch) {
        m.pre.distortionOn = ch == 1; m.odOn = false;
        printf("%s channel output peak vs input amplitude (110 Hz):\n", ch ? "Distortion" : "Clean");
        for (double a : {0.01, 0.05, 0.2, 0.5, 1.0}) printf("  in %.2f -> out %.4f\n", a, toneGain(m, 110, fs, a));
    }

    // frequency responses at small signal, clean channel, power amp off and on
    m.pre.distortionOn = false;
    for (int pw = 0; pw < 2; ++pw) {
        m.powerOn = pw; printf("Clean small-signal response, power amp %s:\n", pw ? "ON" : "OFF");
        double ref = toneGain(m, 1000, fs, 0.005);
        for (double f : {50., 100., 200., 400., 800., 1600., 3200., 6400., 12800.})
            printf("  %6.0f Hz: %+6.1f dB\n", f, 20 * std::log10(toneGain(m, f, fs, 0.005) / ref));
    }
    m.powerOn = true;
    // presence / deep
    for (double p : {0.0, 0.5, 1.0}) for (int d = 0; d < 2; ++d) {
        m.power.presence = p; m.power.deep = d; m.pre.distortionOn = false;
        double r1 = toneGain(m, 1000, fs, 0.005);
        printf("presence %.1f deep %d: 80Hz %+5.1f  4k %+5.1f  8k %+5.1f dB rel 1k, 1k abs %.4f\n", p, d,
               20 * std::log10(toneGain(m, 80, fs, 0.005) / r1), 20 * std::log10(toneGain(m, 4000, fs, 0.005) / r1),
               20 * std::log10(toneGain(m, 8000, fs, 0.005) / r1), r1);
    }
    m.power.presence = 0.5; m.power.deep = false;
    // tone stack checks via clean channel
    struct S { const char* name; double t, b, mid; int ms; bool tp, bp; };
    for (S s : {S{"flat", .5, .5, .5, 1, 0, 0}, S{"treble 1", 1, .5, .5, 1, 0, 0}, S{"treble 0", 0, .5, .5, 1, 0, 0},
                S{"bass 1", .5, 1, .5, 1, 0, 0}, S{"mid 0", .5, .5, 0, 1, 0, 0}, S{"midshift 5", .5, .5, .5, 5, 0, 0},
                S{"midshift 0", .5, .5, .5, 0, 0, 0}, S{"treble pull", .5, .5, .5, 1, 1, 0}, S{"bass pull", .5, .5, .5, 1, 0, 1}}) {
        m.pre.treble = s.t; m.pre.bass = s.b; m.pre.middle = s.mid; m.pre.midShift = s.ms; m.pre.treblePull = s.tp; m.pre.bassPull = s.bp;
        m.powerOn = false;
        printf("%-12s", s.name);
        for (double f : {80., 250., 500., 1000., 2000., 4000.}) printf(" %6.1f", 20 * std::log10(toneGain(m, f, fs, 0.003)));
        printf("\n");
    }
    // write a test render
    if (argc > 1) {
        m.pre.treble = .6; m.pre.bass = .5; m.pre.middle = .5; m.pre.midShift = 1; m.pre.treblePull = 0; m.pre.bassPull = 0;
        m.powerOn = true; m.pre.distortionOn = true; m.odOn = true; m.prepare(fs); m.update();
        FILE* f = fopen(argv[1], "wb");
        for (int i = 0; i < (int)fs * 3; ++i) {
            double t = i / fs, env = std::exp(-2.0 * std::fmod(t, 1.0));
            double x = 0.4 * env * (std::sin(2 * kPi * 82.4 * t) + 0.5 * std::sin(2 * kPi * 123.5 * t) + 0.3 * std::sin(2 * kPi * 164.8 * t));
            float y = (float)m.process(x);
            fwrite(&y, 4, 1, f);
        }
        fclose(f);
    }
    return 0;
}
