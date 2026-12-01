#include "PluginProcessor.h"

// Factory presets: each one starts from the Default chain (every module loaded) and changes a few settings.
// EQ bands: 0 LOW CUT, 1 MUD, 2 BODY, 3 BOX, 4 PRESENCE, 5 HARSH, 6 AIR, 7 HIGH CUT.

namespace
{
    using M = ModType;
    inline int band (int b, int param) { return b * P::kBandStride + param; }

    void reverb (PresetBuilder& b, int mode, float decay, float send)
    {
        b.on (M::Reverb, true);
        b.set (M::Reverb, P::mode, (float) mode);
        b.set (M::Reverb, P::rvDecay, decay);
        b.set (M::Reverb, P::send, send);
    }
    void delay (PresetBuilder& b, int division, float send, float feedback = 30)
    {
        b.on (M::Delay, true);
        b.set (M::Delay, P::mode, (float) division);
        b.set (M::Delay, P::send, send);
        b.set (M::Delay, P::dlFeedback, feedback);
    }
    void pitch (PresetBuilder& b, bool isOn, float speed, float tune, float flow)
    {
        b.on (M::Pitch, isOn);
        b.set (M::Pitch, P::pSpeed, speed);
        b.set (M::Pitch, P::pTune, tune);
        b.set (M::Pitch, P::pFlow, flow);
    }
    void comp (PresetBuilder& b, float thr, float ratio, float attack, float release, float gain)
    {
        b.set (M::Comp, P::cThr, thr); b.set (M::Comp, P::cRatio, ratio);
        b.set (M::Comp, P::cAttack, attack); b.set (M::Comp, P::cRelease, release); b.set (M::Comp, P::cGain, gain);
    }
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets
    {
        { "Haitian Kompa", [] (PresetBuilder& b)
            {
                pitch (b, true, 30, 80, 40);
                comp (b, -20, 3, 10, 120, 4);
                reverb (b, 2, 1.6f, -16);
                delay (b, 1, -22, 25);
                b.on (M::Doubler, true); b.set (M::Doubler, P::send, -14);
                b.on (M::Oktav, false);
            } },
        { "Gouyad", [] (PresetBuilder& b)
            {
                pitch (b, true, 40, 75, 55);
                b.set (M::Comp2, P::oPeak, 50);
                reverb (b, 1, 2.5f, -12);
                delay (b, 0, -18, 35);
                b.on (M::Chorus, true); b.set (M::Chorus, P::send, -20);
                b.on (M::Oktav, false);
            } },
        { "R&B", [] (PresetBuilder& b)
            {
                pitch (b, true, 35, 85, 50);
                b.set (M::Sat, P::sMode, 1); b.set (M::Sat, P::sHeat, 25);
                reverb (b, 1, 2.2f, -13);
                delay (b, 2, -20, 30);
                b.on (M::Doubler, true); b.set (M::Doubler, P::send, -12);
                b.on (M::Oktav, false);
            } },
        { "Afrobeat", [] (PresetBuilder& b)
            {
                pitch (b, true, 15, 90, 30);
                reverb (b, 0, 1.2f, -16);
                delay (b, 1, -18, 30);
                b.on (M::Chorus, true); b.set (M::Chorus, P::send, -22);
                b.on (M::Oktav, false);
            } },
        { "Trap", [] (PresetBuilder& b)
            {
                pitch (b, true, 0, 100, 0);
                b.set (M::Sat, P::sHeat, 45);
                b.set (M::Limiter, P::lGain, 4);
                reverb (b, 2, 1.5f, -16);
                delay (b, 0, -18, 30);
                b.on (M::Oktav, true); b.set (M::Oktav, P::send, -14);
                b.on (M::Doubler, true); b.set (M::Doubler, P::send, -12);
            } },
        { "Drill", [] (PresetBuilder& b)
            {
                pitch (b, true, 5, 100, 10);
                b.set (M::Sat, P::sMode, 2); b.set (M::Sat, P::sHeat, 40);
                reverb (b, 0, 1.0f, -18);
                delay (b, 1, -20, 25);
                b.on (M::Oktav, true); b.set (M::Oktav, P::mode, 1); b.set (M::Oktav, P::send, -12);
            } },
        { "Rap", [] (PresetBuilder& b)
            {
                pitch (b, true, 60, 60, 60);
                comp (b, -22, 5, 5, 90, 6);
                b.set (M::DeEss, P::dRange, 8);
                reverb (b, 0, 0.8f, -20);
                delay (b, 3, -24, 20);
                b.on (M::Doubler, true); b.set (M::Doubler, P::send, -14);
                b.on (M::Oktav, false);
            } },
        { "Pop", [] (PresetBuilder& b)
            {
                pitch (b, true, 25, 90, 35);
                b.on (M::Exciter, true); b.set (M::Exciter, P::xMid, 40); b.set (M::Exciter, P::xHigh, 55);
                reverb (b, 2, 2.0f, -14);
                delay (b, 2, -20, 30);
                b.on (M::Doubler, true); b.set (M::Doubler, P::send, -12);
                b.on (M::Oktav, false);
            } },
        { "Clean Vocal", [] (PresetBuilder& b)
            {
                b.on (M::Pitch, false); b.on (M::Sat, false); b.on (M::Exciter, false);
                comp (b, -18, 3, 15, 150, 3);
                reverb (b, 0, 1.0f, -20);
                b.on (M::Delay, false); b.on (M::Doubler, false); b.on (M::Oktav, false);
            } },
        { "Warm Vocal", [] (PresetBuilder& b)
            {
                pitch (b, true, 40, 70, 50);
                b.set (M::Sat, P::sMode, 1); b.set (M::Sat, P::sHeat, 45); b.set (M::Sat, P::sColor, -40); b.set (M::Sat, P::sBlend, 50);
                b.set (M::EQ, band (6, P::bGain), 0);
                b.set (M::EQ, band (2, P::bGain), 1.5f);
                reverb (b, 1, 1.8f, -16);
                b.on (M::Exciter, false); b.on (M::Oktav, false);
            } },
        { "Bright Vocal", [] (PresetBuilder& b)
            {
                pitch (b, true, 25, 85, 35);
                b.on (M::Exciter, true); b.set (M::Exciter, P::xMid, 50); b.set (M::Exciter, P::xHigh, 70);
                b.set (M::EQ, band (4, P::bGain), 3); b.set (M::EQ, band (6, P::bGain), 4);
                b.set (M::Sat, P::sColor, 40);
                reverb (b, 2, 1.6f, -16);
                b.on (M::Oktav, false);
            } },
    };
    return presets;
}
