#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/RingModCore.h"

namespace ParamIDs
{
    inline constexpr auto freq    = "freq";
    inline constexpr auto rangeHi = "range_hi";
    inline constexpr auto sine    = "wave_sine";
    inline constexpr auto lpf     = "lpf";
    inline constexpr auto mix     = "mix";
    inline constexpr auto volume  = "volume";
    inline constexpr auto exp     = "exp";
    inline constexpr auto expDest = "exp_dest";
    inline constexpr auto bypass  = "bypass";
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
    std::atomic<float> displayOscHz { 0.0f }, displayLpfHz { 0.0f };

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

    std::atomic<float>* pFreq = nullptr;
    std::atomic<float>* pRangeHi = nullptr;
    std::atomic<float>* pSine = nullptr;
    std::atomic<float>* pLpf = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pVolume = nullptr;
    std::atomic<float>* pExp = nullptr;
    std::atomic<float>* pExpDest = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandyGoatProcessor)
};
