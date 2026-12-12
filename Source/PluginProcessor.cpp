#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

using APVTS = juce::AudioProcessorValueTreeState;

static const char* kKnobIds[] = {"od_drive", "od_tone", "od_level", "volume", "treble", "bass", "middle",
                                 "distortion", "dist_level", "master", "level", "presence", "sag"};

APVTS::ParameterLayout GP1kNinetyProcessor::createLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto knob = [&](const char* id, const char* name, float def) {
        p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name,
            juce::NormalisableRange<float>(0.0f, 10.0f, 0.01f), def));
    };
    auto sw = [&](const char* id, const char* name, bool def) {
        p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def));
    };
    auto choice = [&](const char* id, const char* name, juce::StringArray items, int def) {
        p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id, 1}, name, items, def));
    };
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"input", 1}, "Input",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));
    // OD-808
    sw("od_on", "OD-808 On", false);
    knob("od_drive", "OD Overdrive", 3.0f); knob("od_tone", "OD Tone", 5.0f); knob("od_level", "OD Level", 6.0f);
    // GP-1000
    choice("channel", "Channel", {"Clean", "Distortion"}, 1);
    knob("volume", "Volume", 6.0f); knob("treble", "Treble", 6.0f); knob("bass", "Bass", 5.0f); knob("middle", "Middle", 5.0f);
    knob("distortion", "Distortion", 7.0f); knob("dist_level", "Dist Level (P100)", 3.5f); knob("master", "Master", 5.0f);
    choice("mid_shift", "Mid-Shift", {"Off", "1 (220p)", "2 (1n)", "3 (2n2)", "4 (3n3)", "5 (4n7)"}, 1);
    sw("treble_pull", "Treble Pull", false); sw("bass_pull", "Bass Pull", false);
    choice("v1_cathode", "V1 Cathode", {"Stock 1k5/22uF", "Update 825R/0.68uF"}, 1);
    // 2:Ninety
    sw("power_on", "Power Amp On", true);
    choice("input_mode", "Power Amp Input", {"Inst", "Line"}, 1);
    knob("level", "Level", 6.0f); knob("presence", "Presence", 5.0f); sw("deep", "Deep", false);
    knob("sag", "Sag", 5.0f);
    // cab/out
    sw("cab_on", "Cab IR On", true);
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"output", 1}, "Output",
        juce::NormalisableRange<float>(-36.0f, 12.0f, 0.1f), -6.0f));
    choice("quality", "Quality", {"Normal", "High"}, 0);
    return {p.begin(), p.end()};
}

GP1kNinetyProcessor::GP1kNinetyProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout()) {
    for (int k = 0; k < kNumKnobs; ++k) knobParams[k] = apvts.getRawParameterValue(kKnobIds[k]);
    loadDefaultImpulseResponse();
}

bool GP1kNinetyProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void GP1kNinetyProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    hostRate = sampleRate;
    maxBlock = samplesPerBlock;
    const int baseLog2 = sampleRate < 60000.0 ? 1 : 0; // keep the internal rate >= ~88 kHz
    for (int e = 0; e < 2; ++e) {
        auto& en = engines[e];
        en.factorLog2 = baseLog2 + e;
        if (en.factorLog2 > 0) {
            en.os = std::make_unique<juce::dsp::Oversampling<float>>(1, (size_t)en.factorLog2,
                juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            en.os->initProcessing((size_t)samplesPerBlock);
        } else {
            en.os.reset();
        }
        en.model.prepare(sampleRate * (1 << en.factorLog2));
        applyParams(en.model, 0, true);
    }
    activeEngine = getChoice("quality");
    auto& en = engines[activeEngine];
    setLatencySamples(en.os ? (int)std::round(en.os->getLatencyInSamples()) : 0);

    mono.setSize(1, samplesPerBlock);
    juce::dsp::ProcessSpec spec{sampleRate, (juce::uint32)samplesPerBlock, 1};
    cab.prepare(spec);
    inGain.reset(sampleRate, 0.05); outGain.reset(sampleRate, 0.05);
    inGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue("input")->load()));
    outGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue("output")->load()));
}

double GP1kNinetyProcessor::knob(int k, int advance, bool snap) {
    auto& s = knobs[k];
    const double target = knobParams[k]->load() / 10.0;
    if (snap) { s.reset(hostRate, 0.05); s.setCurrentAndTargetValue(target); return target; }
    s.setTargetValue(target);
    return advance > 0 ? s.skip(advance) : s.getCurrentValue();
}

void GP1kNinetyProcessor::applyParams(amp::AmpModel& m, int adv, bool snap) {
    m.odOn = getBool("od_on");
    m.od.drive = knob(kOdDrive, adv, snap); m.od.tone = knob(kOdTone, adv, snap); m.od.level = knob(kOdLevel, adv, snap);
    auto& p = m.pre;
    p.distortionOn = getChoice("channel") == 1;
    p.volume = knob(kVolume, adv, snap); p.treble = knob(kTreble, adv, snap); p.bass = knob(kBass, adv, snap);
    p.middle = knob(kMiddle, adv, snap); p.distortion = knob(kDistortion, adv, snap);
    p.distLevel = knob(kDistLevel, adv, snap); p.master = knob(kMaster, adv, snap);
    p.midShift = getChoice("mid_shift");
    p.treblePull = getBool("treble_pull"); p.bassPull = getBool("bass_pull");
    p.cathodeUpdate = getChoice("v1_cathode") == 1;
    m.powerOn = getBool("power_on");
    auto& w = m.power;
    w.lineInput = getChoice("input_mode") == 1;
    w.level = knob(kLevel, adv, snap); w.presence = knob(kPresence, adv, snap);
    w.deep = getBool("deep"); w.sag = 0.25 + 3.75 * knob(kSag, adv, snap);
    m.update();
}

void GP1kNinetyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    if (n > mono.getNumSamples()) return; // host exceeded the announced block size

    const int q = getChoice("quality");
    if (q != activeEngine) {
        activeEngine = q;
        auto& en = engines[q];
        if (en.os) en.os->reset();
        applyParams(en.model, 0, true); // engine was prepared in prepareToPlay and is at rest
        setLatencySamples(en.os ? (int)std::round(en.os->getLatencyInSamples()) : 0);
    }
    auto& en = engines[activeEngine];

    // mono input (sum of inputs)
    auto* x = mono.getWritePointer(0);
    const int nin = getTotalNumInputChannels();
    inGain.setTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue("input")->load()));
    for (int i = 0; i < n; ++i) {
        float s = buffer.getSample(0, i);
        if (nin > 1 && buffer.getNumChannels() > 1) s = 0.5f * (s + buffer.getSample(1, i));
        x[i] = s * inGain.getNextValue();
    }

    juce::dsp::AudioBlock<float> block(mono);
    auto upBlock = en.os ? en.os->processSamplesUp(block) : block;
    auto* u = upBlock.getChannelPointer(0);
    const int nu = (int)upBlock.getNumSamples();
    const int factor = 1 << en.factorLog2;
    constexpr int chunk = 64;
    for (int start = 0; start < nu; start += chunk) {
        const int len = std::min(chunk, nu - start);
        applyParams(en.model, len / factor, false);
        for (int i = 0; i < len; ++i) u[start + i] = (float)en.model.process(u[start + i]);
    }
    if (en.os) en.os->processSamplesDown(block);

    if (getBool("cab_on")) {
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        cab.process(ctx);
    }

    outGain.setTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue("output")->load()));
    for (int i = 0; i < n; ++i) x[i] *= outGain.getNextValue();
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom(ch, 0, mono, 0, 0, n);
}

void GP1kNinetyProcessor::loadImpulseResponse(const juce::File& file) {
    if (!file.existsAsFile()) return;
    irFile = file;
    irName = file.getFileNameWithoutExtension();
    cab.loadImpulseResponse(file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                            juce::dsp::Convolution::Normalise::yes);
}

void GP1kNinetyProcessor::loadDefaultImpulseResponse() {
    irFile = juce::File();
    irName = "Built-in 4x12";
    cab.loadImpulseResponse(BinaryData::DefaultCab_wav, (size_t)BinaryData::DefaultCab_wavSize,
                            juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                            juce::dsp::Convolution::Normalise::yes);
}

void GP1kNinetyProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty("irPath", irFile.getFullPathName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void GP1kNinetyProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        auto tree = juce::ValueTree::fromXml(*xml);
        if (tree.hasType(apvts.state.getType())) {
            const juce::String path = tree.getProperty("irPath", "").toString();
            apvts.replaceState(tree);
            if (path.isNotEmpty() && juce::File(path).existsAsFile()) loadImpulseResponse(juce::File(path));
            else loadDefaultImpulseResponse();
        }
    }
}

juce::AudioProcessorEditor* GP1kNinetyProcessor::createEditor() { return new GP1kNinetyEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GP1kNinetyProcessor(); }
