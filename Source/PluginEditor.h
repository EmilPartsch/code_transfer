#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class AmpLookAndFeel : public juce::LookAndFeel_V4 {
public:
    AmpLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

class GP1kNinetyEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit GP1kNinetyEditor(GP1kNinetyProcessor&);
    ~GP1kNinetyEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::Label> l; std::unique_ptr<SA> a; };
    struct Toggle { std::unique_ptr<juce::ToggleButton> b; std::unique_ptr<BA> a; };
    struct Combo { std::unique_ptr<juce::ComboBox> c; std::unique_ptr<juce::Label> l; std::unique_ptr<CA> a; };

    Knob& addKnob(const juce::String& id, const juce::String& label);
    Toggle& addToggle(const juce::String& id, const juce::String& label);
    Combo& addCombo(const juce::String& id, const juce::String& label);

    GP1kNinetyProcessor& proc;
    AmpLookAndFeel lnf;
    std::map<juce::String, Knob> knobs;
    std::map<juce::String, Toggle> toggles;
    std::map<juce::String, Combo> combos;
    juce::TextButton loadIR{"Load IR..."}, defaultIR{"Built-in"};
    juce::Label irLabel;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> secOD, secPre, secPow, secOut;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GP1kNinetyEditor)
};
