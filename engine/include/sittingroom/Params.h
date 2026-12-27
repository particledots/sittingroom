// Sitting Room engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code. The panel's and Logic's read-outs use the same functions, so the number shown is the
// number heard.
//
// The list matches the plugin's control list, which is fixed from the first build (0.1.0): 52 controls.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sitr
{
    inline constexpr int kNumStages = 9;

    // ------------------------------------------------------------------------------------------ menus (order fixed forever)

    inline constexpr int kNumSources = 10;                                // Feedback from: stage 1 .. 9, All
    inline constexpr int kFromAll = 9;
    enum MoveSource { MoveOff = 0, MoveLfo, MoveFollow, kNumMoveSources };
    enum LfoShape { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeRandomSteps, ShapeRandomSmooth, kNumShapes };

    // ------------------------------------------------------------------------------------------ the module's own values

    // From the schematic: the share of its sound each stage hands on (1k into the next stage's 10k and the output amplifier's
    // resistor side by side), and how much that stage's output amplifier makes of it. In ALL, stages 1-8 come in through
    // 100k each and stage 9 straight through 10k. So the later stages are louder: that makes the reverse illusion.
    inline constexpr float kPassedOn[kNumStages] = { 0.8918f, 0.8847f, 0.8847f, 0.8795f, 0.8730f, 0.8571f, 0.8571f, 0.8333f, 0.9091f };
    inline constexpr float kOutputGain[kNumStages] = { 100.0f / 47.0f, 100.0f / 33.0f, 100.0f / 33.0f, 100.0f / 27.0f, 100.0f / 22.0f, 100.0f / 15.0f, 100.0f / 15.0f, 10.0f, 10.0f };
    // What reaches stage k's output, before its amplifier, from a sound of 1 at the input.
    inline float arrives (int k) { float g = 1.0f; for (int i = 0; i <= k; ++i) g *= kPassedOn[i]; return g; }
    inline float moduleLevel (int k) { return arrives (k) * kOutputGain[k]; }

    // ------------------------------------------------------------------------------------------ curves

    inline float unit (float v) { return std::clamp (v, 0.0f, 1.0f); }

    // Feedback: 0 .. 1.5. 1 loses nothing (apart from what the chips and Damp dull); the module's pot at full gives 1.49
    // from stage 6.
    inline constexpr float kFeedbackMax = 1.5f;
    inline float feedbackGain (float v) { return std::clamp (v, 0.0f, kFeedbackMax); }

    // Stage 1's time (0..1): 30 ms .. 3 s. Size (0..1): the time of each of the stages 2 to 9, 15 .. 600 ms. Both
    // exponential; with Sync on, one of these note lengths (in beats, a bar is 4 beats).
    struct TimeRange { double shortest, longest; };
    inline constexpr TimeRange kFirst { 0.030, 3.0 }, kSize { 0.015, 0.600 };
    inline double timeSeconds (TimeRange r, float v) { return r.shortest * std::pow (r.longest / r.shortest, (double) unit (v)); }
    inline float timeKnobFor (TimeRange r, double s) { return (float) (std::log (std::clamp (s, r.shortest, r.longest) / r.shortest) / std::log (r.longest / r.shortest)); }
    inline constexpr int kNumNotes = 14;
    inline constexpr double kNoteBeats[kNumNotes] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0 };
    inline constexpr const char* kNoteNames[kNumNotes] = { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/2 T", "1/4 D", "1/2", "1/2 D", "1 bar" };
    inline int noteIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumNotes), 0, kNumNotes - 1); }
    inline float noteKnob (int i) { return ((float) i + 0.5f) / (float) kNumNotes; }
    // The note really used: the one chosen, or the longest (or shortest) that fits the range.
    inline int noteIndexUsed (TimeRange r, float v, double bpm)
    {
        int i = noteIndex (v);
        const double beat = 60.0 / std::clamp (bpm, 20.0, 999.0);
        while (i > 0 && kNoteBeats[i] * beat > r.longest + 1.0e-9) --i;
        while (i < kNumNotes - 1 && kNoteBeats[i] * beat < r.shortest - 1.0e-9) ++i;
        return i;
    }
    inline double timeSecondsUsed (TimeRange r, float v, bool sync, double bpm)
    {
        if (! sync) return timeSeconds (r, v);
        return std::clamp (kNoteBeats[noteIndexUsed (r, v, bpm)] * 60.0 / std::clamp (bpm, 20.0, 999.0), r.shortest, r.longest);
    }

    // Uneven (0..1): how far the stages 2 to 9 stand apart from Size, always in the same pattern.
    inline constexpr double kUnevenPattern[kNumStages] = { 0.0, 0.31, -0.42, 0.12, -0.23, 0.47, -0.35, 0.22, -0.12 };
    inline double unevenFactor (int stage, float uneven) { return 1.0 + (double) unit (uneven) * kUnevenPattern[stage]; }

    // Move (-2 .. +2): octaves of stage 1's time (always kept between 10 ms and 6 s). Plus: a rising LFO or a louder track
    // makes it longer, as positive CV does on the module.
    inline constexpr float kMoveMax = 2.0f;
    inline constexpr double kFirstFloor = 0.010, kFirstCeil = 6.0;

    // Damp (0..1): 500 Hz .. 16 kHz, what goes round loses its top above this. Tune (0..1): 60 .. 600 Hz, the room's lowest tone.
    inline float dampHz (float v) { return 500.0f * std::pow (32.0f, unit (v)); }
    inline float dampKnobFor (float hz) { return std::log (std::clamp (hz, 500.0f, 16000.0f) / 500.0f) / std::log (32.0f); }
    inline float tuneHz (float v) { return 60.0f * std::pow (10.0f, unit (v)); }
    inline float tuneKnobFor (float hz) { return std::log10 (std::clamp (hz, 60.0f, 600.0f) / 60.0f); }

    // Swell (-1 .. +1): tilts the nine levels, +-12 dB between stage 5 and either end. Plus: the later the louder.
    inline float swellDb (float v, int stage) { return 3.0f * std::clamp (v, -1.0f, 1.0f) * (float) (stage - 4); }

    // Level and Out (0..1): silent at 0, 0 dB at 0.72, +12 dB at full.
    inline constexpr float kLevelUnity = 0.72f;
    inline float levelGain (float v)
    {
        v = unit (v);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }

    // Mix (0..1): both at full in the middle; only the dry sound at 0, only the stages at 1.
    inline float dryGain (float m) { return std::min (1.0f, 2.0f * (1.0f - unit (m))); }
    inline float wetGain (float m) { return std::min (1.0f, 2.0f * unit (m)); }

    // Lag (0..1): how slowly the delay times settle when they get longer (10 ms .. 1.5 s). They get shorter four times as
    // fast, like the module's light sensors: quick when the light comes on, slow when it goes off.
    inline float lagMs (float v) { return 10.0f * std::pow (150.0f, unit (v)); }
    inline float lagKnobFor (float ms) { return std::log (std::clamp (ms, 10.0f, 1500.0f) / 10.0f) / std::log (150.0f); }

    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, unit (v)); }                 // 0.01 .. 20 Hz
    inline float lfoKnobFor (float hz) { return std::log (std::clamp (hz, 0.01f, 20.0f) / 0.01f) / std::log (2000.0f); }
    inline constexpr int kNumDivisions = 16;                                                     // LFO Sync: one cycle, slowest first
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 D", "1/2 T", "1/4",
                                                                   "1/8 D", "1/4 T", "1/8", "1/16 D", "1/8 T", "1/16", "1/16 T", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumDivisions), 0, kNumDivisions - 1); }
    inline float divisionKnob (int i) { return ((float) i + 0.5f) / (float) kNumDivisions; }
    inline float followGainDb (float v) { return -12.0f + 36.0f * unit (v); }
    inline float followMs (float v) { return 5.0f * std::pow (400.0f, unit (v)); }                // 5 ms .. 2 s
    inline float followKnobFor (float ms) { return std::log (std::clamp (ms, 5.0f, 2000.0f) / 5.0f) / std::log (400.0f); }

    inline void formatSeconds (double s, char* buf, int size)
    {
        if (s >= 0.9995) std::snprintf (buf, (size_t) size, "%.2f s", s);
        else if (s >= 0.00995) std::snprintf (buf, (size_t) size, "%.0f ms", s * 1000.0);
        else std::snprintf (buf, (size_t) size, "%.1f ms", s * 1000.0);
    }

    // ------------------------------------------------------------------------------------------ settings

    struct StageParams
    {
        bool heard = true;                 // in the mix; off: the sound still walks on through it
        float level = 0.72f;               // 0 dB: the module's own level for this stage
        float pan = 0.0f;                  // -1 left .. +1 right
    };

    struct Params
    {
        float in = kLevelUnity;
        float first = 0.4515f;             // 240 ms
        bool firstSync = false;
        float size = 0.4670f;              // 84 ms
        bool sizeSync = false;
        float uneven = 0.25f;
        float feedback = 0.60f;
        int from = 5;                      // stage 6, as on the module
        float damp = 0.60f;                // 4 kHz
        bool keepGoing = false;
        float breakdown = 0.12f;
        int source = MoveLfo;
        float move = 0.30f;
        float lag = 0.4990f;               // about 122 ms
        float lfoRate = 0.3563f;           // 0.15 Hz
        int lfoShape = ShapeRandomSmooth;
        bool lfoSync = false;
        float followGain = 0.5f, followSpeed = 0.4824f;
        float swell = 0.0f;
        float width = 1.0f;
        float mix = 0.45f;
        float out = kLevelUnity;
        StageParams stage[kNumStages];
        float resonance = 0.0f;
        float tune = 0.3680f;              // 140 Hz

        Params()
        {
            const float p[kNumStages] = { 0.0f, 0.42f, -0.48f, 0.54f, -0.60f, 0.66f, -0.72f, 0.78f, -0.84f };
            for (int k = 0; k < kNumStages; ++k) stage[k].pan = p[k];
        }
    };
} // namespace sitr
