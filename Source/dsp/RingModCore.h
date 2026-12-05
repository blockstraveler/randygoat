// RandyGoat ring modulator: circuit-level DSP model.
//
// Signal flow, following the block diagram and the board:
//
//   IN -> JFET buffer (Q2) -+---------------------------------------+-> MIX -> VOLUME -> output amp -> OUT
//                           |                                       |
//                           +-> 4-quadrant multiplier (AD633, MP1) -> 2nd-order OTA low-pass (LM13700)
//                                        ^
//                     VCO (sine, or a comparator square derived from it)
//
// The plugin is stereo: two complete circuits (see Voice and RingModCore below),
// sharing one CV jack whose six internal micro-switches route its tip and ring
// to the circuit (see CvJack), as in the pedal's Programmer's Reference Manual.
//
// This header has no JUCE dependency so it can be tested on its own. It runs at
// whatever rate it is prepared with; the plugin runs it oversampled.
// Internally, signals are in "volts": 1.0 full scale = 1 V, which is roughly
// a hot guitar pickup.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rg
{

constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

//==============================================================================
// Control laws: how knob positions map to physical values.

/** VCO range from the manual: LO = 0.5 - 45 Hz, HI = 18 - 2400 Hz, exponential sweep. */
inline double oscFreqHz (double pos, bool rangeHi) noexcept
{
    pos = std::clamp (pos, 0.0, 1.0);
    const double lo = rangeHi ? 18.0 : 0.5;
    const double hi = rangeHi ? 2400.0 : 45.0;
    return lo * std::pow (hi / lo, pos);
}

/** Low-pass cutoff. The manual gives no range; 60 Hz - 12 kHz exponential fits an OTA filter
    on a 9 V pedal and covers "tame the mess" through "wide open". */
constexpr double kLpfMinHz = 60.0;
constexpr double kLpfMaxHz = 12000.0;

inline double lpfFreqHz (double pos) noexcept
{
    pos = std::clamp (pos, 0.0, 1.0);
    return kLpfMinHz * std::pow (kLpfMaxHz / kLpfMinHz, pos);
}

/** VOLUME pot: audio-taper pot into a gain stage, unity at noon (as the manual says).
    An A taper sits at about 15 % at mid-rotation, so the stage gain is 1 / 0.15 = +16.5 dB. */
constexpr double kVolumeNoonTaper = 0.15;
constexpr double kVolumeMaxGain   = 1.0 / kVolumeNoonTaper;

inline double volumeGain (double pos) noexcept
{
    pos = std::clamp (pos, 0.0, 1.0);
    // (e^(k p) - 1) / (e^k - 1) is kVolumeNoonTaper at p = 0.5 when k = 2 ln(1/taper - 1).
    static const double k = 2.0 * std::log (1.0 / kVolumeNoonTaper - 1.0);
    const double taper = (std::exp (k * pos) - 1.0) / (std::exp (k) - 1.0);
    return taper * kVolumeMaxGain;
}

/** Control voltages are summed with their knob: 0 - 5 V sweeps the whole range
    (manual: "if both of these controls are set at minimum, the useful voltage
    range of the CV inputs is 0 to 5V"). The model measures CV in units of 5 V, so
    a CV of 1.0 adds one full knob sweep. The tolerated range is -10 V to +10 V. */
constexpr double kCvMax = 2.0;   // +/-10 V in units of 5 V

inline double sumKnobAndCv (double knobPos, double cv) noexcept
{
    return std::clamp (knobPos + std::clamp (cv, -kCvMax, kCvMax), 0.0, 1.0);
}

//==============================================================================
/** One side's controls: the pedal's knobs and switches. */
struct ChannelParams
{
    float freq    = 0.5f;   // FREQ knob, 0..1
    bool  rangeHi = true;   // LO/HI switch
    bool  sine    = true;   // SQ/SI switch
    float lpf     = 1.0f;   // LPF knob, 0..1
    float mix     = 1.0f;   // MIX knob, 0 = dry, 1 = wet
    float volume  = 0.5f;   // VOLUME knob, unity at 0.5
};

/** How the right oscillator relates to the left one. */
enum class OscSync { free = 0, lock };

/** What is plugged into the CV jack. In the plugin, CV in comes from the sidechain
    (left = tip, right = ring) and CV out goes to the optional "CV Out" bus. */
enum class JackPlug
{
    nothing = 0,   // nothing plugged in: tip and ring only carry what the pedal puts on them
    expression,    // expression pedal: ring = top of the pot, tip = wiper, sleeve = ground
    cvTipRing,     // CV in on tip and ring
    cvRingOnly,    // CV in on ring; tip free (e.g. to send OSC out)
    cvTipOnly,     // CV in on tip; ring free
    jumper         // a plug with tip and ring shorted together
};

/** The six micro-switches: 1-3 connect the tip, 4-6 the ring (manual, "Switch program"). */
enum DipSwitch { dipTipCvo = 0, dipTipCvf, dipTipOsc, dipRingCvo, dipRingCvf, dipRingRef, numDips };

struct Params
{
    ChannelParams ch[2];                  // [0] = left, [1] = right
    float    exp      = 0.0f;             // expression pedal position, 0 (heel) .. 1 (toe)
    JackPlug jack     = JackPlug::expression;
    bool     dip[numDips] = { true, false, false, false, false, true };   // expression pedal -> oscillator
    bool     link     = false;            // right side uses the left side's controls
    OscSync  sync     = OscSync::free;    // lock: right VCO follows the left VCO's frequency and phase
    float    phaseDeg = 90.0f;            // right VCO's phase offset from the left when locked
};

//==============================================================================
/** The CV jack and its switch bank, solved as a tiny circuit.

    Nodes: the jack's TIP and RING, and the circuit's CVO (oscillator frequency
    input), CVF (filter frequency input), OSC (oscillator output, which is also the
    multiplier's carrier input) and REF (a +5 V reference). Each closed switch joins
    two nodes; a jumper plug joins TIP and RING. Every group of joined nodes is one
    net, and its voltage is:
      - the average of its strong (low-impedance) drivers: REF, CV plugged into the
        jack, an expression pedal's wiper;
      - otherwise the oscillator, if OSC is on the net (its output impedance is high,
        so any strong driver overrides it: an external carrier, or REF for a plain
        low-pass filter);
      - otherwise 0 V.
    All voltages are in units of 5 V. */
class CvJack
{
public:
    enum Node { tip = 0, ring, cvo, cvf, osc, ref, numNodes };

    /** What the solver found for one sample. */
    struct State
    {
        double cvo = 0, cvf = 0;      // control voltages at the two inputs
        double tipOut = 0, ringOut = 0;
        bool   carrierOverridden = false;
        double carrier = 0;           // the multiplier's carrier when overridden
    };

    /** How the OSC node is being driven, for display. */
    enum class Carrier { internal, external, dc };

    void configure (const bool (&dip)[numDips], JackPlug plug) noexcept
    {
        for (int i = 0; i < numNodes; ++i) parent[i] = i;

        if (dip[dipTipCvo])  join (tip, cvo);
        if (dip[dipTipCvf])  join (tip, cvf);
        if (dip[dipTipOsc])  join (tip, osc);
        if (dip[dipRingCvo]) join (ring, cvo);
        if (dip[dipRingCvf]) join (ring, cvf);
        if (dip[dipRingRef]) join (ring, ref);
        if (plug == JackPlug::jumper) join (tip, ring);

        for (int i = 0; i < numNodes; ++i) net[i] = find (i);

        plugType   = plug;
        tipCvIn    = plug == JackPlug::cvTipRing || plug == JackPlug::cvTipOnly;
        ringCvIn   = plug == JackPlug::cvTipRing || plug == JackPlug::cvRingOnly;
        expression = plug == JackPlug::expression;

        // Classify the carrier for display.
        const int o = net[osc];
        const bool scOnOsc  = (tipCvIn && net[tip] == o) || (ringCvIn && net[ring] == o);
        const bool dcOnOsc  = net[ref] == o || (expression && net[tip] == o && net[tip] != net[ring]);
        carrierKind = scOnOsc ? Carrier::external : (dcOnOsc ? Carrier::dc : Carrier::internal);
    }

    Carrier getCarrierKind() const noexcept { return carrierKind; }

    /** oscOut: the internal oscillator's last output. scTip / scRing: CV on the
        sidechain. exp: expression pedal position. */
    State solve (double oscOut, double scTip, double scRing, double exp) const noexcept
    {
        double sum[numNodes] = {}, count[numNodes] = {};
        const auto drive = [&] (int node, double v) { sum[net[node]] += v; count[net[node]] += 1.0; };

        drive (ref, 1.0);   // +5 V
        if (tipCvIn)  drive (tip,  std::clamp (scTip,  -kCvMax, kCvMax));
        if (ringCvIn) drive (ring, std::clamp (scRing, -kCvMax, kCvMax));

        if (expression && net[tip] != net[ring])
        {
            // The pot sits across ring and sleeve; its wiper puts a fraction of the ring's voltage on the tip.
            const int r = net[ring];
            const double vRing = count[r] > 0 ? sum[r] / count[r] : 0.0;
            drive (tip, std::clamp (exp, 0.0, 1.0) * vRing);
        }

        const auto voltage = [&] (int node)
        {
            const int n = net[node];
            if (count[n] > 0) return sum[n] / count[n];
            return n == net[osc] ? oscOut : 0.0;
        };

        State st;
        st.cvo     = voltage (cvo);
        st.cvf     = voltage (cvf);
        st.tipOut  = voltage (tip);
        st.ringOut = voltage (ring);
        st.carrierOverridden = count[net[osc]] > 0;
        st.carrier = st.carrierOverridden ? voltage (osc) : oscOut;
        return st;
    }

private:
    int find (int i) noexcept { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; }
    void join (int a, int b) noexcept { parent[find (a)] = find (b); }

    int parent[numNodes] {}, net[numNodes] { 0, 1, 2, 3, 4, 5 };
    JackPlug plugType = JackPlug::nothing;
    bool tipCvIn = false, ringCvIn = false, expression = false;
    Carrier carrierKind = Carrier::internal;
};

//==============================================================================
// Small building blocks.

/** One-pole smoother, time constant in seconds. */
struct Smoother
{
    double value = 0.0, coeff = 1.0;

    void setTime (double seconds, double fs) noexcept
    {
        coeff = 1.0 - std::exp (-1.0 / (std::max (seconds, 1.0e-6) * fs));
    }
    void reset (double v) noexcept { value = v; }
    double next (double target) noexcept { value += coeff * (target - value); return value; }
};

/** First-order high-pass (coupling capacitor). */
struct DcBlocker
{
    double a = 0.0, x1 = 0.0, y1 = 0.0;

    void prepare (double cutoffHz, double fs) noexcept { a = std::exp (-kTwoPi * cutoffHz / fs); reset(); }
    void reset() noexcept { x1 = y1 = 0.0; }
    double process (double x) noexcept
    {
        const double y = x - x1 + a * y1;
        x1 = x;
        y1 = y;
        return y;
    }
};

/** Deterministic noise for the oscillator's drift (no std::random in the audio thread). */
struct Lcg
{
    uint32_t state = 0x1234567u;
    double next() noexcept   // uniform in [-1, 1)
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<double> (state >> 8) / 8388608.0 - 1.0;
    }
};

inline double polyBlep (double t, double dt) noexcept
{
    if (t < dt)       { t /= dt;               return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt;    return t * t + t + t + 1.0; }
    return 0.0;
}

//==============================================================================
/** The VCO. A low-distortion sine; the square is a comparator on that sine,
    with a band-limited edge and a little slew from the switching op-amp. */
class Vco
{
public:
    /** seed: this VCO's drift; tolerance: its calibration error (e.g. 0.004 = +0.4 %),
        as with two real oscillators built from 1 % parts. */
    void prepare (double sampleRate, uint32_t seed = 0x1234567u, double tolerance = 0.0) noexcept
    {
        fs = sampleRate;
        trim = 1.0 + tolerance;
        phase = 0.0;
        lastPhase = 0.0;
        lastInc = 0.0;
        noise.state = seed;
        driftLp = 0.0;
        driftCoeff = 1.0 - std::exp (-kTwoPi * 0.25 / fs);    // drift wanders below ~0.25 Hz
        slewCoeff  = 1.0 - std::exp (-kTwoPi * 30000.0 / fs); // comparator / op-amp slew
        pllCoeff   = 1.0 - std::exp (-1.0 / (0.015 * fs));    // phase lock settles in ~15 ms
        squareState = 0.0;
    }

    /** Free-running: renders this sample and advances by the frequency (plus drift). */
    void next (double freqHz, double& sineOut, double& squareOut) noexcept
    {
        // Analogue drift: about +/-0.3 % (5 cents), slowly wandering. Each VCO drifts on its own.
        driftLp += driftCoeff * (noise.next() * 60.0 - driftLp);
        const double drift = std::clamp (driftLp, -1.0, 1.0) * 0.003;
        step (std::min (freqHz * trim * (1.0 + drift) / fs, 0.45), sineOut, squareOut);
    }

    /** Locked to another VCO: runs at its rate, and pulls its own phase onto the
        master's phase plus an offset (0..1 of a cycle). A small phase-locked loop
        makes engaging the lock, or changing the offset, a glide rather than a jump. */
    void nextLocked (const Vco& master, double offset, double& sineOut, double& squareOut) noexcept
    {
        double err = master.lastPhase + offset - phase;
        err -= std::floor (err + 0.5);   // wrap into [-0.5, 0.5)
        step (std::clamp (master.lastInc + err * pllCoeff, -0.45, 0.45), sineOut, squareOut);
    }

    double getPhase() const noexcept { return phase; }

private:
    /** Renders the waveforms at the current phase, then advances by inc (cycles per sample). */
    void step (double inc, double& sineOut, double& squareOut) noexcept
    {
        const double s = std::sin (kTwoPi * phase);
        // A sine shaper is never perfect: about -56 dB of 2nd and 3rd harmonic.
        sineOut = s + 0.0016 * (2.0 * s * s - 1.0) - 0.0021 * (4.0 * s * s * s - 3.0 * s);

        const double dt = std::max (std::abs (inc), 1.0e-9);
        double sq = phase < 0.5 ? 1.0 : -1.0;
        sq += polyBlep (phase, dt);
        double t2 = phase + 0.5;
        if (t2 >= 1.0) t2 -= 1.0;
        sq -= polyBlep (t2, dt);
        squareState += slewCoeff * (sq - squareState);
        squareOut = squareState;

        lastPhase = phase;
        lastInc = inc;
        phase += inc;
        phase -= std::floor (phase);
    }

    double fs = 48000.0, phase = 0.0, trim = 1.0;
    double lastPhase = 0.0, lastInc = 0.0;
    double driftLp = 0.0, driftCoeff = 0.0;
    double slewCoeff = 1.0, squareState = 0.0, pllCoeff = 0.0;
    Lcg noise;
};

//==============================================================================
/** Second-order low-pass, the topology of a two-OTA state-variable filter,
    solved with trapezoidal integrators (zero-delay feedback). The OTA's
    limited input range is modelled as a soft limit on the filter input. */
class OtaLowPass
{
public:
    struct Coeffs { double a1 = 0, a2 = 0, a3 = 0; };

    static Coeffs makeCoeffs (double cutoffHz, double fs, double q) noexcept
    {
        cutoffHz = std::min (cutoffHz, 0.45 * fs);
        const double g = std::tan (kPi * cutoffHz / fs);
        const double k = 1.0 / q;
        Coeffs c;
        c.a1 = 1.0 / (1.0 + g * (g + k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
        return c;
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }

    double process (double x, const Coeffs& c) noexcept
    {
        // The OTA's differential input saturates; about 4 V at the filter input.
        constexpr double vsat = 4.0;
        const double v0 = vsat * std::tanh (x / vsat);

        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }

private:
    double ic1 = 0.0, ic2 = 0.0;
};

//==============================================================================
/** Discrete JFET gain stage. A square-law device with its bias off-centre gives
    gentle, asymmetric (even-harmonic) compression as the signal gets larger. */
inline double jfetStage (double x) noexcept
{
    constexpr double vs   = 2.5;    // signal scale where the curve bends
    constexpr double bias = 0.35;   // asymmetry
    static const double tb   = std::tanh (bias);
    static const double norm = 1.0 / (1.0 - tb * tb);   // unity small-signal gain
    return vs * (std::tanh (x / vs + bias) - tb) * norm;
}

/** Output op-amp (TL072 on +/-9 V from the 7660 charge pump): clean until
    near the rails, then a hard-ish knee. */
inline double outputStage (double x) noexcept
{
    constexpr double rail = 7.5;
    const double r = x / rail;
    const double r4 = r * r * r * r;
    return x / std::sqrt (std::sqrt (1.0 + r4));
}

/** AD633 multiplier with the bleedthrough the manual mentions: small offsets on
    each input let a little of each original signal through, and the output
    saturates near the supply. */
inline double multiplier (double x, double carrier) noexcept
{
    constexpr double xOffset = 0.0015;  // carrier feedthrough ~ -56 dB
    constexpr double cOffset = 0.004;   // signal feedthrough  ~ -48 dB
    constexpr double scale   = 1.25;    // wet make-up gain after the multiplier
    constexpr double vmax    = 10.0;
    const double w = scale * (x + xOffset) * (carrier + cOffset);
    return vmax * std::tanh (w / vmax);
}

//==============================================================================
/** One side of the stereo pedal: a complete pedal circuit with its own VCO. */
class Voice
{
public:
    void prepare (double sampleRate, uint32_t seed, double tolerance)
    {
        fs = sampleRate;
        vco.prepare (fs, seed, tolerance);
        inputCoupling.prepare (3.0, fs);   // input coupling capacitor
        jfetDc.prepare (8.0, fs);          // drain coupling capacitor
        outputCoupling.prepare (4.0, fs);  // output coupling capacitor
        filter.reset();

        freqPos.setTime (0.03, fs);
        lpfPos .setTime (0.03, fs);
        mix    .setTime (0.02, fs);
        vol    .setTime (0.02, fs);
        shape  .setTime (0.004, fs);
        primed = false;
    }

    /** Sets this block's knob and switch targets. */
    void setTargets (const ChannelParams& p) noexcept
    {
        const double lo = p.rangeHi ? 18.0 : 0.5;
        const double hi = p.rangeHi ? 2400.0 : 45.0;
        lnLo   = std::log (lo);
        lnSpan = std::log (hi / lo);

        tFreq  = std::clamp (static_cast<double> (p.freq), 0.0, 1.0);
        tLpf   = std::clamp (static_cast<double> (p.lpf), 0.0, 1.0);
        tMix   = std::clamp (static_cast<double> (p.mix), 0.0, 1.0);
        tVol   = volumeGain (p.volume);
        tShape = p.sine ? 1.0 : 0.0;

        if (! primed)
        {
            freqPos.reset (tFreq);
            lpfPos .reset (tLpf);
            mix    .reset (tMix);
            vol    .reset (tVol);
            shape  .reset (tShape);
            primed = true;
        }
    }

    /** Advances the controls and the VCO by one sample. cvo / cvf are the control
        voltages (units of 5 V) summed with FREQ and LPF. With a master, the VCO is
        phase-locked to it and runs at its rate. */
    void tick (const Voice* master, double phaseOffset, double cvo, double cvf) noexcept
    {
        double sine = 0.0, square = 0.0;
        if (master != nullptr)
        {
            freqHz = master->freqHz;
            freqPos.next (tFreq);
            vco.nextLocked (master->vco, phaseOffset, sine, square);
        }
        else
        {
            const double pos = sumKnobAndCv (freqPos.next (tFreq), cvo);
            freqHz = std::exp (lnLo + pos * lnSpan);
            vco.next (freqHz, sine, square);
        }

        const double sh = shape.next (tShape);
        carrier = sh * sine + (1.0 - sh) * square;

        lpfHz  = lpfFreqHz (sumKnobAndCv (lpfPos.next (tLpf), cvf));
        coeffs = OtaLowPass::makeCoeffs (lpfHz, fs, kFilterQ);
        curMix = mix.next (tMix);
        curVol = vol.next (tVol);
    }

    /** The oscillator's output this sample (the selected waveform), as on the OSC pin. */
    double getOscOut() const noexcept { return carrier; }

    /** The audio path for one sample, using the state from tick(). */
    double process (double in, double carrierIn) noexcept
    {
        const double buffered = jfetDc.process (jfetStage (inputCoupling.process (in)));
        const double wet      = filter.process (multiplier (buffered, carrierIn), coeffs);
        const double mixed    = buffered * (1.0 - curMix) + wet * curMix;
        return outputCoupling.process (outputStage (mixed * curVol));
    }

    double getOscHz() const noexcept { return freqHz; }
    double getLpfHz() const noexcept { return lpfHz; }

    static constexpr double kFilterQ = 0.75;

private:
    double fs = 48000.0;
    Vco vco;
    DcBlocker inputCoupling, jfetDc, outputCoupling;
    OtaLowPass filter;
    Smoother freqPos, lpfPos, mix, vol, shape;
    double lnLo = 0, lnSpan = 0;
    double tFreq = 0, tLpf = 0, tMix = 0, tVol = 0, tShape = 0;
    double freqHz = 100.0, lpfHz = 1000.0;
    double carrier = 0, curMix = 0, curVol = 0;
    OtaLowPass::Coeffs coeffs;
    bool primed = false;
};

//==============================================================================
/** The stereo pedal: two complete circuits, left and right, each with its own
    controls and VCO. LINK makes the right side use the left side's controls;
    OSC SYNC (lock) makes the right VCO follow the left one in frequency, at a
    chosen phase offset. A mono instance runs the left side only.

    The CV jack is shared: its CVO and CVF voltages reach both sides, and a carrier
    forced onto OSC (external, or REF for filter-only use) feeds both multipliers.
    The OSC pin carries the left oscillator. */
class RingModCore
{
public:
    void prepare (double sampleRate, int /*numChannels*/)
    {
        fs = sampleRate;
        // Two VCOs never match: each drifts on its own and is calibrated slightly off.
        // Free-running at the same setting they beat slowly against each other.
        voices[0].prepare (fs, 0x1234567u, -0.004);
        voices[1].prepare (fs, 0x89abcdeu, +0.004);
        expSmooth.setTime (0.02, fs);
        expPrimed = false;
        lastOsc = 0.0;
    }

    void setParams (const Params& p) noexcept
    {
        params = p;
        voices[0].setTargets (p.ch[0]);
        voices[1].setTargets (p.link ? p.ch[0] : p.ch[1]);
        jack.configure (p.dip, p.jack);
        if (! expPrimed) { expSmooth.reset (p.exp); expPrimed = true; }
    }

    double getOscHz (int ch) const noexcept { return voices[ch & 1].getOscHz(); }
    double getLpfHz (int ch) const noexcept { return voices[ch & 1].getLpfHz(); }
    CvJack::Carrier getCarrierKind() const noexcept { return jack.getCarrierKind(); }

    /** In-place processing. audio: 1 (left only) or 2 channels.
        cv: nullptr, or 2 channels (tip, ring) holding the sidechain CV in, which
        are replaced by what is on the jack's tip and ring (the CV out). */
    template <typename Sample>
    void process (Sample* const* audio, int numChannels, Sample* const* cv, int numSamples) noexcept
    {
        const bool stereo  = numChannels > 1;
        const bool locked  = params.sync == OscSync::lock;
        const double offset = static_cast<double> (params.phaseDeg) / 360.0;
        const double expTarget = static_cast<double> (params.exp);

        for (int i = 0; i < numSamples; ++i)
        {
            const double scTip  = cv != nullptr ? static_cast<double> (cv[0][i]) : 0.0;
            const double scRing = cv != nullptr ? static_cast<double> (cv[1][i]) : 0.0;

            // The jack sees the oscillator's previous output: a one-sample delay
            // around any loop through OSC (e.g. OSC patched to its own CVO).
            const auto st = jack.solve (lastOsc, scTip, scRing, expSmooth.next (expTarget));

            voices[0].tick (nullptr, 0.0, st.cvo, st.cvf);
            lastOsc = voices[0].getOscOut();
            const double c0 = st.carrierOverridden ? st.carrier : lastOsc;
            audio[0][i] = static_cast<Sample> (voices[0].process (static_cast<double> (audio[0][i]), c0));

            if (stereo)
            {
                voices[1].tick (locked ? &voices[0] : nullptr, offset, st.cvo, st.cvf);
                const double c1 = st.carrierOverridden ? st.carrier : voices[1].getOscOut();
                audio[1][i] = static_cast<Sample> (voices[1].process (static_cast<double> (audio[1][i]), c1));
            }

            if (cv != nullptr)
            {
                cv[0][i] = static_cast<Sample> (st.tipOut);
                cv[1][i] = static_cast<Sample> (st.ringOut);
            }
        }
    }

    template <typename Sample>
    void process (Sample* const* audio, int numChannels, int numSamples) noexcept
    {
        process (audio, numChannels, static_cast<Sample* const*> (nullptr), numSamples);
    }

    double getSampleRate() const noexcept { return fs; }

private:
    double fs = 48000.0;
    Params params;
    Voice voices[2];
    CvJack jack;
    Smoother expSmooth;
    bool expPrimed = false;
    double lastOsc = 0.0;
};

} // namespace rg
