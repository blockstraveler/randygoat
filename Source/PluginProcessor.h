#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/RingModCore.h"

namespace ParamIDs
{
    // Per side: the id plus "_l" or "_r" (see ParamIDs::side).
    inline constexpr auto freq    = "freq";
    inline constexpr auto rangeHi = "range_hi";
    inline constexpr auto sine    = "wave_sine";
    inline constexpr auto lpf     = "lpf";
    inline constexpr auto mix     = "mix";
    inline constexpr auto volume  = "volume";

    // Global.
    inline constexpr auto exp     = "exp";
    inline constexpr auto expDest = "exp_dest";
    inline constexpr auto link    = "link";
    inline constexpr auto sync    = "osc_sync";
    inline constexpr auto phase   = "sync_phase";
    inline constexpr auto bypass  = "bypass";

    inline juce::String side (const char* base, int ch) { return juce::String (base) + (ch == 0 ? "_l" : "_r"); }
}

class RandyGoatProcessor final : public juce::AudioProcessor
{
public:
    RandyGoatProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorValueTreeState apvts;

    /** Effective oscillator and filter frequencies, for the editor's readout. */
    std::atomic<float> displayOscHz[2] {}, displayLpfHz[2] {};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    rg::Params readParams() const;
    void processChunk (juce::AudioBuffer<float>&, int numChannels, int start, int numSamples);

    rg::RingModCore core;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> dryCopy;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 1 };
    juce::SmoothedValue<float> bypassFade;
    int latency = 0;

    struct SideParams
    {
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* rangeHi = nullptr;
        std::atomic<float>* sine = nullptr;
        std::atomic<float>* lpf = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* volume = nullptr;
    };
    SideParams sides[2];
    std::atomic<float>* pExp = nullptr;
    std::atomic<float>* pExpDest = nullptr;
    std::atomic<float>* pLink = nullptr;
    std::atomic<float>* pSync = nullptr;
    std::atomic<float>* pPhase = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandyGoatProcessor)
};
