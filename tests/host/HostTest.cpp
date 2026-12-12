// Headless test host: drives the real plugin processor through randomised settings.
#include "../../Source/PluginProcessor.h"
#include <chrono>
#include <cstdio>

static bool checkBuffer(const juce::AudioBuffer<float>& b, float& peak) {
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const float v = b.getSample(c, i);
            if (!std::isfinite(v)) return false;
            peak = std::max(peak, std::abs(v));
        }
    return true;
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    juce::Random rng(42);
    int failures = 0;
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (int bs : {32, 128, 512, 1024}) {
            auto proc = std::make_unique<GP1kNinetyProcessor>();
            proc->setPlayConfigDetails(2, 2, sr, bs);
            proc->prepareToPlay(sr, bs);
            juce::AudioBuffer<float> buf(2, bs);
            juce::MidiBuffer midi;
            float peak = 0; bool ok = true;
            double phase = 0;
            const int blocks = (int)(sr * 3 / bs);
            auto t0 = std::chrono::steady_clock::now();
            for (int k = 0; k < blocks; ++k) {
                if (k % 20 == 0) // randomise every parameter
                    for (auto* p : proc->getParameters()) p->setValueNotifyingHost(rng.nextFloat());
                if (k % 20 == 0) proc->getParameters()[proc->getParameters().size() - 1]->setValueNotifyingHost(0.0f); // keep quality normal mostly
                for (int i = 0; i < bs; ++i) {
                    const float s = 0.4f * (float)std::sin(phase) * (float)std::exp(-3.0 * std::fmod(phase / (2 * juce::MathConstants<double>::pi * 110), 1.0));
                    phase += 2 * juce::MathConstants<double>::pi * 110.0 / sr;
                    buf.setSample(0, i, s); buf.setSample(1, i, s);
                }
                proc->processBlock(buf, midi);
                if (!checkBuffer(buf, peak)) { ok = false; break; }
            }
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            // state round-trip
            juce::MemoryBlock mb; proc->getStateInformation(mb);
            auto proc2 = std::make_unique<GP1kNinetyProcessor>();
            proc2->setStateInformation(mb.getData(), (int)mb.getSize());
            bool same = true;
            for (int i = 0; i < proc->getParameters().size(); ++i)
                if (proc->getParameters()[i]->getCurrentValueAsText() != proc2->getParameters()[i]->getCurrentValueAsText()) {
                    same = false;
                    printf("   param %s: %s vs %s\n", proc->getParameters()[i]->getName(40).toRawUTF8(),
                           proc->getParameters()[i]->getCurrentValueAsText().toRawUTF8(), proc2->getParameters()[i]->getCurrentValueAsText().toRawUTF8());
                }
            printf("sr %6.0f bs %4d: %s peak %.3f  state %s  realtime load %.1f%%  latency %d\n", sr, bs, ok ? "OK " : "NaN!",
                   peak, same ? "OK" : "MISMATCH", 100.0 * secs / 3.0, proc->getLatencySamples());
            if (!ok || !same) ++failures;
        }
    }
    // silence in -> silence out (no self-oscillation) at every channel/presence extreme
    for (int ch = 0; ch < 2; ++ch) for (float pres : {0.0f, 1.0f}) for (float deep : {0.0f, 1.0f}) {
        auto proc = std::make_unique<GP1kNinetyProcessor>();
        proc->setPlayConfigDetails(2, 2, 48000, 256); proc->prepareToPlay(48000, 256);
        auto set = [&](const char* id, float v) { proc->apvts.getParameter(id)->setValueNotifyingHost(v); };
        set("channel", (float)ch); set("presence", pres); set("deep", deep); set("distortion", 1.0f); set("master", 1.0f);
        set("level", 1.0f); set("od_on", 1.0f); set("od_drive", 1.0f); set("output", 1.0f);
        juce::AudioBuffer<float> buf(2, 256); juce::MidiBuffer midi; float peak = 0;
        for (int k = 0; k < 400; ++k) { buf.clear(); if (k == 5) buf.setSample(0, 0, 0.5f); proc->processBlock(buf, midi); if (k > 300) checkBuffer(buf, peak); }
        printf("impulse decay ch %d pres %.0f deep %.0f: residual peak after 1.5 s = %.2e %s\n", ch, pres, deep, peak, peak < 1e-3 ? "OK" : "RINGING!");
        if (peak >= 1e-3) ++failures;
    }
    printf("%s\n", failures ? "FAILURES" : "ALL PASSED");
    return failures;
}
