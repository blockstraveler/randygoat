#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

/** Draws knobs, the combo box and the expression slider in the pedal's style. */
class PedalLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PedalLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

/** A miniature toggle switch: a hex nut with a chrome bat that leans left or right. */
class ToggleSwitch final : public juce::Button
{
public:
    ToggleSwitch() : juce::Button ({}) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** One of the six micro-switches: a white tab in a slot, up = ON. */
class DipSwitch final : public juce::Button
{
public:
    DipSwitch() : juce::Button ({}) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** The stomp switch. */
class FootSwitch final : public juce::Button
{
public:
    FootSwitch() : juce::Button ({}) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class RandyGoatEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RandyGoatEditor (RandyGoatProcessor&);
    ~RandyGoatEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    /** One side's controls: a full set of the pedal's knobs and switches. */
    struct Side
    {
        juce::Slider volume, mix, lpf, freq;
        ToggleSwitch wave, range;
        std::unique_ptr<SliderAttachment> volumeAtt, mixAtt, lpfAtt, freqAtt;
        std::unique_ptr<ButtonAttachment> waveAtt, rangeAtt;
        juce::String readout;
    };

    void timerCallback() override;
    void setupKnob (juce::Slider&, const juce::String& tooltip);
    void updateEnablement();
    void applyProgram (int index);
    void showMatchingProgram();

    RandyGoatProcessor& processor;
    PedalLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    Side sides[2];
    juce::Slider expression, phase;
    ToggleSwitch linkSwitch, syncSwitch;
    FootSwitch footSwitch;
    juce::ComboBox jackBox, programBox;
    DipSwitch dips[rg::numDips];

    std::unique_ptr<SliderAttachment> expAtt, phaseAtt;
    std::unique_ptr<ButtonAttachment> linkAtt, syncAtt, bypassAtt;
    std::unique_ptr<ButtonAttachment> dipAtts[rg::numDips];
    std::unique_ptr<ComboAttachment> jackAtt;

    bool ledOn = true, linked = false, locked = false, expActive = true;
    int carrierKind = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandyGoatEditor)
};
