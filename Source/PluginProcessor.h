#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/AmpModel.h"

class GP1kNinetyProcessor : public juce::AudioProcessor {
public:
    GP1kNinetyProcessor();
    ~GP1kNinetyProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void loadImpulseResponse(const juce::File& file);
    void loadDefaultImpulseResponse();
    juce::String getIRName() const { return irName; }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct Engine {
        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        amp::AmpModel model;
        int factorLog2 = 1;
    };
    Engine engines[2]; // [0] normal, [1] high quality
    int activeEngine = -1;

    juce::dsp::Convolution cab;
    juce::File irFile;
    juce::String irName = "Built-in 4x12";
    juce::SmoothedValue<float> inGain, outGain;
    juce::AudioBuffer<float> mono;
    double hostRate = 48000.0;
    int maxBlock = 512;

    enum Knob { kOdDrive, kOdTone, kOdLevel, kVolume, kTreble, kBass, kMiddle, kDistortion, kDistLevel, kMaster,
                kLevel, kPresence, kSag, kNumKnobs };
    juce::SmoothedValue<double> knobs[kNumKnobs];
    std::atomic<float>* knobParams[kNumKnobs] = {};
    void applyParams(amp::AmpModel& m, int numSamplesToAdvance, bool snap);
    double knob(int k, int advance, bool snap);
    bool getBool(const char* id) const { return apvts.getRawParameterValue(id)->load() > 0.5f; }
    int getChoice(const char* id) const { return (int)apvts.getRawParameterValue(id)->load(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GP1kNinetyProcessor)
};
