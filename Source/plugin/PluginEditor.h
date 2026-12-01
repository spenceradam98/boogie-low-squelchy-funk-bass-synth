#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Themes.h"

namespace bl
{
class BoogieLowContent;

// 16 accent steps; click to toggle, the playing step glows.
class StepGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    StepGrid (BoogieLowProcessor&, BoogieLowContent&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void tick();

private:
    juce::Rectangle<float> cell (int i) const;
    int cellAt (juce::Point<float>) const;
    BoogieLowProcessor& proc;
    BoogieLowContent& owner;
    int shownStep = -2, dragTarget = -1, lastDragged = -1;
    uint16_t shownMask = 0;
};

// Output waveform, stabilised on a rising zero crossing.
class Scope : public juce::Component
{
public:
    Scope (BoogieLowProcessor& p, BoogieLowContent& o) : proc (p), owner (o) {}
    void paint (juce::Graphics&) override;
private:
    BoogieLowProcessor& proc;
    BoogieLowContent& owner;
    std::array<float, 2048> buf {};
};

// The octave-jump button: momentary (hold it while you play) unless LATCH is on.
class OctaveButton : public juce::TextButton
{
public:
    OctaveButton (BoogieLowProcessor& p) : juce::TextButton ("OCT JUMP"), proc (p) {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool latch = false;
private:
    void set (bool on);
    BoogieLowProcessor& proc;
};

class BoogieLowContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 664;

    explicit BoogieLowContent (BoogieLowProcessor&);
    ~BoogieLowContent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    const Theme& theme() const { return lnf.theme(); }
    void refreshNow() { timerCallback(); }
    std::function<void (float)> onScaleChange;

private:
    struct Knob
    {
        juce::String label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Panel { juce::String title; juce::Rectangle<int> bounds; };

    Knob& addKnob (const juce::String& label, const char* paramId, const juce::String& tip);
    void addBox (juce::ComboBox&, const char* paramId, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>&, const juce::String& tip);
    void placeKnobs (const std::vector<Knob*>&, juce::Rectangle<int> area);
    void applyTheme (int index);
    void showPresetMenu();
    void savePresetDialog();
    void timerCallback() override;
    Knob* knob (const juce::String& label);

    BoogieLowProcessor& proc;
    FunkLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Panel> panels;
    StepGrid steps;
    Scope scope;
    OctaveButton octButton;
    juce::ToggleButton latchToggle { "Latch" };
    juce::MidiKeyboardComponent keyboard;

    juce::ComboBox subWaveBox, accentSrcBox, octModeBox, themeBox, scaleBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> subWaveAtt, accentSrcAtt, octModeAtt;
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" }, clearButton { "CLEAR" }, fourButton { "4/4" };
    juce::Label noteLabel;

    juce::Image background;
    juce::String shownPreset;
    bool shownAccent = false, shownGate = false;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoogieLowContent)
};

class BoogieLowEditor : public juce::AudioProcessorEditor
{
public:
    explicit BoogieLowEditor (BoogieLowProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    BoogieLowContent& getContent() { return content; }
    void setScale (float s);

private:
    BoogieLowProcessor& proc;
    BoogieLowContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoogieLowEditor)
};
} // namespace bl
