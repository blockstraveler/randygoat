// Standalone checks of the DSP model (no JUCE needed).
// Build and run: cmake --build build --target rg_dsp_tests && ctest --test-dir build

#include "dsp/RingModCore.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-58s %10.3f\n", ok ? "PASS" : "FAIL", what, value);
    if (! ok) ++failures;
}

constexpr double fs = 176400.0;   // 44.1 kHz x 4, as the plugin runs it

/** Magnitude (linear peak amplitude) of a frequency component, by Goertzel with a Hann window. */
double toneLevel (const std::vector<double>& x, double freq)
{
    const size_t n = x.size();
    const double w = rg::kTwoPi * freq / fs;
    double s1 = 0.0, s2 = 0.0, wsum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (rg::kTwoPi * static_cast<double> (i) / static_cast<double> (n - 1));
        wsum += win;
        const double s = x[i] * win + 2.0 * std::cos (w) * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const double re = s1 - s2 * std::cos (w);
    const double im = s2 * std::sin (w);
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

/** Strongest component within +/-3 Hz: the VCOs are calibrated slightly off nominal, like real ones. */
double toneLevelNear (const std::vector<double>& x, double freq)
{
    double best = 0.0;
    for (double f = freq - 3.0; f <= freq + 3.0; f += 0.1)
        best = std::max (best, toneLevel (x, f));
    return best;
}

double db (double a) { return 20.0 * std::log10 (std::max (a, 1.0e-12)); }

/** Knob position that puts the VCO on a given frequency. */
double posFor (double hz, bool hi)
{
    const double lo = hi ? 18.0 : 0.5, top = hi ? 2400.0 : 45.0;
    return std::log (hz / lo) / std::log (top / lo);
}

std::vector<double> render (const rg::Params& p, double toneHz, double amp, double seconds = 1.0)
{
    rg::RingModCore core;
    core.prepare (fs, 1);
    core.setParams (p);

    const int settle = static_cast<int> (0.3 * fs);   // let couplings and smoothers settle
    const int n      = static_cast<int> (seconds * fs);
    std::vector<double> buf (static_cast<size_t> (settle + n));
    for (size_t i = 0; i < buf.size(); ++i)
        buf[i] = amp * std::sin (rg::kTwoPi * toneHz * static_cast<double> (i) / fs);

    double* chans[] = { buf.data() };
    core.process (chans, 1, static_cast<int> (buf.size()));
    return { buf.begin() + settle, buf.end() };
}

// Renders the same tone through both sides of a stereo instance.
void renderStereo (const rg::Params& p, double toneHz, std::vector<double>& l, std::vector<double>& r, double seconds = 1.0)
{
    rg::RingModCore core;
    core.prepare (fs, 2);
    core.setParams (p);
    const int settle = static_cast<int> (0.3 * fs);
    const size_t n = static_cast<size_t> (settle + static_cast<int> (seconds * fs));
    l.resize (n);
    r.resize (n);
    for (size_t i = 0; i < n; ++i)
        l[i] = r[i] = 0.3 * std::sin (rg::kTwoPi * toneHz * static_cast<double> (i) / fs);
    double* chans[] = { l.data(), r.data() };
    core.process (chans, 2, static_cast<int> (n));
    l.erase (l.begin(), l.begin() + settle);
    r.erase (r.begin(), r.begin() + settle);
}


/** Renders a mono tone through the left side with the CV jack in use.
    tipIn / ringIn give the sidechain CV at time t; the CV out is returned in tipOut / ringOut. */
template <typename TipFn, typename RingFn>
std::vector<double> renderJack (const rg::Params& p, double toneHz, double amp, TipFn tipIn, RingFn ringIn,
                                std::vector<double>* tipOut = nullptr, std::vector<double>* ringOut = nullptr, double seconds = 1.0)
{
    rg::RingModCore core;
    core.prepare (fs, 1);
    core.setParams (p);
    const int settle = static_cast<int> (0.3 * fs);
    const size_t n = static_cast<size_t> (settle + static_cast<int> (seconds * fs));
    std::vector<double> buf (n), tip (n), ring (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / fs;
        buf[i]  = amp * std::sin (rg::kTwoPi * toneHz * t);
        tip[i]  = tipIn (t);
        ring[i] = ringIn (t);
    }
    double* chans[] = { buf.data() };
    double* cv[] = { tip.data(), ring.data() };
    core.process (chans, 1, cv, static_cast<int> (n));
    if (tipOut)  tipOut->assign (tip.begin() + settle, tip.end());
    if (ringOut) ringOut->assign (ring.begin() + settle, ring.end());
    return { buf.begin() + settle, buf.end() };
}

rg::Params program (std::initializer_list<int> closedSwitches, rg::JackPlug plug)
{
    rg::Params p;
    for (auto& d : p.dip) d = false;
    for (int sw : closedSwitches) p.dip[sw - 1] = true;   // the manual numbers them 1-6
    p.jack = plug;
    return p;
}

double zero (double) { return 0.0; }

double correlation (const std::vector<double>& a, const std::vector<double>& b)
{
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    return ab / std::sqrt (aa * bb + 1e-30);
}
} // namespace

int main()
{
    // --- Control laws ---------------------------------------------------------
    check (std::abs (rg::oscFreqHz (0.0, false) - 0.5)    < 1e-9, "LO range bottom = 0.5 Hz", rg::oscFreqHz (0.0, false));
    check (std::abs (rg::oscFreqHz (1.0, false) - 45.0)   < 1e-9, "LO range top = 45 Hz", rg::oscFreqHz (1.0, false));
    check (std::abs (rg::oscFreqHz (0.0, true)  - 18.0)   < 1e-9, "HI range bottom = 18 Hz", rg::oscFreqHz (0.0, true));
    check (std::abs (rg::oscFreqHz (1.0, true)  - 2400.0) < 1e-9, "HI range top = 2400 Hz", rg::oscFreqHz (1.0, true));
    check (std::abs (db (rg::volumeGain (0.5))) < 0.01, "VOLUME at noon is unity (dB)", db (rg::volumeGain (0.5)));
    check (db (rg::volumeGain (1.0)) > 15.0, "VOLUME max gives plenty of gain (dB)", db (rg::volumeGain (1.0)));
    check (rg::volumeGain (0.0) == 0.0, "VOLUME at zero is silent", rg::volumeGain (0.0));
    check (std::abs (rg::sumKnobAndCv (0.0, 1.0) - 1.0) < 1e-9, "CV: 0-5 V sweeps the whole range from knob at min", rg::sumKnobAndCv (0.0, 1.0));
    check (std::abs (rg::sumKnobAndCv (0.3, 0.2) - 0.5) < 1e-9, "CV is summed with the knob", rg::sumKnobAndCv (0.3, 0.2));
    check (rg::sumKnobAndCv (0.8, 1.0) == 1.0 && rg::sumKnobAndCv (0.2, -1.0) == 0.0, "CV + knob stays within the range", 0.0);

    // --- Ring modulation: sine carrier ----------------------------------------
    {
        rg::Params p;
        p.ch[0].freq = static_cast<float> (posFor (100.0, true));
        p.ch[0].rangeHi = true; p.ch[0].sine = true; p.ch[0].lpf = 1.0f; p.ch[0].mix = 1.0f; p.ch[0].volume = 0.5f;
        const auto y = render (p, 440.0, 0.3);

        const double sum = toneLevel (y, 540.0), diff = toneLevel (y, 340.0);
        const double input = toneLevel (y, 440.0), carrier = toneLevel (y, 100.0);
        check (std::abs (db (sum) - db (diff)) < 1.0, "sum and difference tones are equal (dB apart)", db (sum) - db (diff));
        check (db (sum / 0.3) > -10.0, "sum tone level vs input (dB)", db (sum / 0.3));
        check (db (input / sum) < -35.0, "signal bleedthrough is small but present (dB)", db (input / sum));
        check (db (input / sum) > -70.0, "  ...and not zero: analogue multiplier (dB)", db (input / sum));
        check (db (carrier / sum) < -35.0, "carrier bleedthrough is small (dB)", db (carrier / sum));
    }

    // --- Square carrier makes odd-harmonic sidebands --------------------------
    {
        rg::Params p;
        p.ch[0].freq = static_cast<float> (posFor (100.0, true));
        p.ch[0].sine = false; p.ch[0].lpf = 1.0f; p.ch[0].mix = 1.0f;
        const auto y = render (p, 1000.0, 0.3);
        const double first = toneLevelNear (y, 1100.0), third = toneLevelNear (y, 1300.0);
        check (std::abs (db (third / first) - db (1.0 / 3.0)) < 1.5, "square: 3rd-harmonic sideband at -9.5 dB (dB)", db (third / first));
    }

    // --- Low-pass filter acts on the wet signal only --------------------------
    {
        rg::Params open, closed;
        open.ch[0].freq = closed.ch[0].freq = static_cast<float> (posFor (500.0, true));
        open.ch[0].lpf = 1.0f; closed.ch[0].lpf = 0.0f;
        const double wetOpen   = toneLevel (render (open,   1500.0, 0.3), 2000.0);
        const double wetClosed = toneLevel (render (closed, 1500.0, 0.3), 2000.0);
        check (db (wetClosed / wetOpen) < -40.0, "LPF closed cuts the 2 kHz sum tone (dB)", db (wetClosed / wetOpen));

        open.ch[0].mix = closed.ch[0].mix = 0.0f;
        const double dryOpen   = toneLevel (render (open,   1500.0, 0.3), 1500.0);
        const double dryClosed = toneLevel (render (closed, 1500.0, 0.3), 1500.0);
        check (std::abs (db (dryClosed / dryOpen)) < 0.05, "LPF does not touch the dry signal (dB)", db (dryClosed / dryOpen));
    }

    // --- Dry path is unity at noon, with JFET colour at high level ------------
    {
        rg::Params p;
        p.ch[0].mix = 0.0f; p.ch[0].volume = 0.5f;
        const auto y = render (p, 440.0, 0.1);
        check (std::abs (db (toneLevel (y, 440.0) / 0.1)) < 0.25, "dry, VOLUME noon: unity gain (dB)", db (toneLevel (y, 440.0) / 0.1));

        const auto hot = render (p, 440.0, 1.5);
        const double h2 = toneLevel (hot, 880.0) / toneLevel (hot, 440.0);
        check (db (h2) > -40.0 && db (h2) < -10.0, "JFET stage: even harmonic on hot input (dB)", db (h2));
    }

    // --- Output stage clips near the rails ------------------------------------
    {
        rg::Params p;
        p.ch[0].mix = 0.0f; p.ch[0].volume = 1.0f;
        const auto y = render (p, 440.0, 2.0, 0.2);
        double peak = 0.0;
        for (double v : y) peak = std::max (peak, std::abs (v));
        check (peak < 8.0 && peak > 5.0, "output stage limits near the 9 V rails (V peak)", peak);
    }

    // --- LO range: tremolo-like, sample-accurate stability --------------------
    {
        rg::Params p;
        p.ch[0].rangeHi = false; p.ch[0].freq = static_cast<float> (posFor (2.0, false));
        const auto y = render (p, 440.0, 0.3, 1.0);
        // At 2 Hz, the amplitude envelope crosses zero 4 times per second.
        int lowBlocks = 0;
        const int block = static_cast<int> (fs / 200.0);
        for (size_t b = 0; b + static_cast<size_t> (block) < y.size(); b += static_cast<size_t> (block))
        {
            double pk = 0.0;
            for (int i = 0; i < block; ++i) pk = std::max (pk, std::abs (y[b + static_cast<size_t> (i)]));
            if (pk < 0.03) ++lowBlocks;
        }
        check (lowBlocks >= 3 && lowBlocks <= 30, "LO 2 Hz: amplitude dips through zero (5 ms blocks)", lowBlocks);
    }


    // --- Stereo: separate controls per side -----------------------------------
    {
        rg::Params p;
        p.ch[0].freq = static_cast<float> (posFor (100.0, true));
        p.ch[1].freq = static_cast<float> (posFor (250.0, true));
        std::vector<double> l, r;
        renderStereo (p, 1000.0, l, r);
        check (db (toneLevel (l, 1100.0) / toneLevel (l, 1250.0)) > 30.0, "stereo: left uses its own FREQ (100 Hz) (dB)", db (toneLevel (l, 1100.0) / toneLevel (l, 1250.0)));
        check (db (toneLevel (r, 1250.0) / toneLevel (r, 1100.0)) > 30.0, "stereo: right uses its own FREQ (250 Hz) (dB)", db (toneLevel (r, 1250.0) / toneLevel (r, 1100.0)));

        p.ch[1].mix = 0.0f;
        renderStereo (p, 1000.0, l, r);
        check (db (toneLevel (r, 1000.0) / 0.3) > -0.3 && toneLevel (r, 1250.0) < 1e-3, "stereo: right MIX dry while left stays wet", db (toneLevel (r, 1000.0) / 0.3));
        check (toneLevel (l, 1100.0) > 0.05, "  ...left still ring-modulated", toneLevel (l, 1100.0));

        p.link = true;
        renderStereo (p, 1000.0, l, r);
        check (db (toneLevel (r, 1100.0) / toneLevel (r, 1250.0)) > 30.0 && toneLevel (r, 1000.0) < 0.05,
               "LINK: right follows the left side's controls", db (toneLevel (r, 1100.0) / toneLevel (r, 1250.0)));
    }

    // --- Oscillator sync -------------------------------------------------------
    {
        rg::Params p;
        p.ch[0].freq = static_cast<float> (posFor (100.0, true));
        p.ch[1].freq = static_cast<float> (posFor (250.0, true));
        p.sync = rg::OscSync::lock;
        p.phaseDeg = 0.0f;
        std::vector<double> l, r;
        renderStereo (p, 440.0, l, r);
        check (db (toneLevel (r, 540.0) / toneLevel (r, 690.0)) > 30.0, "SYNC lock: right VCO runs at the left's frequency (dB)", db (toneLevel (r, 540.0) / toneLevel (r, 690.0)));
        check (correlation (l, r) > 0.999, "SYNC lock, 0 deg: left and right in phase (corr)", correlation (l, r));

        p.phaseDeg = 180.0f;
        renderStereo (p, 440.0, l, r);
        check (correlation (l, r) < -0.99, "SYNC lock, 180 deg: right carrier inverted (corr)", correlation (l, r));

        p.phaseDeg = 90.0f;
        renderStereo (p, 440.0, l, r);
        check (std::abs (correlation (l, r)) < 0.1, "SYNC lock, 90 deg: quadrature, uncorrelated (corr)", correlation (l, r));

        // LO-range 1 Hz at 180 deg: an auto-panner. Left and right envelopes alternate.
        p.ch[0].rangeHi = false;
        p.ch[0].freq = static_cast<float> (posFor (1.0, false));
        p.phaseDeg = 90.0f;   // sin vs cos: |sin| and |cos| peak alternately
        renderStereo (p, 440.0, l, r, 2.0);
        std::vector<double> el, er;
        const size_t blk = static_cast<size_t> (fs / 100.0);
        for (size_t b = 0; b + blk <= l.size(); b += blk)
        {
            double a = 0, c = 0;
            for (size_t i = b; i < b + blk; ++i) { a = std::max (a, std::abs (l[i])); c = std::max (c, std::abs (r[i])); }
            el.push_back (a);
            er.push_back (c);
        }
        double ml = 0, mr = 0;
        for (size_t i = 0; i < el.size(); ++i) { ml += el[i]; mr += er[i]; }
        ml /= (double) el.size(); mr /= (double) er.size();
        for (auto& v : el) v -= ml;
        for (auto& v : er) v -= mr;
        check (correlation (el, er) < -0.8, "SYNC lock, LO 1 Hz, 90 deg: envelopes alternate (corr)", correlation (el, er));

        // Free running with the same settings: the two VCOs drift apart independently.
        p = rg::Params {};
        p.ch[0].freq = p.ch[1].freq = static_cast<float> (posFor (100.0, true));
        renderStereo (p, 440.0, l, r, 3.0);
        check (correlation (l, r) < 0.99, "SYNC free: identical settings still drift apart (corr)", correlation (l, r));
    }


    // --- CV jack: the manual's example programs --------------------------------
    {
        using rg::JackPlug;
        const auto hiPos = [] (double hz) { return static_cast<float> (posFor (hz, true)); };
        // Frequency the knob position + CV puts the left VCO on (it is calibrated -0.4 %).
        const auto hzAt = [] (double pos) { return rg::oscFreqHz (pos, true) * 0.996; };

        // 1+6, expression pedal -> oscillator. Heel = knob, half way adds half a sweep.
        auto p = program ({ 1, 6 }, JackPlug::expression);
        p.ch[0].freq = 0.2f;
        p.exp = 0.0f;
        auto y = render (p, 1000.0, 0.3);
        check (toneLevelNear (y, 1000.0 + hzAt (0.2)) > 0.1, "P1 exp->osc: heel leaves FREQ where the knob is", toneLevelNear (y, 1000.0 + hzAt (0.2)));
        p.exp = 0.4f;
        y = render (p, 1000.0, 0.3);
        check (toneLevelNear (y, 1000.0 + hzAt (0.6)) > 0.1, "P1 exp->osc: pedal at 40 % adds 40 % of the sweep", toneLevelNear (y, 1000.0 + hzAt (0.6)));

        // 2+6, expression pedal -> filter: closed LPF opens with the pedal; the VCO stays put.
        p = program ({ 2, 6 }, JackPlug::expression);
        p.ch[0].freq = hiPos (500.0); p.ch[0].lpf = 0.0f; p.exp = 0.0f;
        const double closed = toneLevelNear (render (p, 1500.0, 0.3), 2000.0);
        p.exp = 1.0f;
        y = render (p, 1500.0, 0.3);
        const double opened = toneLevelNear (y, 2000.0);
        check (db (opened / closed) > 40.0, "P2 exp->LPF: toe opens the filter (dB)", db (opened / closed));
        check (toneLevelNear (y, 1000.0) > 0.1, "P2 exp->LPF: oscillator unaffected", toneLevelNear (y, 1000.0));

        // 1+2+6, expression pedal -> both.
        p = program ({ 1, 2, 6 }, JackPlug::expression);
        p.ch[0].freq = 0.0f; p.ch[0].lpf = 0.0f; p.exp = 0.5f;
        y = render (p, 1000.0, 0.3);
        check (toneLevelNear (y, 1000.0 + hzAt (0.5)) > 0.05, "P3 exp->both: oscillator moved and filter opened", toneLevelNear (y, 1000.0 + hzAt (0.5)));

        // Without REF (switch 6 open) the pedal has nothing across it: no effect.
        p = program ({ 1 }, JackPlug::expression);
        p.ch[0].freq = 0.2f; p.exp = 1.0f;
        y = render (p, 1000.0, 0.3);
        check (toneLevelNear (y, 1000.0 + hzAt (0.2)) > 0.1, "exp pedal without REF (6 off) does nothing", toneLevelNear (y, 1000.0 + hzAt (0.2)));

        // 1+5, tip CV -> oscillator, ring CV -> filter.
        p = program ({ 1, 5 }, JackPlug::cvTipRing);
        p.ch[0].freq = 0.0f; p.ch[0].lpf = 0.0f;
        y = renderJack (p, 1000.0, 0.3, [] (double) { return 0.5; }, [] (double) { return 1.0; });   // 2.5 V, 5 V
        check (toneLevelNear (y, 1000.0 + hzAt (0.5)) > 0.1, "P4 tip 2.5 V -> osc at half sweep, ring 5 V opens LPF", toneLevelNear (y, 1000.0 + hzAt (0.5)));

        // 3+4, tip outputs the oscillator, ring CV -> oscillator (a VCO).
        p = program ({ 3, 4 }, JackPlug::cvRingOnly);
        p.ch[0].freq = 0.0f;
        std::vector<double> tipOut;
        renderJack (p, 1000.0, 0.3, zero, [] (double) { return 0.5; }, &tipOut);
        check (toneLevelNear (tipOut, hzAt (0.5)) > 0.9, "P5 tip = OSC out at the frequency the ring CV sets", toneLevelNear (tipOut, hzAt (0.5)));

        // 3+5, tip outputs the oscillator, ring CV -> filter.
        p = program ({ 3, 5 }, JackPlug::cvRingOnly);
        p.ch[0].freq = hiPos (300.0); p.ch[0].lpf = 0.0f;
        std::vector<double> ringOut;
        y = renderJack (p, 1000.0, 0.3, zero, [] (double) { return 1.0; }, &tipOut, &ringOut);
        check (toneLevelNear (tipOut, 300.0 * 0.996) > 0.9 && toneLevelNear (y, 1300.0 * 0.996) > 0.05,
               "P6 tip = OSC out, ring CV opens the filter", toneLevelNear (y, 1300.0 * 0.996));
        check (std::abs (ringOut[1000] - 1.0) < 1e-9, "  ...ring out reads back the CV on it (V/5)", ringOut[1000]);

        // 3 + CV on tip: an external carrier replaces the oscillator.
        p = program ({ 3 }, JackPlug::cvTipOnly);
        p.ch[0].freq = hiPos (100.0);
        y = renderJack (p, 1000.0, 0.3, [] (double t) { return std::sin (rg::kTwoPi * 330.0 * t); }, zero);
        check (toneLevel (y, 1330.0) > 0.1 && toneLevel (y, 670.0) > 0.1 && toneLevelNear (y, 1100.0) < 1e-3,
               "external carrier on OSC: sidebands of the CV, not the VCO", toneLevel (y, 1330.0));

        // 3+6 with a tip-ring jumper: REF on OSC, the pedal becomes a low-pass filter.
        p = program ({ 3, 6 }, JackPlug::jumper);
        p.ch[0].freq = hiPos (100.0); p.ch[0].lpf = 1.0f;
        y = render (p, 1000.0, 0.3);
        check (std::abs (db (toneLevel (y, 1000.0) / 0.3) - db (1.25)) < 0.5 && toneLevelNear (y, 1100.0) < 1e-3,
               "REF -> OSC (jumper): no ring mod, input passes (dB)", db (toneLevel (y, 1000.0) / 0.3));
        p.ch[0].lpf = 0.0f;
        y = render (p, 1000.0, 0.3);
        check (db (toneLevel (y, 1000.0) / 0.3) < -30.0, "  ...and LPF filters it like a plain low-pass (dB)", db (toneLevel (y, 1000.0) / 0.3));

        // 1+3: OSC tied to its own CVO through the tip - the oscillator modulates itself.
        p = program ({ 1, 3 }, JackPlug::nothing);
        p.ch[0].freq = hiPos (200.0);
        y = render (p, 1000.0, 0.3);
        double peak = 0.0; bool fin = true;
        for (double v : y) { peak = std::max (peak, std::abs (v)); fin = fin && std::isfinite (v); }
        check (fin && peak > 0.05 && toneLevelNear (y, 1200.0 * 0.996) < 0.1, "OSC -> CVO self-modulation: stable, spectrum spread", toneLevelNear (y, 1200.0 * 0.996));

        // Nothing plugged in and no switches: the jack does nothing.
        p = program ({}, JackPlug::nothing);
        p.ch[0].freq = hiPos (100.0);
        y = render (p, 1000.0, 0.3);
        check (toneLevelNear (y, 1100.0) > 0.1, "all switches off: FREQ alone sets the oscillator", toneLevelNear (y, 1100.0));
    }

    // --- Robustness: random settings and loud noise stay finite ---------------
    {
        rg::RingModCore core;
        core.prepare (fs, 2);
        rg::Lcg rng;
        std::vector<double> l (512), r (512), tipCv (512), ringCv (512);
        double* chans[] = { l.data(), r.data() };
        double* cvChans[] = { tipCv.data(), ringCv.data() };
        bool finite = true;
        double peak = 0.0;
        for (int blockIndex = 0; blockIndex < 2000; ++blockIndex)
        {
            rg::Params p;
            for (auto& c : p.ch)
            {
                c.freq = static_cast<float> (0.5 + 0.5 * rng.next());
                c.lpf = static_cast<float> (0.5 + 0.5 * rng.next());
                c.mix = static_cast<float> (0.5 + 0.5 * rng.next());
                c.volume = static_cast<float> (0.5 + 0.5 * rng.next());
                c.rangeHi = rng.next() > 0.0;
                c.sine = rng.next() > 0.0;
            }
            p.exp = static_cast<float> (0.5 + 0.5 * rng.next());
            p.link = rng.next() > 0.5;
            p.sync = rng.next() > 0.0 ? rg::OscSync::lock : rg::OscSync::free;
            p.phaseDeg = static_cast<float> (180.0 + 180.0 * rng.next());
            p.jack = static_cast<rg::JackPlug> ((blockIndex / 7) % 6);
            for (auto& d : p.dip) d = rng.next() > 0.0;
            core.setParams (p);
            for (size_t i = 0; i < l.size(); ++i)
            {
                l[i] = 4.0 * rng.next(); r[i] = 4.0 * rng.next();
                tipCv[i] = 3.0 * rng.next(); ringCv[i] = 3.0 * rng.next();
            }
            core.process (chans, 2, cvChans, 512);
            for (size_t i = 0; i < l.size(); ++i)
            {
                finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]) && std::isfinite (tipCv[i]) && std::isfinite (ringCv[i]);
                peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            }
        }
        check (finite, "random settings + loud noise: all output finite", finite ? 1.0 : 0.0);
        check (peak < 9.0, "random settings + loud noise: bounded (V peak)", peak);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
