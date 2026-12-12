#include "PluginEditor.h"

namespace {
const juce::Colour kBg(0xff16171a), kPanel(0xff222429), kEdge(0xff3a3d44), kAmber(0xffe8a33d),
                   kGreen(0xff7fc36b), kText(0xffe6e2d8), kDim(0xff9a978f);
}

AmpLookAndFeel::AmpLookAndFeel() {
    setColour(juce::Label::textColourId, kText);
    setColour(juce::ComboBox::backgroundColourId, kBg);
    setColour(juce::ComboBox::outlineColourId, kEdge);
    setColour(juce::ComboBox::textColourId, kText);
    setColour(juce::PopupMenu::backgroundColourId, kPanel);
    setColour(juce::TextButton::buttonColourId, kBg);
    setColour(juce::TextButton::textColourOffId, kText);
    setColour(juce::Slider::textBoxTextColourId, kDim);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void AmpLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) {
    auto r = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(4.0f);
    const float size = std::min(r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre(size, size);
    const auto c = r.getCentre();
    const float rad = size * 0.5f;
    juce::Path track;
    track.addCentredArc(c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
    g.setColour(kEdge); g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float ang = a0 + pos * (a1 - a0);
    juce::Path val;
    val.addCentredArc(c.x, c.y, rad - 2, rad - 2, 0, a0, ang, true);
    g.setColour(kAmber); g.strokePath(val, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float kr = rad * 0.68f;
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4a4d55), c.x, c.y - kr, juce::Colour(0xff1d1e22), c.x, c.y + kr, false));
    g.fillEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour(juce::Colours::black.withAlpha(0.6f)); g.drawEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);
    juce::Path ptr;
    ptr.addRoundedRectangle(-1.5f, -kr + 3, 3.0f, kr * 0.55f, 1.5f);
    g.setColour(kText); g.fillPath(ptr, juce::AffineTransform::rotation(ang).translated(c.x, c.y));
}

void AmpLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool hl, bool) {
    auto r = b.getLocalBounds().toFloat().reduced(1.0f);
    const bool on = b.getToggleState();
    g.setColour(on ? kAmber.withAlpha(0.18f) : kBg);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(on ? kAmber : (hl ? kDim : kEdge));
    g.drawRoundedRectangle(r, 4.0f, 1.0f);
    auto led = r.removeFromLeft(18.0f).withSizeKeepingCentre(7.0f, 7.0f);
    g.setColour(on ? kGreen : juce::Colour(0xff2f3a2c)); g.fillEllipse(led);
    g.setColour(on ? kText : kDim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawFittedText(b.getButtonText(), r.toNearestInt().withTrimmedRight(4), juce::Justification::centredLeft, 1);
}

GP1kNinetyEditor::Knob& GP1kNinetyEditor::addKnob(const juce::String& id, const juce::String& label) {
    auto& k = knobs[id];
    k.s = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    k.s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
    k.s->setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k.l = std::make_unique<juce::Label>(id + "_l", label);
    k.l->setJustificationType(juce::Justification::centred);
    k.l->setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(*k.s); addAndMakeVisible(*k.l);
    k.a = std::make_unique<SA>(proc.apvts, id, *k.s);
    return k;
}
GP1kNinetyEditor::Toggle& GP1kNinetyEditor::addToggle(const juce::String& id, const juce::String& label) {
    auto& t = toggles[id];
    t.b = std::make_unique<juce::ToggleButton>(label);
    addAndMakeVisible(*t.b);
    t.a = std::make_unique<BA>(proc.apvts, id, *t.b);
    return t;
}
GP1kNinetyEditor::Combo& GP1kNinetyEditor::addCombo(const juce::String& id, const juce::String& label) {
    auto& c = combos[id];
    c.c = std::make_unique<juce::ComboBox>();
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(proc.apvts.getParameter(id))) c.c->addItemList(p->choices, 1);
    c.l = std::make_unique<juce::Label>(id + "_l", label);
    c.l->setFont(juce::FontOptions(11.5f));
    c.l->setColour(juce::Label::textColourId, kDim);
    addAndMakeVisible(*c.c); addAndMakeVisible(*c.l);
    c.a = std::make_unique<CA>(proc.apvts, id, *c.c);
    return c;
}

GP1kNinetyEditor::GP1kNinetyEditor(GP1kNinetyProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    setLookAndFeel(&lnf);
    addKnob("input", "INPUT");
    addToggle("od_on", "OD-808");
    addKnob("od_drive", "OVERDRIVE"); addKnob("od_tone", "TONE"); addKnob("od_level", "LEVEL");
    addKnob("volume", "VOLUME"); addKnob("treble", "TREBLE"); addKnob("bass", "BASS"); addKnob("middle", "MIDDLE");
    addKnob("distortion", "DISTORTION"); addKnob("dist_level", "DIST LEVEL"); addKnob("master", "MASTER");
    addCombo("channel", "Channel"); addCombo("mid_shift", "Mid-Shift"); addCombo("v1_cathode", "V1 Cathode");
    addToggle("treble_pull", "Treble Pull"); addToggle("bass_pull", "Bass Pull");
    addToggle("power_on", "Power Amp");
    addKnob("level", "LEVEL"); addKnob("presence", "PRESENCE"); addKnob("sag", "SAG");
    addToggle("deep", "Deep"); addCombo("input_mode", "Input");
    addToggle("cab_on", "Cab IR"); addKnob("output", "OUTPUT"); addCombo("quality", "Quality");
    knobs["input"].s->setTextValueSuffix(" dB");
    knobs["output"].s->setTextValueSuffix(" dB");

    addAndMakeVisible(loadIR); addAndMakeVisible(defaultIR); addAndMakeVisible(irLabel);
    irLabel.setJustificationType(juce::Justification::centred);
    irLabel.setColour(juce::Label::textColourId, kDim);
    irLabel.setFont(juce::FontOptions(11.5f));
    loadIR.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>("Load cabinet impulse response", juce::File(), "*.wav;*.aif;*.aiff");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadImpulseResponse(fc.getResult()); });
    };
    defaultIR.onClick = [this] { proc.loadDefaultImpulseResponse(); };
    startTimerHz(4);
    setSize(1180, 470);
}

GP1kNinetyEditor::~GP1kNinetyEditor() { setLookAndFeel(nullptr); }

void GP1kNinetyEditor::timerCallback() { irLabel.setText(proc.getIRName(), juce::dontSendNotification); }

void GP1kNinetyEditor::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    auto header = getLocalBounds().removeFromTop(46);
    g.setColour(kText);
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("GP1k NINETY", header.withTrimmedLeft(18), juce::Justification::centredLeft);
    g.setColour(kDim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("OD-808  >  Lee Jackson GP-1000 preamp  >  Mesa 2:Ninety Simul-Class power amp  >  cab IR",
               header.withTrimmedLeft(190), juce::Justification::centredLeft);
    auto drawSec = [&](juce::Rectangle<int> r, const juce::String& title) {
        g.setColour(kPanel); g.fillRoundedRectangle(r.toFloat(), 8.0f);
        g.setColour(kEdge); g.drawRoundedRectangle(r.toFloat(), 8.0f, 1.0f);
        g.setColour(kAmber); g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        g.drawText(title, r.reduced(12, 6).removeFromTop(16), juce::Justification::centredLeft);
    };
    drawSec(secOD, "PEDAL");
    drawSec(secPre, "GP-1000 PREAMP");
    drawSec(secPow, "2:NINETY POWER AMP");
    drawSec(secOut, "CAB / OUTPUT");
}

void GP1kNinetyEditor::resized() {
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(38);
    secOD = area.removeFromLeft(200); area.removeFromLeft(10);
    secOut = area.removeFromRight(170); area.removeFromRight(10);
    secPow = area.removeFromRight(250); area.removeFromRight(10);
    secPre = area;
    const int kw = 76, kh = 104;
    auto placeKnob = [&](const juce::String& id, juce::Rectangle<int> r) {
        auto& k = knobs[id];
        k.l->setBounds(r.removeFromTop(18));
        k.s->setBounds(r);
    };
    auto placeCombo = [&](const juce::String& id, juce::Rectangle<int> r) {
        auto& c = combos[id];
        c.l->setBounds(r.removeFromTop(16));
        c.c->setBounds(r.removeFromTop(24));
    };
    { // pedal + input
        auto r = secOD.reduced(10); r.removeFromTop(22);
        placeKnob("input", r.removeFromTop(kh).withSizeKeepingCentre(kw, kh));
        r.removeFromTop(8);
        toggles["od_on"].b->setBounds(r.removeFromTop(26).reduced(20, 0));
        r.removeFromTop(6);
        auto row = r.removeFromTop(kh);
        placeKnob("od_drive", row.removeFromLeft(row.getWidth() / 2).withSizeKeepingCentre(kw, kh));
        placeKnob("od_tone", row.withSizeKeepingCentre(kw, kh));
        placeKnob("od_level", r.removeFromTop(kh).withSizeKeepingCentre(kw, kh));
    }
    { // preamp
        auto r = secPre.reduced(10); r.removeFromTop(22);
        auto row1 = r.removeFromTop(kh + 6);
        const int w = row1.getWidth() / 4;
        for (auto* id : {"volume", "treble", "bass", "middle"}) placeKnob(id, row1.removeFromLeft(w).withSizeKeepingCentre(kw, kh));
        auto row2 = r.removeFromTop(kh + 6);
        for (auto* id : {"distortion", "dist_level", "master"}) placeKnob(id, row2.removeFromLeft(w).withSizeKeepingCentre(kw, kh));
        auto chan = row2.removeFromLeft(w).reduced(6, 18);
        placeCombo("channel", chan);
        r.removeFromTop(12);
        auto row3 = r.removeFromTop(44);
        const int cw = row3.getWidth() / 4;
        placeCombo("mid_shift", row3.removeFromLeft(cw).reduced(6, 0));
        placeCombo("v1_cathode", row3.removeFromLeft(cw * 2).reduced(6, 0).withTrimmedRight(cw / 2));
        auto pulls = r.removeFromTop(34).reduced(0, 4);
        toggles["treble_pull"].b->setBounds(pulls.removeFromLeft(cw).reduced(6, 0));
        toggles["bass_pull"].b->setBounds(pulls.removeFromLeft(cw).reduced(6, 0));
    }
    { // power amp
        auto r = secPow.reduced(10); r.removeFromTop(22);
        toggles["power_on"].b->setBounds(r.removeFromTop(26).reduced(30, 0));
        r.removeFromTop(6);
        auto row = r.removeFromTop(kh);
        placeKnob("level", row.removeFromLeft(row.getWidth() / 2).withSizeKeepingCentre(kw, kh));
        placeKnob("presence", row.withSizeKeepingCentre(kw, kh));
        auto row2 = r.removeFromTop(kh);
        placeKnob("sag", row2.removeFromLeft(row2.getWidth() / 2).withSizeKeepingCentre(kw, kh));
        auto side = row2.reduced(8, 14);
        toggles["deep"].b->setBounds(side.removeFromTop(26));
        side.removeFromTop(6);
        placeCombo("input_mode", side);
    }
    { // cab / output
        auto r = secOut.reduced(10); r.removeFromTop(22);
        toggles["cab_on"].b->setBounds(r.removeFromTop(26).reduced(12, 0));
        r.removeFromTop(6);
        loadIR.setBounds(r.removeFromTop(26).reduced(8, 0));
        r.removeFromTop(4);
        defaultIR.setBounds(r.removeFromTop(22).reduced(30, 0));
        irLabel.setBounds(r.removeFromTop(22));
        r.removeFromTop(4);
        placeKnob("output", r.removeFromTop(kh).withSizeKeepingCentre(kw, kh));
        placeCombo("quality", r.removeFromTop(44).reduced(10, 0));
    }
}
