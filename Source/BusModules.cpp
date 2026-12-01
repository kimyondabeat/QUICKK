#include "Modules.h"

using namespace juce;
using namespace qdsp;

// Every FX-bus module receives the send signal and returns the effect (its own MIX blends
// the dry send back in). The processor adds the result to the main signal.

namespace
{
    inline void applyWidth (float& l, float& r, float width)
    {
        float m = 0.5f * (l + r), s = 0.5f * (l - r) * width;
        l = m + s; r = m - s;
    }

    // ------------------------------------------------------------------ Reverb
    struct ReverbDSP : ModuleDSP
    {
        double sr = 44100; juce::Reverb rv; DelayLine pre[2]; Biquad lc[2], hc[2];
        float cache[8] {}; bool valid = false;
        void prepare (double s) override
        {
            sr = s; rv.setSampleRate (s);
            for (auto& d : pre) d.prepare ((int) (s * 0.21) + 8);
            valid = false; reset();
        }
        void reset() override { rv.reset(); for (int c = 0; c < 2; ++c) { pre[c].reset(); lc[c].reset(); hc[c].reset(); } }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            float v[8]; for (int k = 0; k < 8; ++k) v[k] = s.get (k);
            bool changed = ! valid; for (int k = 1; k < 8; ++k) if (v[k] != cache[k]) changed = true;
            if (changed)
            {
                valid = true; for (int k = 0; k < 8; ++k) cache[k] = v[k];
                const int mode = roundToInt (v[P::mode]);
                const float damp[4] = { 0.55f, 0.35f, 0.12f, 0.05f };
                const float sizeMul[4] = { 0.75f, 1.0f, 0.9f, 0.6f };
                juce::Reverb::Parameters p;
                float decay = v[P::rvDecay], size = v[P::rvSize] / 100.0f;
                p.roomSize = jlimit (0.05f, 0.98f, (0.35f + 0.065f * decay) * (0.6f + 0.4f * size) * sizeMul[mode] + 0.05f);
                p.damping = damp[mode];
                p.wetLevel = 1.0f; p.dryLevel = 0.0f;
                p.width = v[P::rvWidth] / 100.0f;
                p.freezeMode = 0;
                rv.setParameters (p);
                for (int c = 0; c < 2; ++c) { lc[c].highPass (sr, v[P::rvLowCut], 0.7071); hc[c].lowPass (sr, v[P::rvHighCut], 0.7071); }
            }
            const float preS = std::max (1.0f, v[P::rvPre] * 0.001f * (float) sr);
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                pre[0].push (L[i]); pre[1].push (R[i]);
                L[i] = pre[0].read (preS); R[i] = pre[1].read (preS);
            }
            rv.processStereo (L, R, n);
            for (int i = 0; i < n; ++i)
            {
                L[i] = hc[0].process (lc[0].process (L[i])) * 0.7f;
                R[i] = hc[1].process (lc[1].process (R[i])) * 0.7f;
            }
        }
    };

    // ------------------------------------------------------------------ Delay (tempo synced)
    struct DelayDSP : ModuleDSP
    {
        double sr = 44100; DelayLine d[2]; OnePole lcF[2], hcF[2]; Envelope duckEnv;
        void prepare (double s) override { sr = s; for (auto& x : d) x.prepare ((int) (s * 2.1)); reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { d[c].reset(); lcF[c].reset(); hcF[c].reset(); } duckEnv.reset(); }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo& info) override
        {
            const double quarter = 60.0 / jlimit (40.0, 240.0, info.bpm);
            const double mult[4] = { 1.0, 0.5, 0.75, 0.25 };
            const float dt = (float) jlimit (2.0, sr * 2.0, quarter * mult[jlimit (0, 3, roundToInt (s.get (P::mode)))] * sr);
            const bool ping = s.get (P::dlStereo) < 0.5f;
            const float fb = s.get (P::dlFeedback) / 100.0f;
            const float width = s.get (P::dlWidth) / 100.0f;
            const float duck = s.get (P::dlDuck) / 100.0f;
            for (int c = 0; c < 2; ++c) { lcF[c].setLowPass (sr, s.get (P::dlLowCut)); hcF[c].setLowPass (sr, s.get (P::dlHighCut)); }
            duckEnv.set (sr, 5.0, 250.0);
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                float inL = L[i], inR = R[i];
                float yl = d[0].read (dt), yr = d[1].read (dt);
                // feedback path filters (high cut, low cut)
                float fl = hcF[0].lp (yl); fl = fl - lcF[0].lp (fl);
                float fr = hcF[1].lp (yr); fr = fr - lcF[1].lp (fr);
                if (ping)
                {
                    d[0].push (0.5f * (inL + inR) + fb * fr);
                    d[1].push (fb * fl);
                }
                else
                {
                    d[0].push (inL + fb * fl);
                    d[1].push (inR + fb * fr);
                }
                float env = duckEnv.process (std::max (std::abs (inL), std::abs (inR)));
                float duckG = 1.0f - duck * jlimit (0.0f, 1.0f, env * 4.0f);
                float ol = fl * duckG, orr = fr * duckG;
                applyWidth (ol, orr, width);
                L[i] = ol; R[i] = orr;
            }
        }
    };

    // ------------------------------------------------------------------ Doubler
    struct DoublerDSP : ModuleDSP
    {
        double sr = 44100; DelayLine line; float ph[4] { 0, 0.25f, 0.5f, 0.75f }; OnePole tone[2];
        void prepare (double s) override { sr = s; line.prepare ((int) (s * 0.08)); for (auto& t : tone) t.setLowPass (s, 2000); reset(); }
        void reset() override { line.reset(); for (auto& t : tone) t.reset(); }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int voices = s.get (P::mode) > 0.5f ? 4 : 2;
            const float width = s.get (P::dbWidth) / 100.0f;
            const float detune = s.get (P::dbDetune);
            const float baseMs = s.get (P::dbTime);
            const float mod = s.get (P::dbMod) / 100.0f;
            const float toneV = s.get (P::dbTone) / 100.0f;
            const float mix = s.get (P::dbMix) / 100.0f;
            const float rates[4] = { 0.31f, 0.27f, 0.37f, 0.23f };
            const float pan[4] = { -1.0f, 1.0f, -0.5f, 0.5f };
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                float mono = 0.5f * (L[i] + R[i]);
                line.push (mono);
                float wl = 0, wr = 0;
                for (int v = 0; v < voices; ++v)
                {
                    float rate = rates[v] * (0.6f + mod);
                    ph[v] += rate / (float) sr; if (ph[v] >= 1) ph[v] -= 1;
                    // detune (cents) -> modulation amplitude in seconds
                    float dev = std::pow (2.0f, detune / 1200.0f) - 1.0f;
                    float amp = dev / (MathConstants<float>::twoPi * rate);
                    float delay = (baseMs * 0.001f * (1.0f + 0.3f * (float) v) + amp * std::sin (MathConstants<float>::twoPi * ph[v])) * (float) sr;
                    float y = line.read (std::max (2.0f, delay));
                    float pl = 0.5f * (1.0f - pan[v] * width), pr = 0.5f * (1.0f + pan[v] * width);
                    wl += y * pl * 2.0f / (float) voices * 1.4f;
                    wr += y * pr * 2.0f / (float) voices * 1.4f;
                }
                // tone: tilt between darker and brighter
                float lo = tone[0].lp (wl), hi = wl - lo; wl = lo * (1.0f - 0.5f * toneV) + hi * (1.0f + 0.5f * toneV);
                lo = tone[1].lp (wr); hi = wr - lo; wr = lo * (1.0f - 0.5f * toneV) + hi * (1.0f + 0.5f * toneV);
                L[i] = L[i] * (1.0f - mix) + wl * mix;
                R[i] = R[i] * (1.0f - mix) + wr * mix;
            }
        }
    };

    // ------------------------------------------------------------------ OKTAV (octave up / down, stays in key)
    struct OktavDSP : ModuleDSP
    {
        double sr = 44100; PitchShifter up, down; OnePole formant[2]; Envelope env; float glideUp = 1, glideDown = 1; bool quiet = true;
        void prepare (double s) override { sr = s; up.prepare (s, 25.0); down.prepare (s, 45.0); for (auto& f : formant) f.setLowPass (s, 1500); reset(); }
        void reset() override { up.reset(); down.reset(); for (auto& f : formant) f.reset(); env.reset(); glideUp = glideDown = 1; quiet = true; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int mode = roundToInt (s.get (P::mode));
            const float hiG = mode != 1 ? dbToGain (s.get (P::okHigh)) : 0.0f;
            const float loG = mode != 0 ? dbToGain (s.get (P::okLow)) : 0.0f;
            const float form = s.get (P::okFormant) / 12.0f;
            const float glideMs = s.get (P::okGlide);
            const float width = s.get (P::okWidth) / 100.0f;
            const float mix = s.get (P::okMix) / 100.0f;
            const float aG = glideMs < 0.5f ? 0.0f : std::exp (-1.0f / (glideMs * 0.001f * (float) sr));
            env.set (sr, 2.0, 80.0);
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                float mono = 0.5f * (L[i] + R[i]);
                float e = env.process (std::abs (mono));
                if (quiet && e > 0.01f) { quiet = false; glideUp = 1.0f; glideDown = 1.0f; }   // new phrase: glide into the octave
                if (! quiet && e < 0.003f) quiet = true;
                glideUp = 2.0f + aG * (glideUp - 2.0f);
                glideDown = 0.5f + aG * (glideDown - 0.5f);
                float h = up.process (mono, glideUp) * hiG;
                float lo = down.process (mono, glideDown) * loG;
                // formant: tilt the shifted voices darker (-) or brighter (+)
                float hl = formant[0].lp (h);  h = hl * (1.0f - 0.6f * form) + (h - hl) * (1.0f + 0.6f * form);
                float ll = formant[1].lp (lo); lo = ll * (1.0f - 0.6f * form) + (lo - ll) * (1.0f + 0.6f * form);
                float wl = h * (1.0f + 0.5f * width) + lo * (1.0f - 0.5f * width);
                float wr = h * (1.0f - 0.5f * width) + lo * (1.0f + 0.5f * width);
                L[i] = L[i] * (1.0f - mix) + wl * mix;
                R[i] = R[i] * (1.0f - mix) + wr * mix;
            }
        }
    };

    // ------------------------------------------------------------------ Chorus
    struct ChorusDSP : ModuleDSP
    {
        juce::dsp::Chorus<float> ch;
        AudioBuffer<float> wet;
        void prepare (double s) override
        {
            juce::dsp::ProcessSpec spec { s, (uint32) kMaxBlock, 2 };
            ch.prepare (spec); ch.setMix (1.0f);
            wet.setSize (2, kMaxBlock);
        }
        void reset() override { ch.reset(); }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int mode = roundToInt (s.get (P::mode));
            const float rateMul[3] = { 1.0f, 0.6f, 1.6f }, depthMul[3] = { 1.0f, 0.5f, 1.3f };
            ch.setRate (jlimit (0.01f, 99.0f, s.get (P::chRate) * rateMul[mode]));
            ch.setDepth (jlimit (0.0f, 1.0f, s.get (P::chDepth) / 100.0f * depthMul[mode]));
            ch.setCentreDelay (jlimit (1.0f, 99.0f, s.get (P::chDelay)));
            ch.setFeedback (mode == 1 ? 0.0f : jlimit (-0.95f, 0.95f, s.get (P::chFeedback) / 100.0f));
            for (int c = 0; c < 2; ++c) wet.copyFrom (c, 0, buf, c, 0, n);
            juce::dsp::AudioBlock<float> blk (wet); auto sub = blk.getSubBlock (0, (size_t) n);
            ch.process (juce::dsp::ProcessContextReplacing<float> (sub));
            const float width = s.get (P::chWidth) / 100.0f * (mode == 1 ? 1.3f : 1.0f);
            const float mix = s.get (P::chMix) / 100.0f;
            float* L = buf.getWritePointer (0); float* R = buf.getWritePointer (1);
            const float* WL = wet.getReadPointer (0); const float* WR = wet.getReadPointer (1);
            for (int i = 0; i < n; ++i)
            {
                float wl = WL[i], wr = WR[i];
                applyWidth (wl, wr, width);
                L[i] = L[i] * (1.0f - mix) + wl * mix;
                R[i] = R[i] * (1.0f - mix) + wr * mix;
            }
        }
    };

    // ------------------------------------------------------------------ Flanger
    struct FlangerDSP : ModuleDSP
    {
        double sr = 44100; DelayLine d[2], dry[2]; float ph = 0, fbS[2] {};
        void prepare (double s) override { sr = s; for (int c = 0; c < 2; ++c) { d[c].prepare ((int) (s * 0.03)); dry[c].prepare ((int) (s * 0.03)); } reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { d[c].reset(); dry[c].reset(); fbS[c] = 0; } ph = 0; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int mode = roundToInt (s.get (P::mode));
            const float rate = s.get (P::flRate), depth = s.get (P::flDepth) / 100.0f;
            const float fb = s.get (P::flFeedback) / 100.0f * (mode == 1 ? -1.0f : 1.0f);
            const float manual = s.get (P::flManual) * 0.001f * (float) sr;
            const float width = s.get (P::flWidth) / 100.0f;
            const float mix = s.get (P::flMix) / 100.0f;
            const float tz = (float) sr * 0.004f;      // through-zero reference delay
            for (int i = 0; i < n; ++i)
            {
                ph += rate / (float) sr; if (ph >= 1) ph -= 1;
                for (int c = 0; c < 2; ++c)
                {
                    float* x = buf.getWritePointer (c);
                    float lfo = 0.5f + 0.5f * std::sin (MathConstants<float>::twoPi * (ph + (c == 1 ? 0.25f * width : 0.0f)));
                    float dly = std::max (1.0f, manual * (0.15f + 0.85f * (1.0f - depth + depth * lfo)) + (mode == 2 ? 0.0f : 0.0f));
                    float in = x[i];
                    d[c].push (in + fb * fbS[c]);
                    float y = d[c].read (mode == 2 ? std::max (1.0f, tz + (lfo - 0.5f) * 2.0f * manual * depth) : dly);
                    fbS[c] = y;
                    float ref = in;
                    if (mode == 2) { dry[c].push (in); ref = dry[c].read (tz); }
                    float wet = 0.5f * (ref + (mode == 1 ? -y : y));
                    x[i] = in * (1.0f - mix) + wet * mix;
                }
            }
        }
    };

    // ------------------------------------------------------------------ Phaser
    struct PhaserDSP : ModuleDSP
    {
        double sr = 44100; float ph = 0; float z[2][12] {}; float fbS[2] {};
        void prepare (double s) override { sr = s; reset(); }
        void reset() override { for (auto& c : z) for (auto& v : c) v = 0; fbS[0] = fbS[1] = 0; ph = 0; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int stagesTab[4] = { 4, 6, 8, 12 };
            const int stages = stagesTab[jlimit (0, 3, roundToInt (s.get (P::mode)))];
            const float rate = s.get (P::phRate), depth = s.get (P::phDepth) / 100.0f;
            const float fb = s.get (P::phFeedback) / 100.0f, centre = s.get (P::phCenter);
            const float width = s.get (P::phWidth) / 100.0f, mix = s.get (P::phMix) / 100.0f;
            for (int i = 0; i < n; ++i)
            {
                ph += rate / (float) sr; if (ph >= 1) ph -= 1;
                for (int c = 0; c < 2; ++c)
                {
                    float* x = buf.getWritePointer (c);
                    float lfo = std::sin (MathConstants<float>::twoPi * (ph + (c == 1 ? 0.25f * width : 0.0f)));
                    float f = jlimit (50.0f, (float) sr * 0.45f, centre * std::pow (2.0f, lfo * depth * 2.0f));
                    float t = std::tan (MathConstants<float>::pi * f / (float) sr);
                    float a = (t - 1.0f) / (t + 1.0f);
                    float in = x[i] + fb * fbS[c];
                    float y = in;
                    for (int k = 0; k < stages; ++k)
                    {
                        float out = a * y + z[c][k];
                        z[c][k] = y - a * out;
                        y = out;
                    }
                    fbS[c] = y;
                    float wet = 0.5f * (x[i] + y);
                    x[i] = x[i] * (1.0f - mix) + wet * mix;
                }
            }
        }
    };

    // ------------------------------------------------------------------ Filter (TPT state variable)
    struct FilterDSP : ModuleDSP
    {
        double sr = 44100; float ic1[2] {}, ic2[2] {}, ph = 0;
        void prepare (double s) override { sr = s; reset(); }
        void reset() override { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; ph = 0; }
        void process (AudioBuffer<float>& buf, int n, Slot& s, const ProcessInfo&) override
        {
            const int type = roundToInt (s.get (P::mode));
            const float cutoff = s.get (P::fiCutoff);
            const float q = 0.5f + std::pow (s.get (P::fiRes) / 100.0f, 2.0f) * 11.5f;
            const float k = 1.0f / q;
            const float drive = 1.0f + s.get (P::fiDrive) / 100.0f * 6.0f;
            const float rate = s.get (P::fiLfoRate), lfoDepth = s.get (P::fiLfoDepth) / 100.0f * 3.0f;
            const float mix = s.get (P::fiMix) / 100.0f;
            for (int i = 0; i < n; ++i)
            {
                ph += rate / (float) sr; if (ph >= 1) ph -= 1;
                float fc = jlimit (20.0f, (float) sr * 0.45f, cutoff * std::pow (2.0f, lfoDepth * std::sin (MathConstants<float>::twoPi * ph)));
                float g = std::tan (MathConstants<float>::pi * fc / (float) sr);
                float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                for (int c = 0; c < 2; ++c)
                {
                    float* x = buf.getWritePointer (c);
                    float in = std::tanh (x[i] * drive) / std::tanh (drive);
                    float v3 = in - ic2[c];
                    float v1 = a1 * ic1[c] + a2 * v3;
                    float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                    ic1[c] = 2 * v1 - ic1[c]; ic2[c] = 2 * v2 - ic2[c];
                    float lp = v2, bp = v1, hp = in - k * v1 - v2;
                    float y = type == 0 ? lp : type == 1 ? hp : type == 2 ? bp * k * 1.5f : lp + hp;
                    x[i] = x[i] * (1.0f - mix) + y * mix;
                }
            }
        }
    };
}

std::unique_ptr<ModuleDSP> createBusDSP (ModType t)
{
    switch (t)
    {
        case ModType::Reverb:  return std::make_unique<ReverbDSP>();
        case ModType::Delay:   return std::make_unique<DelayDSP>();
        case ModType::Doubler: return std::make_unique<DoublerDSP>();
        case ModType::Oktav:   return std::make_unique<OktavDSP>();
        case ModType::Chorus:  return std::make_unique<ChorusDSP>();
        case ModType::Flanger: return std::make_unique<FlangerDSP>();
        case ModType::Phaser:  return std::make_unique<PhaserDSP>();
        case ModType::Filter:  return std::make_unique<FilterDSP>();
        default:               return nullptr;
    }
}
