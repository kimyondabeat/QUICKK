#include "Modules.h"

using namespace juce;

// =====================================================================================
//  ParamSpec
// =====================================================================================
float ParamSpec::toNorm (float v) const
{
    if (isChoice()) return choices.size() > 1 ? jlimit (0.0f, 1.0f, v / (float) (choices.size() - 1)) : 0.0f;
    float n = jlimit (0.0f, 1.0f, (v - min) / (max - min));
    if (centre > min && centre < max)
    {
        float skew = std::log (0.5f) / std::log ((centre - min) / (max - min));
        n = std::pow (n, skew);
    }
    return n;
}

float ParamSpec::fromNorm (float n) const
{
    n = jlimit (0.0f, 1.0f, n);
    if (isChoice()) return (float) roundToInt (n * (float) (choices.size() - 1));
    if (centre > min && centre < max)
    {
        float skew = std::log (0.5f) / std::log ((centre - min) / (max - min));
        n = std::pow (n, 1.0f / skew);
    }
    return min + n * (max - min);
}

String ParamSpec::format (float v) const
{
    if (isChoice())
    {
        int i = jlimit (0, (int) choices.size() - 1, roundToInt (v));
        return choices[(size_t) i];
    }
    String u (unit);
    if (u == "Hz")
    {
        if (v >= 1000.0f) return String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz";
        if (decimals > 0 && v < 100.0f) return String (v, decimals) + " Hz";
        return String (roundToInt (v)) + " Hz";
    }
    if (u == "ms" && v >= 1000.0f) return String (v / 1000.0f, 2) + " s";
    if (u == ":1") return String (v, v < 10.0f ? 1 : 0) + ":1";
    if (u == "dB")
    {
        if (v <= min && min <= -59.0f) return "-inf";
        return (v > 0.04f ? "+" : "") + String (v, decimals) + " dB";
    }
    if (u == "%") return String (roundToInt (v)) + "%";
    if (u.isEmpty()) return String (v, decimals);
    return String (v, decimals) + " " + u;
}

// =====================================================================================
//  Module tables
// =====================================================================================
namespace
{
    const std::vector<const char*> kKeys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    std::vector<ParamSpec> eqParams()
    {
        static const char* names[8] = { "LOW CUT", "MUD", "BODY", "BOX", "PRESENCE", "HARSH", "AIR", "HIGH CUT" };
        (void) names;
        const float freq[8]  = { 80, 150, 250, 600, 2500, 5000, 12000, 18000 };
        const float gain[8]  = { 0, -2.0f, 0, -1.5f, 1.5f, 0, 2.0f, 0 };
        const float q[8]     = { 0.71f, 1.0f, 1.0f, 1.2f, 0.9f, 1.4f, 0.71f, 0.71f };
        const float shape[8] = { P::shLowCut, P::shBell, P::shBell, P::shBell, P::shBell, P::shBell, P::shHighShelf, P::shHighCut };
        const float dyn[8]   = { 0, 0, 0, -3.0f, 0, -4.0f, 0, 0 };
        const float thr[8]   = { -30, -30, -30, -26, -30, -30, -30, -30 };

        std::vector<ParamSpec> v;
        v.reserve (80);
        for (int b = 0; b < 8; ++b)
        {
            v.push_back ({ "FREQ",    20.0f, 20000.0f, freq[b], 1000.0f, "Hz", 0, {} });
            v.push_back ({ "GAIN",   -24.0f, 24.0f, gain[b], 0, "dB", 1, {} });
            v.push_back ({ "WIDTH",    0.1f, 18.0f, q[b], 1.0f, "", 2, {} });
            v.push_back ({ "SHAPE",     0, 6, shape[b], 0, "", 0, { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Tilt" } });
            v.push_back ({ "AUTO",   -24.0f, 24.0f, dyn[b], 0, "dB", 1, {} });
            v.push_back ({ "TRIGGER", -60.0f, 0.0f, thr[b], 0, "dB", 1, {} });
            v.push_back ({ "SPEED",     0.0f, 100.0f, 50.0f, 0, "%", 0, {} });
            v.push_back ({ "STEREO",    0, 2, 0, 0, "", 0, { "STEREO", "CENTER", "SIDES" } });
            v.push_back ({ "ON",        0, 1, 1, 0, "", 0, { "OFF", "ON" } });
        }
        v.push_back ({ "MIX",      0.0f, 100.0f, 100.0f, 0, "%", 0, {} });     // 72
        v.push_back ({ "OUTPUT", -24.0f, 24.0f, 0.0f, 0, "dB", 1, {} });       // 73
        v.push_back ({ "LISTEN",  -1.0f, 7.0f, -1.0f, 0, "", 0, {} });         // 74
        return v;
    }

    std::vector<ModuleInfo> buildInfos()
    {
        std::vector<ModuleInfo> m;
        m.push_back ({ ModType::Pitch, "Pitch Correction", "Pitch", {
            { "KEY",   0, 11, 1, 0, "", 0, kKeys },
            { "SCALE", 0, 1, 1, 0, "", 0, { "MAJOR", "MINOR" } },
            { "SPEED", 0, 400, 20, 50, "ms", 0, {} },
            { "TUNE",  0, 100, 100, 0, "%", 0, {} },
            { "FLOW",  0, 100, 30, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Gate, "Noise Gate", "Noise Gate", {
            { "NOISE REDUCTION", 0, 20, 12, 0, "dB", 1, {} },
            { "FADE",   5, 1000, 80, 150, "ms", 0, {} },
            { "ATTACK", 0.1f, 50, 2, 5, "ms", 1, {} } } });
        m.push_back ({ ModType::EQ, "EQ", "EQ", eqParams() });
        m.push_back ({ ModType::Comp, "Compressor", "Comp", {
            { "THRESHOLD", -60, 0, -18, 0, "dB", 1, {} },
            { "RATIO",     1, 20, 4, 4, ":1", 1, {} },
            { "ATTACK",    0.1f, 100, 12, 10, "ms", 1, {} },
            { "RELEASE",   10, 1000, 120, 150, "ms", 0, {} },
            { "GAIN",      -12, 24, 4.5f, 0, "dB", 1, {} } } });
        m.push_back ({ ModType::Comp2, "Comp 2", "Comp 2", {
            { "PEAK REDUCTION", 0, 100, 45, 0, "", 0, {} },
            { "GAIN",           0, 100, 50, 0, "", 0, {} },
            { "MIX",            0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::DeEss, "De-Esser", "De-Ess", {
            { "THRESHOLD", -60, 0, -28, 0, "dB", 1, {} },
            { "S-CUT",     0, 20, 6, 0, "dB", 1, {} },
            { "HP FREQ",   2000, 12000, 6000, 5000, "Hz", 0, {} },
            { "LP FREQ",   4000, 20000, 10000, 9000, "Hz", 0, {} } } });
        m.push_back ({ ModType::Sat, "Saturation", "Satur.", {
            { "MODE",  0, 2, 0, 0, "", 0, { "TAPE", "TUBE", "ANALOG" } },
            { "HEAT",  0, 100, 35, 0, "%", 0, {} },
            { "COLOR", -100, 100, 0, 0, "", 0, {} },
            { "BLEND", 0, 100, 40, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Exciter, "Exciter", "Exciter", {
            { "MID AIR",  0, 100, 30, 0, "", 0, {} },
            { "HIGH AIR", 0, 100, 45, 0, "", 0, {} },
            { "TRIM",     -12, 12, 0, 0, "dB", 1, {} } } });
        m.push_back ({ ModType::Limiter, "Limiter", "Limiter", {
            { "GAIN",    0, 24, 3, 0, "dB", 1, {} },
            { "CEILING", -12, 0, -1, 0, "dB", 1, {} },
            { "ATTACK",  0.1f, 10, 2, 2, "ms", 1, {} },
            { "RELEASE", 1, 1000, 80, 100, "ms", 0, {} } } });

        // ---- bus (index 0 = SEND, index 1 = mode)
        m.push_back ({ ModType::Reverb, "Reverb", "Reverb", {
            { "SEND", -60, 6, -14, -12, "dB", 1, {} },
            { "MODE", 0, 3, 1, 0, "", 0, { "ROOM", "HALL", "PLATE", "SPRING" } },
            { "DECAY", 0.2f, 10, 1.8f, 2, "s", 1, {} },
            { "SIZE", 0, 100, 70, 0, "%", 0, {} },
            { "PRE-DELAY", 0, 200, 20, 40, "ms", 0, {} },
            { "WIDTH", 0, 100, 100, 0, "%", 0, {} },
            { "LOW CUT", 20, 1000, 200, 200, "Hz", 0, {} },
            { "HIGH CUT", 1000, 20000, 9000, 6000, "Hz", 0, {} } } });
        m.push_back ({ ModType::Delay, "Delay", "Delay", {
            { "SEND", -60, 6, -20, -12, "dB", 1, {} },
            { "TIME", 0, 3, 0, 0, "", 0, { "1/4", "1/8", "1/8 DOT", "1/16" } },
            { "STEREO", 0, 1, 0, 0, "", 0, { "PING PONG", "STEREO" } },
            { "FEEDBACK", 0, 95, 30, 0, "%", 0, {} },
            { "WIDTH", 0, 100, 80, 0, "%", 0, {} },
            { "LOW CUT", 20, 2000, 250, 250, "Hz", 0, {} },
            { "HIGH CUT", 1000, 20000, 7000, 6000, "Hz", 0, {} },
            { "DUCKING", 0, 100, 20, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Doubler, "Doubler", "Doubler", {
            { "SEND", -60, 6, -12, -12, "dB", 1, {} },
            { "VOICES", 0, 1, 0, 0, "", 0, { "2 VOICES", "4 VOICES" } },
            { "WIDTH", 0, 100, 70, 0, "%", 0, {} },
            { "DETUNE", 0, 30, 8, 0, "ct", 0, {} },
            { "DELAY TIME", 5, 40, 18, 0, "ms", 0, {} },
            { "MODULATION", 0, 100, 25, 0, "%", 0, {} },
            { "TONE", -100, 100, 0, 0, "", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Oktav, "OKTAV", "OKTAV", {
            { "SEND", -60, 6, -10, -12, "dB", 1, {} },
            { "VOICES", 0, 2, 2, 0, "", 0, { "HIGH", "LOW", "HIGH + LOW" } },
            { "HIGH LEVEL", -24, 0, -6, 0, "dB", 1, {} },
            { "LOW LEVEL", -24, 0, -8, 0, "dB", 1, {} },
            { "FORMANT", -12, 12, 0, 0, "", 0, {} },
            { "GLIDE", 0, 200, 15, 0, "ms", 0, {} },
            { "WIDTH", 0, 100, 60, 0, "%", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Chorus, "Chorus", "Chorus", {
            { "SEND", -60, 6, -16, -12, "dB", 1, {} },
            { "MODE", 0, 2, 0, 0, "", 0, { "CLASSIC", "DIMENSION", "ENSEMBLE" } },
            { "RATE", 0.05f, 5, 0.8f, 1, "Hz", 2, {} },
            { "DEPTH", 0, 100, 40, 0, "%", 0, {} },
            { "DELAY", 1, 30, 12, 0, "ms", 0, {} },
            { "FEEDBACK", 0, 90, 10, 0, "%", 0, {} },
            { "WIDTH", 0, 100, 100, 0, "%", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Flanger, "Flanger", "Flanger", {
            { "SEND", -60, 6, -18, -12, "dB", 1, {} },
            { "MODE", 0, 2, 0, 0, "", 0, { "POSITIVE", "NEGATIVE", "THROUGH-ZERO" } },
            { "RATE", 0.02f, 5, 0.3f, 1, "Hz", 2, {} },
            { "DEPTH", 0, 100, 60, 0, "%", 0, {} },
            { "FEEDBACK", 0, 95, 50, 0, "%", 0, {} },
            { "MANUAL", 0.2f, 10, 2, 0, "ms", 1, {} },
            { "WIDTH", 0, 100, 80, 0, "%", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Phaser, "Phaser", "Phaser", {
            { "SEND", -60, 6, -18, -12, "dB", 1, {} },
            { "STAGES", 0, 3, 1, 0, "", 0, { "4 STAGES", "6 STAGES", "8 STAGES", "12 STAGES" } },
            { "RATE", 0.02f, 5, 0.5f, 1, "Hz", 2, {} },
            { "DEPTH", 0, 100, 70, 0, "%", 0, {} },
            { "FEEDBACK", 0, 90, 35, 0, "%", 0, {} },
            { "CENTER", 200, 5000, 1200, 1000, "Hz", 0, {} },
            { "WIDTH", 0, 100, 90, 0, "%", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        m.push_back ({ ModType::Filter, "Filter", "Filter", {
            { "SEND", -60, 6, -16, -12, "dB", 1, {} },
            { "TYPE", 0, 3, 0, 0, "", 0, { "LOW PASS", "HIGH PASS", "BAND PASS", "NOTCH" } },
            { "CUTOFF", 20, 20000, 2500, 1000, "Hz", 0, {} },
            { "RESONANCE", 0, 100, 30, 0, "%", 0, {} },
            { "DRIVE", 0, 100, 10, 0, "%", 0, {} },
            { "LFO RATE", 0.05f, 10, 1, 1, "Hz", 2, {} },
            { "LFO DEPTH", 0, 100, 0, 0, "%", 0, {} },
            { "MIX", 0, 100, 100, 0, "%", 0, {} } } });
        return m;
    }
}

const ModuleInfo& getInfo (ModType t)
{
    static const std::vector<ModuleInfo> infos = buildInfos();
    return infos[(size_t) jlimit (0, (int) infos.size() - 1, (int) t)];
}

// =====================================================================================
//  Slot
// =====================================================================================
Slot::Slot (ModType t, int uid) : type (t), id (uid)
{
    for (auto& m : meter) m.store (0.0f);
    resetToDefaults();
    dsp = createDSP (t);
}

Slot::~Slot() = default;

void Slot::resetToDefaults()
{
    const auto& inf = getInfo (type);
    for (size_t i = 0; i < p.size(); ++i)
        p[i].store (i < inf.params.size() ? inf.params[i].def : 0.0f);
}

// =====================================================================================
//  Biquad (RBJ cookbook)
// =====================================================================================
namespace qdsp
{
    static double clampF (double sr, double f) { return jlimit (10.0, sr * 0.49, f); }

    void Biquad::peak (double sr, double f, double q, double g)
    {
        double A = std::pow (10.0, g / 40.0), w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr;
        double al = std::sin (w) / (2 * q), c = std::cos (w);
        setCoefs (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void Biquad::lowShelf (double sr, double f, double q, double g)
    {
        double A = std::pow (10.0, g / 40.0), w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr;
        double c = std::cos (w), al = std::sin (w) / (2 * q), sA = 2 * std::sqrt (A) * al;
        setCoefs (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
                  (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
    }
    void Biquad::highShelf (double sr, double f, double q, double g)
    {
        double A = std::pow (10.0, g / 40.0), w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr;
        double c = std::cos (w), al = std::sin (w) / (2 * q), sA = 2 * std::sqrt (A) * al;
        setCoefs (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
                  (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
    }
    void Biquad::lowPass (double sr, double f, double q)
    {
        double w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void Biquad::highPass (double sr, double f, double q)
    {
        double w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void Biquad::bandPass (double sr, double f, double q)
    {
        double w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    void Biquad::notch (double sr, double f, double q)
    {
        double w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs (1, -2 * c, 1, 1 + al, -2 * c, 1 - al);
    }
    void Biquad::allPass (double sr, double f, double q)
    {
        double w = 2 * MathConstants<double>::pi * clampF (sr, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        setCoefs (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
    }
    double Biquad::magnitude (double sr, double f) const
    {
        double w = 2 * MathConstants<double>::pi * f / sr;
        std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2 * w);
        auto num = (double) b0 + (double) b1 * z1 + (double) b2 * z2;
        auto den = 1.0 + (double) a1 * z1 + (double) a2 * z2;
        return std::abs (num / den);
    }

    // ------------------------------------------------------------------ PitchDetector
    void PitchDetector::prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = sr > 60000 ? 4 : 2;
        dsr = sr / decim;
        maxLag = (int) (dsr / 70.0);     // lowest note ~70 Hz
        minLag = (int) (dsr / 1000.0);   // highest ~1 kHz
        size = maxLag * 2 + 16;
        hop = (int) (dsr * 0.006);       // new estimate every ~6 ms
        ring.assign ((size_t) size, 0.0f);
        frame.assign ((size_t) size, 0.0f);
        diff.assign ((size_t) maxLag + 2, 0.0f);
        reset();
    }
    void PitchDetector::reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        rpos = 0; sinceLast = 0; dcount = 0; acc = 0; frequency = 0; clarity = 0;
    }
    bool PitchDetector::push (float x)
    {
        acc += x;
        if (++dcount < decim) return false;
        float v = acc / (float) decim; acc = 0; dcount = 0;
        ring[(size_t) rpos] = v;
        rpos = (rpos + 1) % size;
        if (++sinceLast < hop) return false;
        sinceLast = 0;
        analyse();
        return true;
    }
    void PitchDetector::analyse()
    {
        for (int i = 0; i < size; ++i) frame[(size_t) i] = ring[(size_t) ((rpos + i) % size)];
        // level gate
        float energy = 0;
        for (int i = 0; i < size; ++i) energy += frame[(size_t) i] * frame[(size_t) i];
        if (energy / (float) size < 1.0e-6f) { frequency = 0; clarity = 0; return; }

        const int W = size - maxLag - 1;
        diff[0] = 1.0f;
        float running = 0;
        int best = -1;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            float d = 0;
            const float* a = frame.data();
            const float* b = frame.data() + tau;
            for (int i = 0; i < W; ++i) { float e = a[i] - b[i]; d += e * e; }
            running += d;
            diff[(size_t) tau] = running > 0 ? d * (float) tau / running : 1.0f;
        }
        const float threshold = 0.15f;
        for (int tau = std::max (2, minLag); tau < maxLag; ++tau)
        {
            if (diff[(size_t) tau] < threshold)
            {
                while (tau + 1 < maxLag && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0) { frequency = 0; clarity = 0; return; }
        // parabolic interpolation
        float s0 = diff[(size_t) best - 1], s1 = diff[(size_t) best], s2 = diff[(size_t) best + 1];
        float den = s0 + s2 - 2 * s1;
        float shift = std::abs (den) > 1.0e-9f ? 0.5f * (s0 - s2) / den : 0.0f;
        float lag = (float) best + jlimit (-1.0f, 1.0f, shift);
        frequency = (float) (dsr / lag);
        clarity = 1.0f - s1;
    }
}

// =====================================================================================
//  Insert modules
// =====================================================================================
namespace
{
    using namespace qdsp;

    // ------------------------------------------------------------------ Pitch correction
    struct PitchDSP : ModuleDSP
    {
        double sr = 44100;
        PitchDetector det;
        PitchShifter sh[2];
        float shiftSemis = 0, targetSemis = 0;
        int lastTarget = -1;
        float heldSamples = 0;

        void prepare (double s) override
        {
            sr = s; det.prepare (s);
            for (auto& x : sh) x.prepare (s, 22.0);
            reset();
        }
        void reset() override { det.reset(); for (auto& x : sh) x.reset(); shiftSemis = targetSemis = 0; lastTarget = -1; heldSamples = 0; }

        static int nearestInScale (float midi, int key, bool minor)
        {
            static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 };
            static const int minorS[7] = { 0, 2, 3, 5, 7, 8, 10 };
            const int* iv = minor ? minorS : major;
            int base = (int) std::floor (midi) - 12;
            float bestD = 1e9f; int best = (int) std::round (midi);
            for (int n = base; n <= base + 24; ++n)
            {
                int pc = ((n - key) % 12 + 12) % 12;
                bool in = false;
                for (int k = 0; k < 7; ++k) if (iv[k] == pc) in = true;
                if (! in) continue;
                float d = std::abs ((float) n - midi);
                if (d < bestD) { bestD = d; best = n; }
            }
            return best;
        }

        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int key = roundToInt (s.get (P::pKey));
            const bool minor = s.get (P::pScale) > 0.5f;
            const float speedMs = s.get (P::pSpeed);
            const float tune = s.get (P::pTune) / 100.0f;
            const float flow = s.get (P::pFlow) / 100.0f;

            float* L = buf.getWritePointer (0);
            float* R = buf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                if (det.push (0.5f * (L[i] + R[i])))
                {
                    if (det.frequency > 0)
                    {
                        float midi = 69.0f + 12.0f * std::log2 (det.frequency / 440.0f);
                        int tgt = nearestInScale (midi, key, minor);
                        float dev = (float) tgt - midi;                    // semitones to move
                        float tol = flow * 0.25f;                          // FLOW: leave small natural drift
                        float corr = std::abs (dev) <= tol ? 0.0f : dev - std::copysign (tol, dev);
                        targetSemis = corr * tune;
                        if (tgt != lastTarget) { heldSamples = 0; lastTarget = tgt; }
                        s.meter[0].store (midi);
                        s.meter[1].store ((midi - std::round (midi)) * 100.0f);
                        s.meter[2].store ((float) tgt);
                    }
                    else
                    {
                        targetSemis = 0; lastTarget = -1;
                        s.meter[0].store (-1.0f);
                    }
                }
                heldSamples += 1.0f;
                // SPEED: retune time; FLOW also relaxes long held notes
                float t = speedMs * (1.0f + (heldSamples > sr * 0.25 ? flow * 3.0f : 0.0f));
                float coef = t <= 0.5f ? 0.0f : std::exp (-1.0f / (t * 0.001f * (float) sr));
                shiftSemis = targetSemis + coef * (shiftSemis - targetSemis);
                float ratio = std::pow (2.0f, shiftSemis / 12.0f);
                L[i] = sh[0].process (L[i], ratio);
                R[i] = sh[1].process (R[i], ratio);
            }
        }
    };

    // ------------------------------------------------------------------ Noise gate (adaptive)
    struct GateDSP : ModuleDSP
    {
        double sr = 44100;
        Envelope env;
        float floorDb = -70, gain = 1, rise = 0;
        void prepare (double s) override { sr = s; reset(); }
        void reset() override { env.reset(); floorDb = -70; gain = 1; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float red = s.get (P::gReduction);
            const float fadeMs = s.get (P::gFade), attMs = s.get (P::gAttack);
            env.set (sr, 1.0, 30.0);
            const float riseDbPerSample = (float) (3.0 / sr);   // noise floor creeps up 3 dB/s
            const float aOpen = std::exp (-1.0f / (attMs * 0.001f * (float) sr));
            const float aClose = std::exp (-1.0f / (fadeMs * 0.001f * (float) sr));
            const float minGain = dbToGain (-red);
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            float gr = 0;
            for (int i = 0; i < n; ++i)
            {
                float lv = env.process (std::max (std::abs (L[i]), std::abs (R[i])));
                float db = gainToDb (lv);
                floorDb = db < floorDb ? db : std::min (floorDb + riseDbPerSample, -20.0f);
                // fully open 12 dB above the noise floor, fully reduced at the floor
                float open = jlimit (0.0f, 1.0f, (db - floorDb - 4.0f) / 8.0f);
                float target = minGain + (1.0f - minGain) * open;
                float a = target > gain ? aOpen : aClose;
                gain = target + a * (gain - target);
                L[i] *= gain; R[i] *= gain;
                gr = std::max (gr, -gainToDb (gain));
            }
            s.meter[0].store (gr);
        }
    };

    // ------------------------------------------------------------------ EQ (8 bands, dynamic, M/S)
    struct EqDSP : ModuleDSP
    {
        double sr = 44100;
        struct Band
        {
            Biquad f[2][2];       // [channel or M/S][section]
            Biquad det;
            Envelope env;
            float dynDb = 0;
            int sections = 1;
            float cache[9] {};
            bool valid = false;
        } band[8];
        Biquad listenF[2];
        int listenBand = -2;

        void prepare (double s) override { sr = s; reset(); }
        void reset() override
        {
            for (auto& b : band) { for (auto& c : b.f) for (auto& x : c) x.reset(); b.det.reset(); b.env.reset(); b.dynDb = 0; b.valid = false; }
            for (auto& l : listenF) l.reset();
        }

        static void design (Biquad& bq, int shape, double sr, double f, double q, double g, int section)
        {
            switch (shape)
            {
                case P::shBell:      bq.peak (sr, f, q, g); break;
                case P::shLowShelf:  bq.lowShelf (sr, f, std::min (q, 2.0), g); break;
                case P::shHighShelf: bq.highShelf (sr, f, std::min (q, 2.0), g); break;
                case P::shLowCut:    bq.highPass (sr, f, section == 0 ? q : 0.7071); break;
                case P::shHighCut:   bq.lowPass (sr, f, section == 0 ? q : 0.7071); break;
                case P::shNotch:     bq.notch (sr, f, q); break;
                case P::shTilt:      if (section == 0) bq.lowShelf (sr, f, 0.5, -g * 0.5); else bq.highShelf (sr, f, 0.5, g * 0.5); break;
                default: break;
            }
        }

        void updateBand (int b, const Slot& s)
        {
            auto& B = band[b];
            const int base = b * P::kBandStride;
            float v[9];
            for (int k = 0; k < 9; ++k) v[k] = s.get (base + k);
            const int shape = roundToInt (v[P::bShape]);
            const bool dyn = std::abs (v[P::bDyn]) > 0.05f && shape != P::shLowCut && shape != P::shHighCut && shape != P::shNotch;
            bool changed = ! B.valid;
            for (int k = 0; k < 9; ++k) if (v[k] != B.cache[k]) changed = true;
            if (! changed && ! dyn) return;
            for (int k = 0; k < 9; ++k) B.cache[k] = v[k];
            B.valid = true;
            B.sections = (shape == P::shLowCut || shape == P::shHighCut || shape == P::shTilt) ? 2 : 1;
            const double g = v[P::bGain] + (dyn ? B.dynDb : 0.0f);
            for (int c = 0; c < 2; ++c)
                for (int sec = 0; sec < B.sections; ++sec)
                    design (B.f[c][sec], shape, sr, v[P::bFreq], v[P::bQ], g, sec);
            B.det.bandPass (sr, v[P::bFreq], std::max (0.5f, v[P::bQ]));
            float sp = v[P::bSpeed] / 100.0f;
            B.env.set (sr, 30.0 - 29.0 * sp, 300.0 - 280.0 * sp);
        }

        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float mix = s.get (P::eqMix) / 100.0f;
            const float outG = dbToGain (s.get (P::eqOut));
            const int listen = roundToInt (s.get (P::eqListen));
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);

            if (listen != listenBand && listen >= 0)
            {
                const int base = listen * P::kBandStride;
                for (auto& l : listenF) l.bandPass (sr, s.get (base + P::bFreq), std::max (0.3f, s.get (base + P::bQ)));
            }
            listenBand = listen;

            for (int start = 0; start < n; start += 32)
            {
                const int len = std::min (32, n - start);
                bool on[8]; int shape[8], mode[8]; float dynAmt[8], thr[8];
                for (int b = 0; b < 8; ++b)
                {
                    updateBand (b, s);
                    const int base = b * P::kBandStride;
                    on[b] = s.get (base + P::bOn) > 0.5f;
                    shape[b] = roundToInt (s.get (base + P::bShape));
                    mode[b] = roundToInt (s.get (base + P::bStereo));
                    dynAmt[b] = s.get (base + P::bDyn);
                    thr[b] = s.get (base + P::bThr);
                }
                for (int i = start; i < start + len; ++i)
                {
                    float l = L[i], r = R[i];
                    const float dl = l, dr = r;
                    for (int b = 0; b < 8; ++b)
                    {
                        if (! on[b]) continue;
                        auto& B = band[b];
                        if (std::abs (dynAmt[b]) > 0.05f)
                        {
                            float sc = mode[b] == 0 ? 0.5f * (l + r) : mode[b] == 1 ? 0.5f * (l + r) : 0.5f * (l - r);
                            B.env.process (std::abs (B.det.process (sc)));
                        }
                        if (mode[b] == 0)
                        {
                            for (int sec = 0; sec < B.sections; ++sec) { l = B.f[0][sec].process (l); r = B.f[1][sec].process (r); }
                        }
                        else
                        {
                            float m = 0.5f * (l + r), sd = 0.5f * (l - r);
                            float& t = mode[b] == 1 ? m : sd;
                            for (int sec = 0; sec < B.sections; ++sec) t = B.f[0][sec].process (t);
                            l = m + sd; r = m - sd;
                        }
                    }
                    if (listen >= 0 && listen < 8)
                    {
                        l = listenF[0].process (dl); r = listenF[1].process (dr);
                    }
                    L[i] = (dl + mix * (l - dl)) * outG;
                    R[i] = (dr + mix * (r - dr)) * outG;
                }
                // dynamic gains for the next sub-block
                for (int b = 0; b < 8; ++b)
                {
                    if (std::abs (dynAmt[b]) <= 0.05f) { band[b].dynDb = 0; continue; }
                    float over = gainToDb (band[b].env.v * 1.41f) - thr[b];
                    band[b].dynDb = dynAmt[b] * jlimit (0.0f, 1.0f, over / 10.0f);
                }
            }
            float maxDyn = 0;
            for (auto& b : band) maxDyn = std::max (maxDyn, std::abs (b.dynDb));
            s.meter[0].store (maxDyn);
        }
    };

    // ------------------------------------------------------------------ Compressor
    struct CompDSP : ModuleDSP
    {
        double sr = 44100; float gr = 0;
        void prepare (double s) override { sr = s; gr = 0; }
        void reset() override { gr = 0; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float thr = s.get (P::cThr), ratio = std::max (1.0f, s.get (P::cRatio));
            const float aA = std::exp (-1.0f / (s.get (P::cAttack) * 0.001f * (float) sr));
            const float aR = std::exp (-1.0f / (s.get (P::cRelease) * 0.001f * (float) sr));
            const float makeup = s.get (P::cGain);
            const float knee = 6.0f;
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            float maxGr = 0;
            for (int i = 0; i < n; ++i)
            {
                float x = gainToDb (std::max (std::abs (L[i]), std::abs (R[i])));
                float over = x - thr, target;
                if (over <= -knee * 0.5f) target = 0;
                else if (over >= knee * 0.5f) target = over * (1.0f - 1.0f / ratio);
                else { float k = over + knee * 0.5f; target = (1.0f - 1.0f / ratio) * k * k / (2.0f * knee); }
                gr = target + (target > gr ? aA : aR) * (gr - target);
                float g = dbToGain (makeup - gr);
                L[i] *= g; R[i] *= g;
                maxGr = std::max (maxGr, gr);
            }
            s.meter[0].store (maxGr);
        }
    };

    // ------------------------------------------------------------------ Comp 2 (opto leveler)
    struct Comp2DSP : ModuleDSP
    {
        double sr = 44100; Envelope rms; float fast = 0, slow = 0;
        void prepare (double s) override { sr = s; reset(); }
        void reset() override { rms.reset(); fast = slow = 0; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float peak = s.get (P::oPeak);
            const float thr = -6.0f - peak * 0.44f;              // 0 -> -6 dB, 100 -> -50 dB
            const float makeup = (s.get (P::oGain) - 40.0f) * 0.4f;
            const float mix = s.get (P::oMix) / 100.0f;
            rms.set (sr, 5.0, 60.0);
            const float aAtt = std::exp (-1.0f / (0.010f * (float) sr));
            const float aFast = std::exp (-1.0f / (0.060f * (float) sr));
            const float aSlow = std::exp (-1.0f / (1.500f * (float) sr));
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            float maxGr = 0, outPk = 0;
            for (int i = 0; i < n; ++i)
            {
                float x = rms.process (std::max (std::abs (L[i]), std::abs (R[i])));
                float over = gainToDb (x) - thr;
                float target = over > 0 ? over * (1.0f - 1.0f / 3.0f) : 0.0f;
                fast = target + (target > fast ? aAtt : aFast) * (fast - target);
                slow = target + (target > slow ? aAtt : aSlow) * (slow - target);
                float gr = 0.5f * (fast + slow);
                float g = dbToGain (makeup - gr);
                float l = L[i], r = R[i];
                L[i] = l + mix * (l * g - l);
                R[i] = r + mix * (r * g - r);
                maxGr = std::max (maxGr, gr);
                outPk = std::max (outPk, std::max (std::abs (L[i]), std::abs (R[i])));
            }
            s.meter[0].store (maxGr);
            s.meter[1].store (outPk);
        }
    };

    // ------------------------------------------------------------------ De-esser (split band)
    struct DeEssDSP : ModuleDSP
    {
        double sr = 44100; Biquad scHp, scLp, split[2]; Envelope env; float g = 1;
        float cHp = -1, cLp = -1;
        void prepare (double s) override { sr = s; cHp = cLp = -1; reset(); }
        void reset() override { scHp.reset(); scLp.reset(); split[0].reset(); split[1].reset(); env.reset(); g = 1; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float hp = s.get (P::dHp), lp = std::max (s.get (P::dLp), hp + 500.0f);
            if (hp != cHp || lp != cLp)
            {
                cHp = hp; cLp = lp;
                scHp.highPass (sr, hp, 0.7071); scLp.lowPass (sr, lp, 0.7071);
                split[0].highPass (sr, hp, 0.7071); split[1].highPass (sr, hp, 0.7071);
            }
            const float thr = s.get (P::dThr), range = s.get (P::dRange);
            env.set (sr, 0.5, 40.0);
            const float aA = std::exp (-1.0f / (0.0008f * (float) sr)), aR = std::exp (-1.0f / (0.05f * (float) sr));
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            float maxRed = 0;
            for (int i = 0; i < n; ++i)
            {
                float sc = scLp.process (scHp.process (0.5f * (L[i] + R[i])));
                float lv = env.process (std::abs (sc));
                float over = gainToDb (lv * 1.41f) - thr;
                float red = over > 0 ? std::min (range, over * 0.8f) : 0.0f;
                float target = dbToGain (-red);
                g = target + (target < g ? aA : aR) * (g - target);
                float hl = split[0].process (L[i]), hr = split[1].process (R[i]);
                L[i] -= hl * (1.0f - g);
                R[i] -= hr * (1.0f - g);
                maxRed = std::max (maxRed, -gainToDb (g));
            }
            s.meter[0].store (maxRed);
        }
    };

    // ------------------------------------------------------------------ Saturation
    struct SatDSP : ModuleDSP
    {
        double sr = 44100; OnePole split[2]; float dc[2] {}, dcx[2] {};
        void prepare (double s) override { sr = s; for (auto& o : split) o.setLowPass (s, 1000.0); reset(); }
        void reset() override { for (auto& o : split) o.reset(); dc[0] = dc[1] = dcx[0] = dcx[1] = 0; }
        static float shape (int mode, float x)
        {
            switch (mode)
            {
                case 0: return std::tanh (x);                                               // tape
                case 1: return x >= 0 ? std::tanh (x * 1.15f) : std::tanh (x * 0.8f) * 1.1f; // tube (asymmetric)
                default:
                {
                    float y = jlimit (-1.5f, 1.5f, x);                                      // analog soft clip
                    return y - y * y * y / 6.75f;
                }
            }
        }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int mode = roundToInt (s.get (P::sMode));
            const float heat = s.get (P::sHeat) / 100.0f;
            const float drive = 1.0f + heat * heat * 24.0f;
            const float comp = 1.0f / shape (mode, drive * 0.25f) * 0.25f;   // keep loudness roughly even
            const float c = s.get (P::sColor) / 100.0f;
            const float gl = dbToGain (-c * 6.0f), gh = dbToGain (c * 6.0f);
            const float blend = s.get (P::sBlend) / 100.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = buf.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    float x = d[i];
                    float y = shape (mode, x * drive) * comp;
                    // DC blocker (the tube curve is asymmetric)
                    float yy = y - dcx[ch] + 0.995f * dc[ch]; dcx[ch] = y; dc[ch] = yy;
                    float lo = split[ch].lp (yy), hi = yy - lo;
                    y = lo * gl + hi * gh;
                    d[i] = x + blend * (y - x);
                }
            }
        }
    };

    // ------------------------------------------------------------------ Exciter (air)
    struct ExciterDSP : ModuleDSP
    {
        double sr = 44100; Biquad midHp[2], highHp[2], highShelf[2], midPeak[2]; float cMid = -1, cHigh = -1;
        void prepare (double s) override
        {
            sr = s;
            for (int c = 0; c < 2; ++c) { midHp[c].highPass (s, 3000, 0.7071); highHp[c].highPass (s, 9000, 0.7071); }
            cMid = cHigh = -1;
            reset();
        }
        void reset() override { for (int c = 0; c < 2; ++c) { midHp[c].reset(); highHp[c].reset(); highShelf[c].reset(); midPeak[c].reset(); } }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float mid = s.get (P::xMid) / 100.0f, high = s.get (P::xHigh) / 100.0f;
            if (mid != cMid || high != cHigh)
            {
                cMid = mid; cHigh = high;
                for (int c = 0; c < 2; ++c)
                {
                    midPeak[c].peak (sr, 5000, 0.6, mid * 5.0);
                    highShelf[c].highShelf (sr, 10000, 0.6, high * 8.0);
                }
            }
            const float trim = dbToGain (s.get (P::xTrim));
            for (int c = 0; c < 2; ++c)
            {
                float* d = buf.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    float x = d[i];
                    float m = midHp[c].process (x), h = highHp[c].process (x);
                    float harm = mid * 0.09f * std::tanh (m * 4.0f) + high * 0.1f * std::tanh (h * 5.0f);
                    float y = highShelf[c].process (midPeak[c].process (x)) + harm;
                    d[i] = y * trim;
                }
            }
        }
    };

    // ------------------------------------------------------------------ Limiter (look-ahead)
    struct LimiterDSP : ModuleDSP
    {
        double sr = 44100; DelayLine dl[2]; float g = 1;
        void prepare (double s) override { sr = s; for (auto& d : dl) d.prepare ((int) (s * 0.011) + 8); reset(); }
        void reset() override { for (auto& d : dl) d.reset(); g = 1; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const float in = dbToGain (s.get (P::lGain));
            const float ceil = dbToGain (s.get (P::lCeiling));
            const float la = std::max (1.0f, s.get (P::lAttack) * 0.001f * (float) sr);
            const float aA = std::exp (-1.0f / (la * 0.4f));
            const float aR = std::exp (-1.0f / (std::max (1.0f, s.get (P::lRelease)) * 0.001f * (float) sr));
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            float maxGr = 0, pkIn = 0, pkOut = 0;
            for (int i = 0; i < n; ++i)
            {
                float l = L[i] * in, r = R[i] * in;
                float pk = std::max (std::abs (l), std::abs (r));
                pkIn = std::max (pkIn, pk);
                float target = pk > ceil ? ceil / pk : 1.0f;
                g = target + (target < g ? aA : aR) * (g - target);
                dl[0].push (l); dl[1].push (r);
                float ol = dl[0].read (la) * g, orr = dl[1].read (la) * g;
                ol = jlimit (-ceil, ceil, ol); orr = jlimit (-ceil, ceil, orr);   // never over the ceiling
                L[i] = ol; R[i] = orr;
                pkOut = std::max (pkOut, std::max (std::abs (ol), std::abs (orr)));
                maxGr = std::max (maxGr, -gainToDb (g));
            }
            s.meter[0].store (maxGr);
            s.meter[1].store (pkIn);
            s.meter[2].store (pkOut);
        }
    };
}

std::unique_ptr<ModuleDSP> createBusDSP (ModType t);   // BusModules.cpp

std::unique_ptr<ModuleDSP> createDSP (ModType t)
{
    switch (t)
    {
        case ModType::Pitch:   return std::make_unique<PitchDSP>();
        case ModType::Gate:    return std::make_unique<GateDSP>();
        case ModType::EQ:      return std::make_unique<EqDSP>();
        case ModType::Comp:    return std::make_unique<CompDSP>();
        case ModType::Comp2:   return std::make_unique<Comp2DSP>();
        case ModType::DeEss:   return std::make_unique<DeEssDSP>();
        case ModType::Sat:     return std::make_unique<SatDSP>();
        case ModType::Exciter: return std::make_unique<ExciterDSP>();
        case ModType::Limiter: return std::make_unique<LimiterDSP>();
        default:               return createBusDSP (t);
    }
}

// =====================================================================================
//  EQ response for the editor
// =====================================================================================
double eqBandResponseDb (const Slot& s, int b, double f, double sr)
{
    const int base = b * P::kBandStride;
    if (s.get (base + P::bOn) < 0.5f) return 0.0;
    const int shape = roundToInt (s.get (base + P::bShape));
    const int sections = (shape == P::shLowCut || shape == P::shHighCut || shape == P::shTilt) ? 2 : 1;
    double mag = 1.0;
    for (int sec = 0; sec < sections; ++sec)
    {
        qdsp::Biquad bq;
        switch (shape)
        {
            case P::shBell:      bq.peak (sr, s.get (base + P::bFreq), s.get (base + P::bQ), s.get (base + P::bGain)); break;
            case P::shLowShelf:  bq.lowShelf (sr, s.get (base + P::bFreq), std::min (2.0f, s.get (base + P::bQ)), s.get (base + P::bGain)); break;
            case P::shHighShelf: bq.highShelf (sr, s.get (base + P::bFreq), std::min (2.0f, s.get (base + P::bQ)), s.get (base + P::bGain)); break;
            case P::shLowCut:    bq.highPass (sr, s.get (base + P::bFreq), sec == 0 ? s.get (base + P::bQ) : 0.7071); break;
            case P::shHighCut:   bq.lowPass (sr, s.get (base + P::bFreq), sec == 0 ? s.get (base + P::bQ) : 0.7071); break;
            case P::shNotch:     bq.notch (sr, s.get (base + P::bFreq), s.get (base + P::bQ)); break;
            case P::shTilt:      if (sec == 0) bq.lowShelf (sr, s.get (base + P::bFreq), 0.5, -s.get (base + P::bGain) * 0.5);
                                 else bq.highShelf (sr, s.get (base + P::bFreq), 0.5, s.get (base + P::bGain) * 0.5); break;
            default: break;
        }
        mag *= bq.magnitude (sr, f);
    }
    return 20.0 * std::log10 (std::max (1.0e-6, mag));
}
