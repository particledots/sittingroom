// Sitting Room engine: the factory presets (Logic's preset menu and the panel's). Header only, plain C++17.
//
// A preset sets every control, starting from the first-load settings. It never changes Zoom. The list runs from a clear
// room to total collapse; only the last two switch Keep going on.
//
// Level matching: each preset's Out is set so that it comes out as loud as the test material goes in, within 1 dB,
// averaged over pink noise, a drum loop and a bass line (each at -18 dB RMS). The engine test measures this on every
// build ("--match" prints the Out that would match). Init keeps the first-load Out (0 dB).

#pragma once
#include "Params.h"

namespace sitr
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* shortName;     // the panel's menu pill
        const char* line;          // the panel's line about it
    };

    inline constexpr int kNumPresets = 13;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",                  "INIT",                  "first-load settings" },
        { "Small Clear Room",      "SMALL CLEAR ROOM",      "clean and usable" },
        { "Tiled Hallway",         "TILED HALLWAY",         "hard walls, a longer tail" },
        { "Slap and Settle",       "SLAP AND SETTLE",       "one echo, then a small room" },
        { "Twenty-Seven Metres",   "TWENTY-SEVEN METRES",   "nine even steps, 84 ms each" },
        { "Walking Away",          "WALKING AWAY",          "in time, from left to right" },
        { "Backwards Room",        "BACKWARDS ROOM",        "swells, then stops" },
        { "Odd One Out",           "ODD ONE OUT",           "stage 5 goes back upside down" },
        { "Voices in the Wall",    "VOICES IN THE WALL",    "the room starts to sing" },
        { "Only the Room Is Left", "ONLY THE ROOM IS LEFT", "every pass keeps less of you" },
        { "Very Long Room",        "VERY LONG ROOM",        "big, slow and noisy" },
        { "Nobody Home",           "NOBODY HOME",           "sounds without a track" },
        { "Total Collapse",        "TOTAL COLLAPSE",        "nothing holds together" },
    };

    // Each preset's Out (dB), from level matching.
    inline constexpr float kOutDb[kNumPresets] = { 0.0f, -1.3f, -2.3f, -2.1f, -3.2f, -2.0f, 1.3f, -4.7f, -2.6f, 0.5f, -3.3f, -3.6f, -3.1f };

    inline Params presetParams (int index)
    {
        Params p;
        if (index > 0) { p.source = MoveOff; p.move = 0.0f; p.breakdown = 0.0f; p.uneven = 0.0f; }
        auto times = [&p] (double first, double size, float uneven) { p.first = timeKnobFor (kFirst, first); p.size = timeKnobFor (kSize, size); p.uneven = uneven; };
        auto back = [&p] (int stage, float amount, float damp) { p.from = stage - 1; p.feedback = amount; p.damp = dampKnobFor (damp); };   
        auto lfo = [&p] (float octaves, float hz, int shape, float lag) { p.source = MoveLfo; p.move = octaves; p.lfoRate = lfoKnobFor (hz); p.lfoShape = shape; p.lag = lagKnobFor (lag); };
        auto roomTones = [&p] (float much, float hz) { p.resonance = much; p.tune = tuneKnobFor (hz); };

        switch (index)
        {
            case 1:  times (0.031, 0.026, 0.70f); back (6, 0.55f, 5000.0f); p.width = 0.90f; p.mix = 0.36f; break;
            case 2:  times (0.060, 0.045, 0.55f); back (8, 0.80f, 9000.0f); p.mix = 0.40f; break;
            case 3:  times (0.180, 0.022, 0.60f); back (9, 0.45f, 4000.0f); p.swell = -0.35f; p.mix = 0.42f; break;
            case 4:  times (0.084, 0.084, 0.00f); back (6, 0.80f, 5000.0f); p.breakdown = 0.10f; p.mix = 0.46f; break;
            case 5:  // on the beat: an eighth, then sixteenths
                p.firstSync = p.sizeSync = true; p.first = noteKnob (5); p.size = noteKnob (2); back (6, 0.35f, 4500.0f); p.swell = -0.40f; p.breakdown = 0.05f; p.mix = 0.42f;
                for (int k = 0; k < kNumStages; ++k) p.stage[k].pan = -1.0f + 0.25f * (float) k;
                break;
            case 6:  times (0.058, 0.047, 0.00f); back (6, 0.00f, 4000.0f); p.swell = 0.30f; p.width = 0.35f; p.mix = 1.0f; break;
            case 7:  times (0.110, 0.063, 0.20f); back (5, 1.05f, 3500.0f); lfo (0.10f, 0.23f, ShapeRandomSmooth, 200.0f); p.breakdown = 0.12f; p.mix = 0.52f; break;
            case 8:  times (0.150, 0.110, 0.30f); back (6, 1.00f, 6000.0f); roomTones (0.45f, 165.0f); p.breakdown = 0.05f; p.mix = 0.55f; break;
            case 9:  times (0.400, 0.300, 0.15f); back (9, 1.35f, 8000.0f); roomTones (1.00f, 130.0f); p.swell = 0.30f; p.breakdown = 0.10f; p.mix = 0.70f; break;
            case 10: times (0.400, 0.568, 0.00f); back (6, 1.15f, 4000.0f); lfo (0.12f, 0.11f, ShapeSine, 122.0f); p.breakdown = 0.45f; p.width = 0.90f; p.mix = 0.62f; break;
            case 11: times (0.110, 0.042, 0.25f); back (3, 1.08f, 3000.0f); lfo (0.30f, 0.05f, ShapeSine, 122.0f); p.breakdown = 0.12f; p.width = 0.90f; p.mix = 0.80f; p.keepGoing = true; break;
            case 12: times (0.700, 0.210, 0.80f); back (7, 1.50f, 7000.0f); lfo (1.60f, 1.70f, ShapeRandomSteps, 40.0f); p.breakdown = 1.0f; p.swell = 0.20f; p.mix = 0.92f; p.keepGoing = true; break;
            default: break;
        }
        p.out = levelKnobFor (kOutDb[std::clamp (index, 0, kNumPresets - 1)]);
        return p;
    }
} // namespace presets
} // namespace sitr
