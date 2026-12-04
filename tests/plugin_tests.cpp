// Host-style checks of the plugin itself: odd block sizes, bypass, state, layout,
// and a render of the editor to a PNG (pass the output path as the first argument).

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>

namespace
{
int failures = 0;

void check (bool ok, const char* what, double value = 0.0)
{
    std::printf ("%s  %-58s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
    if (! ok) ++failures;
}

void setParam (juce::AudioProcessor& p, const juce::String& id, float normalised)
{
    for (auto* param : p.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            if (withId->paramID == id)
                withId->setValueNotifyingHost (normalised);
}

double rms (const juce::AudioBuffer<float>& b, int ch, int start, int n)
{
    double s = 0.0;
    for (int i = start; i < start + n; ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return std::sqrt (s / n);
}

/** Feeds a 440 Hz tone through the plugin in irregular block sizes. */
juce::AudioBuffer<float> run (juce::AudioProcessor& p, int total, int maxBlock, double fs)
{
    juce::AudioBuffer<float> out (2, total);
    for (int i = 0; i < total; ++i)
        for (int ch = 0; ch < 2; ++ch)
            out.setSample (ch, i, 0.3f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * i / fs)));

    juce::MidiBuffer midi;
    juce::Random rng (7);
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (total - pos, 1 + rng.nextInt (maxBlock));
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
        pos += n;
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;

    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, fs, 512);
        p->prepareToPlay (fs, 512);

        // Hosts sometimes send bigger blocks than they promised: 2048 > 512.
        auto out = run (*p, (int) fs, 2048, fs);
        bool finite = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < out.getNumSamples(); ++i)
                finite = finite && std::isfinite (out.getSample (ch, i));
        const auto label = "fs " + juce::String ((int) fs) + ": finite, non-silent, latency " + juce::String (p->getLatencySamples());
        check (finite && rms (out, 0, out.getNumSamples() / 2, out.getNumSamples() / 2) > 0.01, label.toRawUTF8(),
               rms (out, 0, out.getNumSamples() / 2, out.getNumSamples() / 2));
    }

    // Bypass is bit-exact (apart from the reported latency).
    {
        const double fs = 48000.0;
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, fs, 256);
        p->prepareToPlay (fs, 256);
        setParam (*p, ParamIDs::bypass, 1.0f);
        auto out = run (*p, 48000, 256, fs);
        const int lat = p->getLatencySamples();
        double maxErr = 0.0;
        for (int i = 24000; i < 48000; ++i)
        {
            const float expected = 0.3f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * (i - lat) / fs));
            maxErr = juce::jmax (maxErr, (double) std::abs (out.getSample (0, i) - expected));
        }
        check (maxErr < 1.0e-6, "bypass: output == input delayed by latency (max err)", maxErr);
    }

    // State round trip.
    {
        std::unique_ptr<juce::AudioProcessor> a (createPluginFilter()), b (createPluginFilter());
        setParam (*a, ParamIDs::side (ParamIDs::freq, 1), 0.123f);
        setParam (*a, ParamIDs::side (ParamIDs::rangeHi, 0), 0.0f);
        setParam (*a, ParamIDs::expDest, 1.0f);
        setParam (*a, ParamIDs::sync, 1.0f);
        juce::MemoryBlock state;
        a->getStateInformation (state);
        b->setStateInformation (state.getData(), (int) state.getSize());
        auto& apvts = dynamic_cast<RandyGoatProcessor&> (*b).apvts;
        check (std::abs (apvts.getRawParameterValue (ParamIDs::side (ParamIDs::freq, 1))->load() - 0.123f) < 1e-4f
                   && apvts.getRawParameterValue (ParamIDs::side (ParamIDs::freq, 0))->load() > 0.499f
                   && apvts.getRawParameterValue (ParamIDs::side (ParamIDs::rangeHi, 0))->load() < 0.5f
                   && apvts.getRawParameterValue (ParamIDs::sync)->load() > 0.5f
                   && (int) apvts.getRawParameterValue (ParamIDs::expDest)->load() == 3,
               "state save / restore round trip");
    }

    // Bus layouts.
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        juce::AudioProcessor::BusesLayout mono, stereo, monoToStereo, stereoToMono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());           mono.outputBuses.add (juce::AudioChannelSet::mono());
        stereo.inputBuses.add (juce::AudioChannelSet::stereo());       stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());   monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        stereoToMono.inputBuses.add (juce::AudioChannelSet::stereo()); stereoToMono.outputBuses.add (juce::AudioChannelSet::mono());
        check (p->checkBusesLayoutSupported (mono) && p->checkBusesLayoutSupported (stereo)
                   && p->checkBusesLayoutSupported (monoToStereo) && ! p->checkBusesLayoutSupported (stereoToMono),
               "layouts: mono, stereo, mono -> stereo");

        // Mono instance actually processes.
        p->setBusesLayout (mono);
        p->prepareToPlay (44100.0, 128);
        juce::AudioBuffer<float> buf (1, 128);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int k = 0; k < 200; ++k)
        {
            for (int i = 0; i < 128; ++i) buf.setSample (0, i, 0.3f * std::sin ((float) (k * 128 + i) * 0.0627f));
            p->processBlock (buf, midi);
            peak = juce::jmax (peak, buf.getMagnitude (0, 0, 128));
        }
        check (peak > 0.01f && std::isfinite (peak), "mono layout processes", peak);
    }


    // Stereo: separate controls reach each side; mono input feeds both sides.
    {
        const double fs = 48000.0;
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        juce::AudioProcessor::BusesLayout monoToStereo;
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono());
        monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        p->setBusesLayout (monoToStereo);
        p->prepareToPlay (fs, 256);
        setParam (*p, ParamIDs::side (ParamIDs::mix, 1), 0.0f);   // right fully dry, left fully wet

        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        double errDry = 0.0, wetRms = 0.0;
        const int lat = p->getLatencySamples();
        for (int k = 0; k < 100; ++k)
        {
            buf.clear();
            for (int i = 0; i < 256; ++i)
                buf.setSample (0, i, 0.1f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * (k * 256 + i) / fs)));
            p->processBlock (buf, midi);
            if (k < 50) continue;
            for (int i = 0; i < 256; ++i)
            {
                const float expected = 0.1f * std::sin ((float) (juce::MathConstants<double>::twoPi * 440.0 * (k * 256 + i - lat) / fs));
                errDry = juce::jmax (errDry, (double) std::abs (buf.getSample (1, i) - expected));
                wetRms += (double) buf.getSample (0, i) * buf.getSample (0, i);
            }
        }
        check (errDry < 0.01, "mono -> stereo: right side (dry) carries the mono input (max err)", errDry);
        check (wetRms > 0.0, "  ...while left is processed separately", wetRms);
    }

    // Editor render.
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->prepareToPlay (48000.0, 256);
        auto out = run (*p, 4800, 256, 48000.0);   // so the readout has a value
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorAndMakeActive());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        check (img.isValid() && ed->getWidth() > 0, "editor creates and renders", ed->getWidth());

        if (argc > 1)
        {
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("editor image: %s\n", f.getFullPathName().toRawUTF8());
        }

        // A second render with LINK and LOCK on, to check the right side greys out.
        if (argc > 2)
        {
            std::unique_ptr<juce::AudioProcessor> p2 (createPluginFilter());
            setParam (*p2, ParamIDs::link, 1.0f);
            setParam (*p2, ParamIDs::sync, 1.0f);
            std::unique_ptr<juce::AudioProcessorEditor> ed2 (p2->createEditorAndMakeActive());
            check (ed2 != nullptr, "editor with LINK + LOCK renders");
            auto img2 = ed2->createComponentSnapshot (ed2->getLocalBounds(), true, 1.0f);
            ed2.reset();
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img2, os);
        }
        ed.reset();
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
