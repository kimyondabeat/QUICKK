#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <complex>
#include <atomic>
#include <memory>
#include <vector>

// =====================================================================================
//  QUICKK modules: every effect is a "module". A Slot is one instance of a module in the
//  insert chain or on the FX bus. Its parameters live in plain atomics so the editor can
//  change them while the audio thread reads them.
// =====================================================================================

enum class ModType : int
{
    // inserts
    Pitch = 0, Gate, EQ, Comp, Comp2, DeEss, Sat, Exciter, Limiter,
    // FX bus
    Reverb, Delay, Doubler, Oktav, Chorus, Flanger, Phaser, Filter,
    NumTypes
};

constexpr int kNumInsertTypes = 9;
constexpr int kNumBusTypes    = 8;
constexpr int kMaxParams      = 80;
constexpr int kMaxBlock       = 512;   // every module is fed blocks of at most this many samples

inline bool isBusType (ModType t) { return (int) t >= (int) ModType::Reverb; }

struct ParamSpec
{
    const char* label;
    float min, max, def;
    float centre;               // skew centre for knobs (0 = linear)
    const char* unit;           // "dB", "ms", "Hz", "%", "s", "ct", ":1", "" ...
    int decimals;
    std::vector<const char*> choices;   // non-empty = a choice parameter (value is the index)

    bool isChoice() const { return ! choices.empty(); }
    float toNorm (float v) const;
    float fromNorm (float n) const;
    juce::String format (float v) const;
};

struct ModuleInfo
{
    ModType type;
    const char* name;       // "Compressor"
    const char* shortName;  // "Comp"
    std::vector<ParamSpec> params;
};

const ModuleInfo& getInfo (ModType t);

// ---------------------------------------------------------------- parameter indices
namespace P
{
    // Pitch correction
    enum { pKey = 0, pScale, pSpeed, pTune, pFlow };
    // Noise gate
    enum { gReduction = 0, gFade, gAttack };
    // EQ: 8 bands x 9 values, then globals
    enum { bFreq = 0, bGain, bQ, bShape, bDyn, bThr, bSpeed, bStereo, bOn, kBandStride = 9 };
    enum { eqMix = 72, eqOut = 73, eqListen = 74 };
    enum EqShape { shBell = 0, shLowShelf, shHighShelf, shLowCut, shHighCut, shNotch, shTilt };
    // Compressor
    enum { cThr = 0, cRatio, cAttack, cRelease, cGain };
    // Comp 2 (opto)
    enum { oPeak = 0, oGain, oMix };
    // De-esser
    enum { dThr = 0, dRange, dHp, dLp };
    // Saturation
    enum { sMode = 0, sHeat, sColor, sBlend };
    // Exciter
    enum { xMid = 0, xHigh, xTrim };
    // Limiter
    enum { lGain = 0, lCeiling, lAttack, lRelease };
    // Bus: index 0 is always the send level, 1 is the mode
    enum { send = 0, mode = 1 };
    enum { rvDecay = 2, rvSize, rvPre, rvWidth, rvLowCut, rvHighCut };
    enum { dlStereo = 2, dlFeedback, dlWidth, dlLowCut, dlHighCut, dlDuck };
    enum { dbWidth = 2, dbDetune, dbTime, dbMod, dbTone, dbMix };
    enum { okHigh = 2, okLow, okFormant, okGlide, okWidth, okMix };
    enum { chRate = 2, chDepth, chDelay, chFeedback, chWidth, chMix };
    enum { flRate = 2, flDepth, flFeedback, flManual, flWidth, flMix };
    enum { phRate = 2, phDepth, phFeedback, phCenter, phWidth, phMix };
    enum { fiCutoff = 2, fiRes, fiDrive, fiLfoRate, fiLfoDepth, fiMix };
}

// ---------------------------------------------------------------- slot
struct ModuleDSP;

struct Slot
{
    Slot (ModType t, int uid);
    ~Slot();

    ModType type;
    int id;
    std::atomic<bool> on { true };
    std::array<std::atomic<float>, kMaxParams> p;
    std::array<std::atomic<float>, 4> meter;   // live values for the editor (GR, detected note...)
    std::unique_ptr<ModuleDSP> dsp;

    float get (int i) const { return p[(size_t) i].load (std::memory_order_relaxed); }
    void  set (int i, float v) { p[(size_t) i].store (v, std::memory_order_relaxed); }
    void  resetToDefaults();
    const ModuleInfo& info() const { return getInfo (type); }
};

struct ProcessInfo
{
    double sampleRate = 44100.0;
    double bpm = 120.0;
};

struct ModuleDSP
{
    virtual ~ModuleDSP() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() {}
    // buf has 2 channels and <= kMaxBlock samples.
    virtual void process (juce::AudioBuffer<float>& buf, int numSamples, Slot& s, const ProcessInfo& info) = 0;
};

std::unique_ptr<ModuleDSP> createDSP (ModType t);

// ---------------------------------------------------------------- shared DSP helpers
namespace qdsp
{
    inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
    inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1 = 0, z2 = 0;
        inline float process (float x)
        {
            float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0; }
        void setCoefs (double B0, double B1, double B2, double A0, double A1, double A2)
        {
            b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
            a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
        }
        // RBJ cookbook
        void peak (double sr, double f, double q, double gainDb);
        void lowShelf (double sr, double f, double q, double gainDb);
        void highShelf (double sr, double f, double q, double gainDb);
        void lowPass (double sr, double f, double q);
        void highPass (double sr, double f, double q);
        void bandPass (double sr, double f, double q);
        void notch (double sr, double f, double q);
        void allPass (double sr, double f, double q);
        // magnitude response (for the editor)
        double magnitude (double sr, double f) const;
    };

    struct OnePole
    {
        float a = 0, z = 0;
        void setLowPass (double sr, double f) { a = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * f / sr); }
        inline float lp (float x) { z = x + a * (z - x); return z; }
        inline float hp (float x) { return x - lp (x); }
        void reset() { z = 0; }
    };

    // attack/release envelope follower working on a positive level
    struct Envelope
    {
        float att = 0, rel = 0, v = 0;
        void set (double sr, double attackMs, double releaseMs)
        {
            att = (float) std::exp (-1.0 / (std::max (0.01, attackMs) * 0.001 * sr));
            rel = (float) std::exp (-1.0 / (std::max (0.01, releaseMs) * 0.001 * sr));
        }
        inline float process (float x) { v = x + (x > v ? att : rel) * (v - x); return v; }
        void reset() { v = 0; }
    };

    struct DelayLine
    {
        std::vector<float> buf;
        int w = 0, mask = 0;
        void prepare (int maxSamples)
        {
            int n = 1; while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
        inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
        // delay in samples (>= 1), linear interpolation
        inline float read (float d) const
        {
            float rp = (float) w - d;
            while (rp < 0) rp += (float) (mask + 1);
            int i0 = (int) rp; float fr = rp - (float) i0;
            float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
            return a + fr * (b - a);
        }
    };

    // Delay-line pitch shifter (two crossfaded taps). ratio 0.5 .. 2.
    struct PitchShifter
    {
        DelayLine line;
        float phase = 0, window = 1000;
        void prepare (double sr, double windowMs)
        {
            window = (float) (windowMs * 0.001 * sr);
            line.prepare ((int) window * 2 + 8);
            phase = 0;
        }
        void reset() { line.reset(); phase = 0; }
        inline float process (float x, float ratio)
        {
            line.push (x);
            phase += (1.0f - ratio) / window;
            phase -= std::floor (phase);
            float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
            float g1 = std::sin (juce::MathConstants<float>::pi * phase);
            float g2 = std::sin (juce::MathConstants<float>::pi * p2);
            return line.read (1.0f + phase * window) * g1 + line.read (1.0f + p2 * window) * g2;
        }
    };

    // YIN pitch detector, works on a decimated mono signal.
    struct PitchDetector
    {
        void prepare (double sampleRate);
        void reset();
        // push one input sample; returns true when a new estimate is ready
        bool push (float x);
        float frequency = 0;     // 0 = unvoiced
        float clarity = 0;
    private:
        double sr = 44100, dsr = 22050;
        int decim = 2, dcount = 0;
        float acc = 0;
        std::vector<float> ring, frame, diff;
        int rpos = 0, sinceLast = 0, hop = 128, size = 1024, maxLag = 400, minLag = 20;
        void analyse();
    };
}

// EQ response for the editor (dB at frequency f) for one band's parameters.
double eqBandResponseDb (const Slot& s, int band, double f, double sr = 48000.0);
